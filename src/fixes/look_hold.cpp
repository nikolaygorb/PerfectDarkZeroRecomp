// look_hold.cpp - guards' heads twitching in a fight. From PerfectDarkZeroRestored (MIT) look_hold_Fri20Nov.cpp.
//
// A guard's facing step snaps his look to the target while he sees it and to his body's heading the frame he
// doesn't. Sight is tested by a budget of rays per frame, so at 120 FPS an uncertain answer flips four times as often.
#include <cstdint>
#include <mutex>
#include <unordered_map>

#include <rex/cvar.h>
#include <rex/hook.h>

#include "../guest_memory.h"

REXCVAR_DEFINE_BOOL(pdz_fix_ai_look_hold, true, "Gameplay",
                    "Guards keep looking at their target for 0.25 s when they lose sight of it, instead of "
                    "twitching between it and their body's heading")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_82152A58); // has something to face (character)
REX_EXTERN(__imp__sub_8251FC88); // facing step (character, out position)

namespace
{
  using namespace guest;

  constexpr uint32_t kFacingReturn = 0x8251FCA8;
  constexpr uint32_t kClass = 12;
  constexpr uint32_t kClassHuman = 33;
  constexpr uint32_t kYaw = 5744;
  constexpr uint32_t kPitch = 5748;
  constexpr uint32_t kLookTarget = 12652;
  constexpr uint32_t kTarget = 12628;
  constexpr float kHoldSeconds = 0.25f; // about one round of sight tests at 30 FPS
  constexpr size_t kLooksMax = 512;

  struct Look
  {
    float time = 0.0f;
    uint32_t target = 0;
    uint32_t yaw = 0;
    uint32_t pitch = 0;
  };
  std::mutex g_mutex;
  std::unordered_map<uint32_t, Look> g_looks;

  thread_local bool t_faces_target = false;

  uint32_t Target(const uint8_t *base, uint32_t character)
  {
    const uint32_t target = Load32(base, character + kLookTarget);
    return target ? target : Load32(base, character + kTarget);
  }
} // namespace

REX_HOOK_RAW(sub_82152A58)
{
  const bool facing = uint32_t(ctx.lr) == kFacingReturn;
  __imp__sub_82152A58(ctx, base);
  if (facing)
  {
    t_faces_target = (ctx.r3.u32 & 0xFF) != 0;
  }
}

REX_HOOK_RAW(sub_8251FC88)
{
  const uint32_t character = ctx.r3.u32;
  __imp__sub_8251FC88(ctx, base);
  if (!REXCVAR_GET(pdz_fix_ai_look_hold) || Load32(base, character + kClass) != kClassHuman)
  {
    return;
  }
  const float now = LoadF(base, kAiClock);
  const uint32_t target = Target(base, character);
  std::lock_guard lock(g_mutex);
  if (t_faces_target)
  {
    if (g_looks.size() >= kLooksMax)
    {
      g_looks.clear();
    }
    g_looks[character] = {now, target, Load32(base, character + kYaw), Load32(base, character + kPitch)};
    return;
  }
  const auto found = g_looks.find(character);
  if (found == g_looks.end())
  {
    return;
  }
  const Look &look = found->second;
  // The clock restarts with the level.
  if (target && target == look.target && now >= look.time && now - look.time <= kHoldSeconds)
  {
    Store32(base, character + kYaw, look.yaw);
    Store32(base, character + kPitch, look.pitch);
  }
}
