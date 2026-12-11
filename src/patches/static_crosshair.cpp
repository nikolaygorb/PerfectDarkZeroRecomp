#include "../game_cvars.h"
#include "patches.h"

REXCVAR_DEFINE_BOOL(pdz_static_crosshair, false, "Gameplay",
                    "Keep the crosshair size fixed instead of expanding with movement and firing")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

uint64_t game_patches::StaticCrosshairOption(uint64_t original)
{
  return REXCVAR_GET(pdz_static_crosshair) ? 1 : original;
}
