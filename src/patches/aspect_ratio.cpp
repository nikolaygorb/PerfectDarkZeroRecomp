#include <bit>

#include <rex/hook.h>
#include <rex/ui/display_aspect.h>

#include "../game_constants.h"
#include "../render/engine/device_layout.h"
#include "patches.h"
#include "memory.h"

REX_EXTERN(__imp__sub_826E0D20);  // D3DDevice_SetViewport(device, viewport)

namespace
{
  using pdz::engine::Be32;
  using pdz::engine::PutBe32;

  // The camera draws for the wider shape, which the presenter widens. 2D drawn
  // for 16:9 is narrowed back to the centred 16:9 part: everything after the
  // composition (HUD), and whole frames without one (menus, loading screens).
  float hud_scale = 1.0f;
  bool hud = false, composed = false;
  uint32_t device = 0;

  // As SetViewport computes PA_CL_VPORT_XSCALE / XOFFSET, scaled around the
  // render target's centre.
  void WriteViewport(uint8_t *base)
  {
    uint8_t *d = base + device;
    const float x = float(Be32(d + 12808)), half = float(Be32(d + 12816)) * 0.5f;
    const uint32_t surface = Be32(d + 12536);
    const float center = surface ? float((Be32(base + surface + 24) & 0x1FFF) + 1) * 0.5f : x + half;
    const float k = hud ? hud_scale : 1.0f;
    PutBe32(d + 11592, std::bit_cast<uint32_t>(half * k));
    PutBe32(d + 11596, std::bit_cast<uint32_t>(center + (x + half - center) * k));
    PutBe32(d + 40, Be32(d + 40) | 0x1F800);  // The viewport's dirty bits.
  }

  void SetHud(uint8_t *base, bool on)
  {
    if (hud == on || !device) return;
    hud = on;
    WriteViewport(base);
  }
}

REX_HOOK_RAW(sub_826E0D20)
{
  device = ctx.r3.u32;
  __imp__sub_826E0D20(ctx, base);
  if (hud) WriteViewport(base);
}

namespace game_patches
{
  void ApplyAspectRatioPatch()
  {
    namespace aspect = rex::ui::display_aspect;
    const auto ratio = aspect::Clamp(aspect::GetRequest().ratio, {16, 9}, {32, 9});
    if (ratio.valid() &&
        WriteGuestFloat(GameConstants::PatchConstants::kAspectRatioAddress, float(ratio.value())))
    {
      aspect::SetTitleFrameAspect(ratio);
      hud_scale = float(16.0 / 9.0 / ratio.value());
    }
  }

  void AfterComposition(uint8_t *base)
  {
    composed = true;
    if (hud_scale != 1.0f) SetHud(base, true);
  }

  void BeforeSwap(uint8_t *base)
  {
    if (hud_scale != 1.0f) SetHud(base, !composed);
    composed = false;
  }
}
