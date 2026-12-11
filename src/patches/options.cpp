#include "generated/default/perfectdarkzerorecomp_init.h"

#include <rex/hook.h>

#include "patches.h"

REX_EXTERN(__imp__sub_823AFC00);

REX_HOOK_RAW(sub_823AFC00)
{
  const uint32_t option = ctx.r3.u32;
  __imp__sub_823AFC00(ctx, base);
  switch (option)
  {
  case 52: ctx.r3.u64 = game_patches::ViewBobOption(ctx.r3.u64); break;
  case 54: ctx.r3.u64 = game_patches::StaticCrosshairOption(ctx.r3.u64); break;
  }
}
