#include "../game_cvars.h"
#include "../game_constants.h"
#include "patches.h"
#include "memory.h"

namespace game_patches
{
  void UpdateFov()
  {
    // Called on the guest thread before the camera update. The UI changes
    // only the cvar; it never writes guest memory or changes page protection.
    WriteGuestFloat(GameConstants::PatchConstants::kFovAddress,
                    static_cast<float>(REXCVAR_GET(pdz_fov)));
  }
}
