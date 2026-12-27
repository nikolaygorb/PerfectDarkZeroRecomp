#include <array>
#include <atomic>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "../guest_memory.h"

REXCVAR_DEFINE_BOOL(pdz_fix_water_glows, true, "Graphics",
                    "Rare's bug: water no longer covers the lamp glows in front of it (Nightclub's harbour)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_825F40D0); // the glows: (r3..r10)
REX_EXTERN(__imp__sub_82612BA0); // a bucket of see-through meshes
REX_EXTERN(sub_826E14A8);        // set the depth surface: (r3 device, r4 surface)

namespace
{
  using namespace guest;

  constexpr uint32_t kGlowsReturn = 0x82612170;      // the stage's call of the glows
  constexpr uint32_t kWaterLayerReturn = 0x826121F8; // its bucket with the water's second layer; always follows
  constexpr uint32_t kDevice = 0x82E2A7B0;
  constexpr uint32_t kSolidDepth = 0x82E1B598;       // the glows' depth surface
  constexpr uint32_t kSceneDepth = 0x82E1B560;       // with the see-through surfaces' depth

  // The render thread only, within one run of the stage: the arguments point into its stack frame.
  bool g_held = false;
  std::array<uint64_t, 8> g_arguments{}; // r3..r10
  std::atomic<bool> g_logged{false};

  void SetDepth(PPCContext &ctx, uint8_t *base, uint32_t surface)
  {
    ctx.r3.u64 = Load32(base, kDevice);
    ctx.r4.u64 = Load32(base, surface);
    sub_826E14A8(ctx, base);
  }
} // namespace

REX_HOOK_RAW(sub_825F40D0)
{
  if (uint32_t(ctx.lr) != kGlowsReturn || !REXCVAR_GET(pdz_fix_water_glows))
  {
    __imp__sub_825F40D0(ctx, base);
    return;
  }
  g_arguments = {ctx.r3.u64, ctx.r4.u64, ctx.r5.u64, ctx.r6.u64, ctx.r7.u64, ctx.r8.u64, ctx.r9.u64, ctx.r10.u64};
  g_held = true;
}

REX_HOOK_RAW(sub_82612BA0)
{
  const bool water = uint32_t(ctx.lr) == kWaterLayerReturn;
  __imp__sub_82612BA0(ctx, base);
  if (!water || !g_held)
  {
    return;
  }
  g_held = false;
  SetDepth(ctx, base, kSolidDepth);
  const auto &r = g_arguments;
  ctx.r3.u64 = r[0];
  ctx.r4.u64 = r[1];
  ctx.r5.u64 = r[2];
  ctx.r6.u64 = r[3];
  ctx.r7.u64 = r[4];
  ctx.r8.u64 = r[5];
  ctx.r9.u64 = r[6];
  ctx.r10.u64 = r[7];
  __imp__sub_825F40D0(ctx, base);
  SetDepth(ctx, base, kSceneDepth);
  if (!g_logged.exchange(true, std::memory_order_relaxed))
  {
    REXLOG_INFO("water_glows: glows drawn after the water");
  }
}
