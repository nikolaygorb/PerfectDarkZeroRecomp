#include "generated/default/perfectdarkzerorecomp_init.h"

#include <rex/hook.h>

#include "../game_cvars.h"
#include "memory.h"

REXCVAR_DEFINE_BOOL(pdz_disable_waypoints, false, "Gameplay",
                    "Hide the game navigation waypoints")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_82273680);

REX_HOOK_RAW(sub_82273680)
{
  if (!REXCVAR_GET(pdz_disable_waypoints))
  {
    __imp__sub_82273680(ctx, base);
    return;
  }

  constexpr uint32_t kWaypointFlags = 0x82E41931;
  const game_patches::ScopedByteOverride hidden(
      base + kWaypointFlags, base[kWaypointFlags] | 1);
  __imp__sub_82273680(ctx, base);
}
