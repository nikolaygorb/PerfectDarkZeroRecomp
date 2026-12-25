#include "selector.h"

#include <algorithm>
#include <rex/string/utf8.h>
#include "controller.h"
#include "../../guest_memory.h"

REX_EXTERN(__imp__sub_823F3020); // DarkXuiValueButton message handler
REX_EXTERN(__imp__sub_823F4B98); // next value
REX_EXTERN(__imp__sub_823F4BE8); // previous value

namespace
{
  std::optional<pc_settings::xui::SelectorRef> Owned(
      pc_settings::xui::Controller &controller, uint8_t *base, uint32_t instance)
  {
    if (!guest::Readable(instance, 156, true)) return {};
    return pc_settings::xui::FindSelector(controller, guest::Load32(base, instance + 4));
  }
}

REX_HOOK_RAW(sub_823F3020)
{
  auto &controller = pc_settings::xui::Get();
  std::lock_guard lock(controller.mutex);
  const auto instance = ctx.r3.u32, message = ctx.r4.u32;
  const auto row = Owned(controller, base, instance);
  if (!row || !guest::Readable(message, 20, true))
  { __imp__sub_823F3020(ctx, base); return; }
  const auto kind = guest::Load32(base, message + 4);
  const auto data = guest::Load32(base, message + 16);
  if (kind == 19)
  {
    // Keep Rare's edit mode, selected visual, focus and sounds. Replace only
    // its GameValue binding; PC settings belong to Session until Apply.
    row->view.selectors[row->slot].instance = instance;
    guest::Store32(base, instance + 12, UINT32_MAX);
    base[instance + 16] = 0;
    pc_settings::xui::Api api(ctx, base);
    const auto visual = rex::string::to_utf16(api.String(row->view.selectors[row->slot].handle, "Visual"));
    const auto count = std::min<size_t>(visual.size(), 63);
    for (size_t i = 0; i <= count; ++i)
      guest::Store16(base, instance + 18 + uint32_t(i * 2), i < count ? visual[i] : 0);
    guest::Store16(base, instance + 144, 0);
    ctx.r3.u64 = 0;
    return;
  }
  if (kind == 39)
  {
    // The original timer polls profile settings. Our enabled state and values
    // are refreshed from the draft instead, including dependent options.
    guest::Store32(base, message + 8, 1);
    ctx.r3.u64 = 0;
    return;
  }
  if (kind == 2015 && guest::Readable(data, 20, true) &&
      guest::Load32(base, data) == 0 && guest::Load32(base, data + 4) == 1)
  {
    auto &view = row->view;
    if (view.values)
    {
      const auto content = pc_settings::xui::Describe(view.page, controller.session, view.source.pause);
      view.values->Reply(base, row->slot,
          row->slot < content.items.size() ? content.items[row->slot].value : "", data, message);
    }
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_823F3020(ctx, base);
}

REX_HOOK_RAW(sub_823F4B98)
{
  auto &controller = pc_settings::xui::Get();
  std::lock_guard lock(controller.mutex);
  if (const auto row = Owned(controller, base, ctx.r3.u32))
  {
    pc_settings::xui::StepSelector(controller, *row, true);
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_823F4B98(ctx, base);
}

REX_HOOK_RAW(sub_823F4BE8)
{
  auto &controller = pc_settings::xui::Get();
  std::lock_guard lock(controller.mutex);
  if (const auto row = Owned(controller, base, ctx.r3.u32))
  {
    pc_settings::xui::StepSelector(controller, *row, false);
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_823F4BE8(ctx, base);
}
