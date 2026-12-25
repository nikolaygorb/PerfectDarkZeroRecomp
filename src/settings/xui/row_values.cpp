#include "row_values.h"

#include <algorithm>
#include <cstring>
#include <rex/runtime.h>
#include <rex/string/utf8.h>
#include <rex/system/xmemory.h>
#include "controller.h"
#include "../../guest_memory.h"

REX_EXTERN(__imp__sub_8278CF50); // XuiControl message handler

namespace pc_settings::xui
{
  RowValues::RowValues()
  {
    if (auto *runtime = rex::Runtime::instance())
      if (auto *memory = runtime->memory())
      {
        address_ = memory->SystemHeapAlloc(kMaxRows * kCharacters * 2);
        if (address_) std::memset(runtime->virtual_membase() + address_, 0, kMaxRows * kCharacters * 2);
      }
  }

  RowValues::~RowValues()
  {
    if (!address_) return;
    if (auto *runtime = rex::Runtime::instance())
      if (auto *memory = runtime->memory()) memory->SystemHeapFree(address_);
  }

  uint32_t RowValues::At(size_t slot) const
  {
    return address_ && slot < kMaxRows ? address_ + uint32_t(slot) * kCharacters * 2 : 0;
  }

  void RowValues::Set(uint8_t *base, size_t slot, const std::string &text)
  {
    const auto address = At(slot);
    if (!address || drawn_[slot] == text) return;
    const auto wide = rex::string::to_utf16(text);
    const size_t count = std::min<size_t>(wide.size(), kCharacters - 1);
    for (size_t i = 0; i <= count; ++i)
      guest::Store16(base, address + uint32_t(i * 2), i < count ? wide[i] : 0);
    drawn_[slot] = text;
  }

  void RowValues::Reply(uint8_t *base, size_t slot, const std::string &text,
                        uint32_t data, uint32_t message)
  {
    Set(base, slot, Upper(text));
    guest::Store32(base, data + 12, At(slot));
    // Preserve the native font-size override (-1 means use the presenter's
    // font). A zero here makes the value text invisible.
    guest::Store32(base, message + 8, 1);
  }
}

REX_HOOK_RAW(sub_8278CF50)
{
  auto &controller = pc_settings::xui::Get();
  std::lock_guard lock(controller.mutex);
  const auto control = ctx.r3.u32, message = ctx.r4.u32;
  if (!controller.views.empty() && guest::Readable(message, 20, true) &&
      guest::Load32(base, message + 4) == 2015 && guest::Readable(control, 4))
  {
    const auto data = guest::Load32(base, message + 16);
    if (guest::Readable(data, 20, true) && guest::Load32(base, data) == 0 &&
        guest::Load32(base, data + 4) == 1)
    {
      pc_settings::xui::Api api(ctx, base);
      const auto handle = api.Handle(guest::Load32(base, control));
      for (auto &[scene, view] : controller.views)
      {
        if (!view.values) continue;
        const auto found = std::ranges::find(view.value_controls, handle);
        if (found == view.value_controls.end()) continue;
        const size_t slot = size_t(found - view.value_controls.begin());
        const auto content = pc_settings::xui::Describe(view.page, controller.session, view.source.pause);
        view.values->Reply(base, slot, slot < content.items.size() ? content.items[slot].value : "",
                           data, message);
        ctx.r3.u64 = 0;
        return;
      }
    }
  }
  __imp__sub_8278CF50(ctx, base);
}
