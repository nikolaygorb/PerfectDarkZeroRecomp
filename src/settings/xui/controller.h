#pragma once

#include <array>
#include <functional>
#include <mutex>
#include <memory>
#include <unordered_map>
#include <utility>
#include "api.h"
#include "pages.h"
#include "row_values.h"

namespace pc_settings::xui
{
  struct SelectorRow { uint32_t handle = 0, instance = 0; };
  struct Source { std::string base, path; bool pause = false; std::string template_path; };
  struct View
  {
    uint32_t scene = 0, parent = 0, anchor = 0, header = 0;
    uint32_t user = 255;
    uint32_t slider = 0;
    bool focused = false;
    std::vector<uint32_t> stock;
    std::vector<uint32_t> buttons;
    std::vector<uint32_t> navigation_buttons;
    std::vector<SelectorRow> selectors;
    std::vector<uint32_t> value_controls;
    std::unique_ptr<RowValues> values;
    std::vector<Item> items;
    Page page;
    std::optional<size_t> last_selection;
    Source source;
    std::array<uint32_t, 3> back{};
    std::string drawn_title;
  };
  struct EntryPoint
  {
    uint32_t scene, button, user;
    std::vector<std::pair<uint32_t, std::array<float, 3>>> positions;
    uint32_t above = 0, below = 0;
    std::string id = "pdz_pc_entry";
    bool closes_game = false;
  };
  struct InfoView
  {
    uint32_t owner, header, description;
    size_t slot;
    std::string drawn_title, drawn_body;
  };
  struct PauseEntries
  {
    uint32_t parent = 0;
    std::vector<uint32_t> rows;
    size_t insert = 0;
    // Combat Arena only: the neighbours of the new row, and the row spacing.
    uint32_t above = 0, exit = 0;
    float pitch = 0.f;
  };

  class Controller
  {
  public:
    std::recursive_mutex mutex;
    Session session;
    Capabilities caps;
    Source source;
    std::unordered_map<uint32_t, View> views;
    std::unordered_map<uint32_t, InfoView> info_views;
    std::vector<EntryPoint> entry_points;
    uint32_t current_scene = 0;
    bool available = false, building = false;
    // Set by Shutdown: guest threads may run until the title is joined.
    bool closed = false;
    std::function<void()> request_exit;
    bool CheckAvailability();
    void Observe(Api &api, const Source &created, uint32_t scene);
    bool ObserveMainMenu(Api &api, const Source &created, uint32_t scene);
    void ExitGame(Api &api, uint32_t scene);
    bool Build(Api &api, uint32_t scene, const Page &page);
    bool BuildSlider(Api &api, View &view);
    void ReadSlider(Api &api, const View &view);
    void UpdateSliderPointer(Api &api, const View &view);
    void Refresh(Api &api, View &view);
    void Action(Api &api, uint32_t scene, const std::string &action);
    bool BuildInfo(Api &api, uint32_t scene, uint32_t owner, size_t slot);
    void RefreshInfo(Api &api, InfoView &info);
    void Captured();
  };
  Controller &Get();
  std::vector<uint32_t> Navigation(Api &api, uint32_t scene);
  std::optional<PauseEntries> FindPauseEntries(Api &api, uint32_t scene);
}
