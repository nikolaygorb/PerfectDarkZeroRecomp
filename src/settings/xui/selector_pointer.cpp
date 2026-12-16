#include "../settings.h"

#include <cmath>
#include "controller.h"
#include "selector.h"
#include "../../guest_memory.h"

namespace pc_settings
{
  bool OnSelectorPointer(PPCContext &ctx, uint8_t *base, uint32_t handle,
                         float x, float y, bool click)
  {
    if (!click || !std::isfinite(x) || !std::isfinite(y)) return false;
    auto &controller = xui::Get();
    std::lock_guard lock(controller.mutex);
    const auto row = xui::FindSelector(controller, handle);
    if (!row || row->view.scene != controller.current_scene ||
        row->slot >= row->view.items.size() || !row->view.items[row->slot].enabled ||
        !row->view.items[row->slot].selection) return false;
    const auto instance = row->view.selectors[row->slot].instance;
    if (!guest::Readable(instance, 17) || !base[instance + 16]) return false;
    xui::Api api(ctx, base);
    // Hit the actual arrow text in Rare's selected visual, including its
    // animated placement. No duplicate arrow geometry or host input listener.
    for (auto child : api.Tree(handle))
    {
      auto text = api.String(child, "Text");
      const auto end = text.find_last_not_of(' ');
      if (end != std::string::npos) text.resize(end + 1);
      if (text != "<" && text != ">") continue;
      const auto element = api.Object(child);
      if (!guest::Readable(element, 216)) continue;
      const auto left = guest::LoadF(base, element + 208), top = guest::LoadF(base, element + 212);
      const auto width = guest::LoadF(base, element + 12), height = guest::LoadF(base, element + 16);
      if (!std::isfinite(left) || !std::isfinite(top) || !std::isfinite(width) ||
          !std::isfinite(height) || width <= 0 || height <= 0 ||
          x < left || x > left + width || y < top || y > top + height) continue;
      if (api.Focus(row->view.user) != handle) api.Focus(handle, row->view.user);
      xui::SelectorKey(api, instance, text == "<" ? 0x5812 : 0x5813);
      return true;
    }
    return false;
  }
}
