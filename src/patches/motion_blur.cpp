#include "../game_cvars.h"
#include "patches.h"

uint8_t game_patches::MotionBlurFlag(uint8_t original)
{
  return REXCVAR_GET(pdz_disable_motion_blur) ? 0 : original;
}
