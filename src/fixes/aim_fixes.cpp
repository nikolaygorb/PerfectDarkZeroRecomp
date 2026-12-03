// aim_fixes.cpp - Rare's zoomed auto-aim overshoot (PerfectDarkZeroRestored (MIT)).
//
// The weapon aim (sub_822397C8) divides its screen point by 1 - zoom, but auto-aim projects the bent point with the
// zoomed field of view already restored, so a bent zoomed shot lands 1 / (1 - zoom) times as far from the crosshair.
#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>

#include "../guest_memory.h"

REXCVAR_DEFINE_BOOL(pdz_fix_autoaim_zoom_bend, true, "Gameplay",
                    "Zoomed shots bent by auto-aim land on the target instead of overshooting it")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_822397C8); // shot direction (player, screen point, ...)

namespace
{
  using namespace guest;

  constexpr uint32_t kWeaponAimReturn = 0x82578860;
  constexpr uint32_t kPlayerZoom = 0x1A9C;
  constexpr uint32_t kPlayerBentPoint = 0x1F58;
  constexpr uint32_t kPlayerReticle = 0x1F60 + 0x30;
} // namespace

REX_HOOK_RAW(sub_822397C8)
{
  const uint32_t player = ctx.r3.u32;
  const uint32_t point = ctx.r4.u32;
  const float zoom = uint32_t(ctx.lr) == kWeaponAimReturn && IsPointer(player) && point == player + kPlayerBentPoint &&
                             REXCVAR_GET(pdz_fix_autoaim_zoom_bend)
                         ? LoadF(base, player + kPlayerZoom)
                         : 0.0f;
  if (!(zoom > 0.0f && zoom < 1.0f))
  {
    __imp__sub_822397C8(ctx, base);
    return;
  }
  uint32_t saved[2];
  for (uint32_t i = 0; i < 2; ++i)
  {
    const uint32_t at = point + i * 4;
    saved[i] = Load32(base, at);
    const float reticle = LoadF(base, player + kPlayerReticle + i * 4);
    StoreF(base, at, reticle + (LoadF(base, at) - reticle) * (1.0f - zoom));
  }
  __imp__sub_822397C8(ctx, base);
  Store32(base, point, saved[0]);
  Store32(base, point + 4, saved[1]);
}
