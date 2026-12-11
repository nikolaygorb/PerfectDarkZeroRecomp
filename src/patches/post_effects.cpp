#include "generated/default/perfectdarkzerorecomp_init.h"

#include <rex/hook.h>

#include "../game_cvars.h"
#include "patches.h"
#include "memory.h"

REX_EXTERN(__imp__sub_822074C8);

REX_HOOK_RAW(sub_822074C8)
{
  if (!base || (!REXCVAR_GET(pdz_disable_motion_blur) &&
                !REXCVAR_GET(pdz_disable_depth_of_field)))
  {
    __imp__sub_822074C8(ctx, base);
    return;
  }

  uint8_t *packet = base + ctx.r3.u32;
  const game_patches::ScopedByteOverride motion_blur(
      packet + 728, game_patches::MotionBlurFlag(packet[728]));
  const game_patches::ScopedByteOverride depth_of_field(
      packet + 726, game_patches::DepthOfFieldFlag(packet[726]));
  __imp__sub_822074C8(ctx, base);
}
