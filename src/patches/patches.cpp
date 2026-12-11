#include "patches.h"

void game_patches::ApplyStartupPatches()
{
  ApplyAspectRatioPatch();
  UpdateFov();
}
