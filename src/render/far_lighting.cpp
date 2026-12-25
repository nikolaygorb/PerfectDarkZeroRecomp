// far_lighting.cpp - more of the level's lights drawn, and further away (off on integrated graphics by default).
//
// Ported from PerfectDarkZeroRestored (MIT) src/mod/distant_lights.cpp (pdz_far_lighting, pdz_far_lighting_beams,
// pdz_light_draw_distance). Launch addresses (TU3): visibility mask sub_82619590 (82628F10), light list sub_825F68B0
// (82606268), point light draw sub_825F4F18 (826048F0), spot light draw sub_825F5AC0 (82605488), camera projection
// sub_826438B0 (826536F8), camera planes sub_82644070 (82653EB8).
//
// Rare's rules: a view lists its nearest 200 lights; the first 25 drawn get the full shader (with specular); a light
// in a room the camera's room can't see is skipped; one past the camera's far plane (camera + 80, the fog end where
// there is fog) is skipped twice, by the mask and by the list's score.
// Unlike Restored, the distance scales the score's range itself (f2) instead of replacing the score. Every light Rare
// draws stays, and the new ones start past his far plane, so no fade is needed at the edge.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "../guest_memory.h"
#include "far_lighting.h"
#include "gpu_kind.h"

REXCVAR_DEFINE_STRING(pdz_far_lighting, "auto", "Graphics",
                      "Far lighting: every light in view is drawn (Rare: the nearest 200) with the full light shader "
                      "(Rare: the first 25). auto: on, except on integrated graphics; on; off: Rare's lighting")
    .allowed({"auto", "on", "off"})
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(pdz_far_lighting_beams, true, "Graphics",
                    "With pdz_far_lighting: lamps with a beam are drawn even when the game hides the room they are in")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_STRING(pdz_light_draw_distance, "auto", "Graphics",
                      "How far away lights are drawn, times Rare's distance (the far plane / fog end): 1 (Rare's), 1.5, "
                      "2, 4. auto: 2, except on integrated graphics (1)")
    .allowed({"auto", "1", "1.5", "2", "4"})
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(pdz_far_lighting_log, false, "Debug",
                    "Logs the first view's light counts every 5 s (listed, with the full shader, beams added)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_82619590); // a view's light visibility mask: (r3 view, r4 camera)
REX_EXTERN(__imp__sub_825F68B0); // a view's light list: (r3 cap, r10 view, f2 range)
REX_EXTERN(__imp__sub_825F4F18); // draw a point light: (r5 rank, r6 light, r10 view)
REX_EXTERN(__imp__sub_825F5AC0); // draw a spot light: the same
REX_EXTERN(sub_826438B0);        // the camera's projection, rebuilt when its dirty byte is set: (r3 camera)
REX_EXTERN(sub_82644070);        // the camera's planes copied out: (r3 camera, r4 a 168-byte buffer)

namespace
{
  using namespace guest;

  constexpr uint32_t kLevelLights = 0x82E18C40;     // the level's light pointers
  constexpr uint32_t kLevelLightCount = 0x82E3B834;
  constexpr uint32_t kBuffer = 0x82E1AB84;          // render buffer index (0 / 1)
  constexpr uint32_t kListCount = 0x82E09220;       // + 4 * (2 * view + buffer): lights in the list
  constexpr uint32_t kFullCount = 0x82E3B86C;       // lights given the full shader so far in this view
  constexpr uint32_t kRareCap = 200, kListCapacity = 2000;

  // The light: its visibility mask (+ 340 * buffer), radius, position; the beam's switch and size.
  constexpr uint32_t kMaskStride = 340, kRadius = 684, kWorldPos = 720, kBeam = 821, kBeamSize = 756;
  constexpr uint32_t kCameraFar = 80, kCameraDirty = 84;

  // The settings in effect, resolved once a frame (the first view's mask); the draws read them too.
  std::atomic<bool> g_far{false};
  std::atomic<float> g_distance{1.0f};
  std::atomic<uint32_t> g_full{0}; // lights drawn with the full shader since the last log line
  int g_beams_added = 0;
  int64_t g_next_log = 0;

  void ResolveSettings()
  {
    const std::string lighting = REXCVAR_GET(pdz_far_lighting), distance = REXCVAR_GET(pdz_light_draw_distance);
    const auto [far_on, scale] = far_lighting::Resolve(lighting, distance);
    static bool logged = false;
    if (!logged || far_on != g_far.load(std::memory_order_relaxed) ||
        scale != g_distance.load(std::memory_order_relaxed))
    {
      logged = true;
      const auto kind = gpu_kind::Current();
      const char *card = kind == gpu_kind::Kind::kDiscrete     ? ", discrete GPU"
                         : kind == gpu_kind::Kind::kIntegrated ? ", integrated GPU"
                                                               : "";
      REXLOG_INFO("Far lighting: {} ({}{}), light distance x{} ({}{})", far_on ? "on" : "off", lighting,
                  lighting == "auto" ? card : "", scale, distance, distance == "auto" ? card : "");
    }
    g_far.store(far_on, std::memory_order_relaxed);
    g_distance.store(scale, std::memory_order_relaxed);
  }

  // Lamps with a beam that the mask left out although they are inside the view: only their room hid them.
  int AddHiddenBeams(PPCContext &ctx, uint8_t *base, uint32_t view, uint32_t camera)
  {
    const uint32_t buffer = Load32(base, kBuffer);
    if (buffer > 1 || view > 3)
    {
      return 0;
    }
    // The planes, through a scratch buffer on the guest stack: a normal (outward) and a distance each.
    const uint64_t stack = ctx.r1.u64;
    ctx.r1.u64 = ctx.r1.u32 - 512;
    const uint32_t planes = ctx.r1.u32 + 160;
    ctx.r3.u64 = camera;
    ctx.r4.u64 = planes;
    sub_82644070(ctx, base);
    ctx.r1.u64 = stack;
    float plane[6][4];
    for (uint32_t i = 0; i < 24; ++i)
    {
      plane[i / 4][i % 4] = LoadF(base, planes + 72 + 4 * i);
    }

    int added = 0;
    const uint32_t count = std::min(Load32(base, kLevelLightCount), kListCapacity);
    for (uint32_t i = 1; i < count; ++i) // the mask skips the first light too
    {
      const uint32_t light = Load32(base, kLevelLights + 4 * i);
      if (!light || !base[light + kBeam] || !(LoadF(base, light + kBeamSize) > 0.0f))
      {
        continue;
      }
      const uint32_t at = light + kMaskStride * buffer, mask = Load32(base, at);
      if (mask & (1u << view))
      {
        continue;
      }
      const float x = LoadF(base, light + kWorldPos), y = LoadF(base, light + kWorldPos + 4),
                  z = LoadF(base, light + kWorldPos + 8), radius = LoadF(base, light + kRadius);
      if (std::all_of(std::begin(plane), std::end(plane),
                      [&](const float(&p)[4]) { return p[0] * x + p[1] * y + p[2] * z - p[3] <= radius; }))
      {
        Store32(base, at, mask | (1u << view));
        ++added;
      }
    }
    return added;
  }

  // One light's draw as if it were the first of the view: Rare's test (rank and count under his limits) then gives it
  // the full shader. His count is put back, plus this light if it took it.
  template <typename Draw> void DrawLight(PPCContext &ctx, uint8_t *base, Draw draw)
  {
    if (!g_far.load(std::memory_order_relaxed))
    {
      draw(ctx, base);
      return;
    }
    const uint32_t count = Load32(base, kFullCount);
    Store32(base, kFullCount, 0);
    ctx.r5.u64 = 0;
    draw(ctx, base);
    const uint32_t taken = Load32(base, kFullCount) == 1 ? 1 : 0;
    Store32(base, kFullCount, count + taken);
    g_full.fetch_add(taken, std::memory_order_relaxed);
  }
} // namespace

far_lighting::State far_lighting::Resolve(std::string_view lighting, std::string_view distance)
{
  const bool automatic =
      (lighting == "auto" || distance == "auto") && gpu_kind::Current() == gpu_kind::Kind::kDiscrete;
  const float scale = distance == "1.5"                                      ? 1.5f
                      : distance == "2" || (distance == "auto" && automatic) ? 2.0f
                      : distance == "4"                                      ? 4.0f
                                                                             : 1.0f;
  return {lighting == "on" || (lighting == "auto" && automatic), scale};
}

REX_HOOK_RAW(sub_82619590)
{
  const uint32_t view = ctx.r3.u32, camera = ctx.r4.u32;
  if (view == 0)
  {
    ResolveSettings();
  }
  const float scale = g_distance.load(std::memory_order_relaxed);
  const bool beams = g_far.load(std::memory_order_relaxed) && REXCVAR_GET(pdz_far_lighting_beams);
  const float far_plane = camera ? LoadF(base, camera + kCameraFar) : 0.0f;
  const bool further = scale > 1.0f && far_plane > 0.0f && std::isfinite(far_plane * scale);

  // The far plane is moved out for the mask only, then put back and the projection rebuilt.
  if (further)
  {
    StoreF(base, camera + kCameraFar, far_plane * scale);
    base[camera + kCameraDirty] = 1;
  }
  __imp__sub_82619590(ctx, base);
  const int added = beams && camera ? AddHiddenBeams(ctx, base, view, camera) : 0;
  if (view == 0)
  {
    g_beams_added = added;
  }
  if (further)
  {
    StoreF(base, camera + kCameraFar, far_plane);
    base[camera + kCameraDirty] = 1;
    ctx.r3.u64 = camera;
    sub_826438B0(ctx, base);
  }
}

REX_HOOK_RAW(sub_825F68B0)
{
  const uint32_t view = ctx.r10.u32 & 0xFF;
  if (ctx.r3.u32 == kRareCap && g_far.load(std::memory_order_relaxed)) // 1 = Rare's one-light mode, left alone
  {
    ctx.r3.u64 = kListCapacity;
  }
  ctx.f2.f64 *= g_distance.load(std::memory_order_relaxed);
  __imp__sub_825F68B0(ctx, base);

  if (view != 0 || !REXCVAR_GET(pdz_far_lighting_log))
  {
    return;
  }
  static uint32_t frames = 0;
  ++frames;
  if (const int64_t now = NowNs(); now >= g_next_log)
  {
    g_next_log = now + 5'000'000'000;
    REXLOG_INFO("Far lighting: {} of {} level lights listed, {:.0f} a frame with the full shader, {} hidden beams added",
                Load32(base, kListCount + 4 * (Load32(base, kBuffer) & 1u)), Load32(base, kLevelLightCount),
                double(g_full.exchange(0, std::memory_order_relaxed)) / frames, g_beams_added);
    frames = 0;
  }
}

REX_HOOK_RAW(sub_825F4F18) { DrawLight(ctx, base, __imp__sub_825F4F18); }
REX_HOOK_RAW(sub_825F5AC0) { DrawLight(ctx, base, __imp__sub_825F5AC0); }
