#include "controller.h"

#include <algorithm>
#include <rex/logging.h>

namespace pc_settings::xui
{
  bool Controller::ObserveMainMenu(Api &api, const Source &created, uint32_t scene)
  {
    constexpr const char *name = "aid_darkxui_frontend_menu_gamemode";
    if (created.path.find(name) == std::string::npos && api.String(scene, "Id") != name)
      return false;
    if (!request_exit) return true;
    constexpr const char *id = "pdz_pc_exit_game";
    for (auto element : api.Tree(scene))
      if (api.String(element, "Id") == id) return true;

    // Match the three actual game-mode links, excluding the optional KillTV
    // entry and the A/B footer controls in the same scene.
    std::array<uint32_t, 4> buttons{};
    constexpr std::array paths = {"menu_storymode_xur", "multi_connection_xur", "options_main_xur"};
    for (auto button : Navigation(api, scene))
    {
      const auto path = api.String(button, "PressPath");
      for (size_t i = 0; i < paths.size(); ++i)
        if (path.ends_with(paths[i])) buttons[i] = button;
    }
    if (!buttons[0] || !buttons[1] || !buttons[2])
    {
      REXLOG_WARN("Main menu: couldn't find Missions, Combat Arena and Options");
      return true;
    }
    const auto anchor = buttons[2], parent = api.Parent(anchor);
    if (!parent) return true;
    const auto button = api.Create("DarkXuiInfoNavButton");
    if (!button) return true;
    api.Style(anchor, button);
    const auto visual = api.String(anchor, "Visual");
    api.String(button, "Visual", visual.empty() ? "DarkButton" : visual);
    api.String(button, "Id", id);
    api.String(button, "Text", "EXIT GAME");
    api.String(button, "PressPath", ActionRoute(scene, "exit_game"));
    api.String(button, "InfoScene", InfoRoute(0, kExitGameInfo));
    api.Boolean(button, "Enabled", true);
    if (!api.Add(parent, button)) { api.Destroy(button); return true; }
    buttons[3] = button;

    EntryPoint entry{scene, button, 255, {}};
    entry.id = id;
    entry.closes_game = true;
    entry.above = anchor;
    entry.below = buttons[0];
    std::array<float, 3> first{}, at{};
    api.ReadPosition(buttons[0], first);
    api.ReadPosition(anchor, at);
    constexpr float spacing = 62.f;
    // Leave room beneath the fourth button for the stock information card.
    const float top = std::min(first[1], 460.f - 3.f * spacing);
    for (size_t i = 0; i < buttons.size(); ++i)
    {
      std::array<float, 3> position = at;
      if (i < 3) api.ReadPosition(buttons[i], position);
      position[1] = top + float(i) * spacing;
      api.Position(buttons[i], position);
      entry.positions.emplace_back(buttons[i], position);
      api.String(buttons[i], "NavUp", api.String(buttons[(i + 3) % 4], "Id"));
      api.String(buttons[i], "NavDown", api.String(buttons[(i + 1) % 4], "Id"));
    }
    entry_points.push_back(std::move(entry));
    REXLOG_INFO("Main menu: added Exit Game as the fourth entry");
    return true;
  }

  void Controller::ExitGame(Api &api, uint32_t scene)
  {
    const bool registered = std::ranges::any_of(entry_points, [&](const EntryPoint &entry)
        { return entry.scene == scene && entry.closes_game; });
    if (!registered || !request_exit || !api.Object(scene)) return;
    REXLOG_INFO("Main menu: Exit Game requested");
    request_exit();
  }
}
