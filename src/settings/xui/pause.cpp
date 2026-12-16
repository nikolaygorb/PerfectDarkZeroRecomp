#include "controller.h"

#include <algorithm>

namespace pc_settings::xui
{
  std::optional<PauseEntries> FindPauseEntries(Api &api, uint32_t scene)
  {
    // OPTIONS is Tab1. Its controls must stay inside this scene: the tab
    // scene owns visibility and only navigates controls in the active tab.
    for (auto tab : api.Tree(scene))
    {
      if (api.String(tab, "Id") != "Tab1") continue;
      PauseEntries entries;
      entries.parent = tab;
      for (auto child : api.Children(tab))
      {
        const auto id = api.String(child, "Id");
        if (id == "buttonControls" || id == "buttonGameSetup" || id == "buttonVideo" ||
            id == "buttonAudio" || id == "buttonSaveDevice" || id == "buttonAbandon")
          entries.rows.push_back(child);
      }
      if (entries.rows.size() < 4) continue;
      std::ranges::sort(entries.rows, [&](uint32_t a, uint32_t b)
      {
        std::array<float, 3> left{}, right{};
        api.ReadPosition(a, left);
        api.ReadPosition(b, right);
        return left[1] < right[1];
      });
      entries.insert = entries.rows.size();
      for (size_t i = 0; i < entries.rows.size(); ++i)
        if (api.String(entries.rows[i], "Id") == "buttonAbandon") entries.insert = i;
      return entries;
    }
    return std::nullopt;
  }
}
