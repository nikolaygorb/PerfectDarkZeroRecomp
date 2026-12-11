#include "../game_cvars.h"
#include "patches.h"

REXCVAR_DEFINE_BOOL(pdz_disable_view_bob, false, "Gameplay",
                    "Disable the game camera bob while moving")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

uint64_t game_patches::ViewBobOption(uint64_t original)
{
  return REXCVAR_GET(pdz_disable_view_bob) ? 0 : original;
}
