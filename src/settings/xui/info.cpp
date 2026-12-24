#include "controller.h"

#include <sstream>
#include "../input/capture.h"

namespace pc_settings::xui
{
  namespace
  {
    std::string Heading(const std::string &text)
    {
      std::istringstream words(Upper(text));
      std::string result, word;
      size_t line = 0;
      while (words >> word)
      {
        if (line && line + word.size() + 1 > 14) { result += "\r\n"; line = 0; }
        if (line) { result += ' '; ++line; }
        result += word;
        line += word.size();
      }
      return result;
    }

    std::string Compact(std::string text)
    {
      // The game's info column is narrow. Keep a complete first sentence
      // where possible and always retain the restart requirement.
      const bool restart = text.find("restart") != std::string::npos;
      constexpr size_t limit = 190;
      if (text.size() > limit)
      {
        const auto sentence = text.find(". ");
        const auto end = sentence != std::string::npos && sentence < limit ? sentence + 1
                                                                          : text.rfind(' ', limit);
        text.resize(end == std::string::npos ? limit : end);
        if (!text.empty() && text.back() != '.') text += "...";
      }
      if (restart && text.find("restart") == std::string::npos) text += "\nRestart required.";
      return text;
    }
  }

  bool Controller::BuildInfo(Api &api, uint32_t scene, uint32_t owner, size_t slot)
  {
    InfoView info{owner, 0, 0, slot, {}, {}};
    for (auto element : api.Tree(scene))
    {
      const auto id = api.String(element, "Id");
      if (id == "level name") info.header = element;
      if (id == "location text") info.description = element;
      if (id == "button name1") api.Boolean(element, "Show", false);
    }
    if (!info.header || !info.description) return false;
    // Keep Rare's font, color, alignment, wrapping, parent and transforms.
    if (owner || slot != kExitGameInfo)
    {
      api.Number(info.header, "PointSize", 20.f);
      api.Number(info.description, "PointSize", 18.f);
      api.Number(info.description, "Height", 260.f);
    }
    info_views.insert_or_assign(scene, std::move(info));
    RefreshInfo(api, info_views.at(scene));
    return true;
  }

  void Controller::RefreshInfo(Api &api, InfoView &info)
  {
    std::string title = "PC SETTINGS";
    std::string body = available
        ? "Configure display, graphics, keyboard/mouse bindings and PC game options. Entries marked [R] require a restart."
        : session.Message();
    if (!info.owner && info.slot == kExitGameInfo)
    {
      title = "EXIT GAME";
      body = "Close Perfect Dark Zero and return to the desktop.";
    }
    else if (info.owner)
    {
      const auto owner = views.find(info.owner);
      if (owner == views.end()) return;
      const auto content = Describe(owner->second.page, session, owner->second.source.pause);
      if (info.slot >= content.items.size()) return;
      const auto &item = content.items[info.slot];
      title = item.label;
      body = item.help;
      if (!content.help.empty() && content.help != body)
        body = content.help + "\n" + body;
      if (Capturing())
      {
        const auto &page = owner->second.page;
        body = page.kind == PageKind::kBinding && SingleKeyBinding(session.At(page.entry).row)
            ? "Press a single key. Esc cancels; Delete clears."
            : "Press a key, mouse button or wheel direction. Esc cancels; Delete clears.";
      }
    }
    title = Heading(title);
    body = Compact(std::move(body));
    if (info.drawn_title != title)
    {
      api.String(info.header, "Text", title);
      info.drawn_title = title;
    }
    if (info.drawn_body != body)
    {
      api.String(info.description, "Text", body);
      info.drawn_body = body;
    }
  }
}
