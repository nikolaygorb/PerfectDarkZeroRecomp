#include "generated/default/perfectdarkzerorecomp_init.h"
#include <rex/hook.h>
#include "guest_memory.h"

#include "../patches/patches.h"
#include "menu_pointer.h"

REX_EXTERN(__imp__sub_82AC4CB8);

REX_HOOK_RAW(sub_82AC4CB8)
{
  const uint32_t user = ctx.r3.u32;
  const uint32_t out = ctx.r4.u32;
  __imp__sub_82AC4CB8(ctx, base);
  if (ctx.r3.u32 != 0 || !base || !out || !guest::Readable(out, 16, true)) return;
  // XamInputGetState resolves the any-user index to slot 0.
  const uint32_t stick_user = (user & 0xFF) == 0xFF ? 0 : user;
  game_patches::ApplyStickHold(stick_user, base + out);
  menu_pointer::ApplyConfirmationInput(base, user, out);
}
