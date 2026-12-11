#include "../game_cvars.h"
#include "patches.h"

uint8_t game_patches::DepthOfFieldFlag(uint8_t original)
{
  return REXCVAR_GET(pdz_disable_depth_of_field) ? 0 : original;
}
