// Visual interpolation of the player's scripted moves, without changing root motion or clocks.
// Based on PerfectDarkZeroRestored (MIT), src/mod/skeleton_smooth_Thu26Nov.cpp (pose and camera only).
// Unlike its root/ladder fixes, the bones decoder's local mode is changed, not the shared sampler.
#include <atomic>
#include <cmath>
#include <cstdint>
#include <utility>

#include <rex/cvar.h>
#include <rex/hook.h>

#include "../guest_memory.h"

REXCVAR_DEFINE_BOOL(pdz_fix_scripted_visuals, true, "Gameplay",
                    "Interpolate scripted player poses and their animated camera above 30 fps; "
                    "root motion stays original")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_821E2F48); // root motion extraction
REX_EXTERN(__imp__sub_821E1F38); // bones update
REX_EXTERN(__imp__sub_8220B570); // animated camera update

namespace
{
  using namespace guest;

  constexpr uint32_t kFrameCount = kFrameClock + 136;
  constexpr uint32_t kViewportCameras = 0x82D68320;
  constexpr uint32_t kViewportCount = 4;
  constexpr uint32_t kCameraCharacter = 8;
  constexpr uint32_t kCharacterAnimation = 72;
  // The root extraction call in the mover's animation-driven routine .
  constexpr uint32_t kAnimatedMoveReturn = 0x82687EE8;
  constexpr uint32_t kCameraSampler = 128;
  constexpr uint32_t kSamplerInterpolation = 164;

  // One stamp per viewport, so split-screen players cannot overwrite each other's move.
  // Both fields travel together: high word = game frame, low word = animation controller.
  std::atomic<uint64_t> g_moves[kViewportCount]{};
  thread_local bool g_scripted_pose = false;

  bool Enabled(const uint8_t *base)
  {
    if (!REXCVAR_GET(pdz_fix_scripted_visuals))
    {
      return false;
    }
    const float dt = LoadF(base, kFrameDt);
    return std::isfinite(dt) && dt > 0.0f && dt < 1.0f / 30.5f;
  }

  bool RealClip(const uint8_t *base, uint32_t sampler, float max_key_rate)
  {
    if (!Readable(sampler, kSamplerInterpolation + 4))
    {
      return false;
    }
    const uint32_t clip = Load32(base, sampler);
    if (!Readable(clip, 36))
    {
      return false;
    }
    const float length = LoadF(base, clip + 28);
    const uint32_t keys = Load16(base, clip + 34);
    return length > 0.05f && length < 60.0f && keys >= 2 && keys <= 4000 && keys / length >= 10.0f &&
           keys / length <= max_key_rate;
  }

  void NoteMove(const uint8_t *base, uint32_t animation)
  {
    const uint32_t frame = Load32(base, kFrameCount);
    for (uint32_t i = 0; i < kViewportCount; ++i)
    {
      const uint32_t camera = Read32(base, kViewportCameras + i * 4);
      const uint32_t player = camera ? Read32(base, camera + kCameraCharacter) : 0;
      if (Readable(player, kCharacterAnimation + 4) && Load32(base, player) == kPlayerVtable &&
          Load32(base, player + kCharacterAnimation) == animation)
      {
        g_moves[i].store((uint64_t(frame) << 32) | animation, std::memory_order_relaxed);
      }
    }
  }

  bool ScriptedPose(const uint8_t *base, uint32_t player)
  {
    if (!Enabled(base) || !Readable(player, kCharacterAnimation + 4) || Load32(base, player) != kPlayerVtable)
    {
      return false;
    }
    const uint32_t animation = Load32(base, player + kCharacterAnimation);
    const uint32_t frame = Load32(base, kFrameCount);
    if (!IsPointer(animation))
    {
      return false;
    }
    for (const auto &move : g_moves)
    {
      const uint64_t stamp = move.load(std::memory_order_relaxed);
      if (uint32_t(stamp) == animation && frame - uint32_t(stamp >> 32) <= 1)
      {
        return true;
      }
    }
    return false;
  }
} // namespace

REX_HOOK_RAW(sub_821E2F48)
{
  const uint32_t animation = ctx.r3.u32;
  const bool note = uint32_t(ctx.lr) == kAnimatedMoveReturn && Enabled(base);
  __imp__sub_821E2F48(ctx, base);
  if (note)
  {
    NoteMove(base, animation);
  }
}

REX_HOOK_RAW(sub_821E1F38)
{
  const bool previous = std::exchange(g_scripted_pose, ScriptedPose(base, ctx.r3.u32));
  __imp__sub_821E1F38(ctx, base);
  g_scripted_pose = previous;
}

// The bones decoder and its key-index calculation both load the sampler's interpolation mode.
// Change their local copies together; time/root samplers, including other threads, keep mode 0.
void PdzScriptedPoseInterpolation(PPCRegister &mode, PPCRegister &sampler)
{
  if (g_scripted_pose && mode.u32 == 0 && RealClip(Base(), sampler.u32, 70.0f))
  {
    mode.u64 = 1; // Rare's linear interpolation
  }
}

REX_HOOK_RAW(sub_8220B570)
{
  const uint32_t camera = ctx.r3.u32;
  bool smooth = false;
  uint32_t sampler = 0;
  if (Enabled(base) && Readable(camera, kCameraSampler + kSamplerInterpolation + 4, true))
  {
    sampler = camera + kCameraSampler;
    smooth = Load32(base, sampler + kSamplerInterpolation) == 0 && RealClip(base, sampler, 130.0f);
    if (smooth)
    {
      Store32(base, sampler + kSamplerInterpolation, 1);
    }
  }
  __imp__sub_8220B570(ctx, base);
  if (smooth)
  {
    Store32(base, sampler + kSamplerInterpolation, 0);
  }
}
