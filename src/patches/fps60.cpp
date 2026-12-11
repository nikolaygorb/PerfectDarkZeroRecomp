#include "generated/default/perfectdarkzerorecomp_init.h"

#include <rex/hook.h>

#include "../game_cvars.h"
#include "../game_constants.h"

REX_EXTERN(__imp__sub_826CE6B8);

REX_HOOK_RAW(sub_826CE6B8)
{
  const auto patch = GameConstants::PatchConstants::Fps60();
  if (ctx.lr == patch.call_site &&
      REXCVAR_GET(pdz_fps60_unlock))
  {
    ctx.r7.u32 = (ctx.r7.u32 & patch.preserve_mask) | patch.set_bits;
  }

  __imp__sub_826CE6B8(ctx, base);
}

