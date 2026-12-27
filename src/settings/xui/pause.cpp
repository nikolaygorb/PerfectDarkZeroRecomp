#include "controller.h"

#include <algorithm>

namespace pc_settings::xui
{
  namespace
  {
    // Combat Arena menus end with "Exit" and hold rows the game shows or hides
    // by mode (Purchase, Select Gadget, Change Team, Game Chat).
    bool FindArenaNeighbours(Api &api, PauseEntries &entries)
    {
      const auto children = api.Children(entries.parent);
      const auto find = [&](const std::string &id) -> uint32_t
      {
        if (id.empty()) return 0;
        for (auto child : children)
          if (api.String(child, "Id") == id) return child;
        return 0;
      };
      entries.exit = find("Exit");
      if (!entries.exit) return false;
      entries.above = find(api.String(entries.exit, "NavUp"));
      // These two rows are never hidden, so their distance is the row spacing.
      const auto controls = find("buttonControls");
      const auto next = controls ? find(api.String(controls, "NavDown")) : 0;
      std::array<float, 3> first{}, second{};
      if (next && api.ReadPosition(controls, first) && api.ReadPosition(next, second))
        entries.pitch = second[1] - first[1];
      return true;
    }
  }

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
      if (FindArenaNeighbours(api, entries) && (!entries.above || entries.pitch <= 0.f))
        return std::nullopt;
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
