#include "model.h"

#include <algorithm>
#include <cmath>
#include <fmt/format.h>

namespace pc_settings
{
  std::string Unquote(const std::string &value)
  {
    try { return toml::parse("value = " + value)["value"].value_or(value); }
    catch (const toml::parse_error &) { return value; }
  }

  namespace
  {
    bool Include(const Row &row)
    {
      if (row.page == "Game" || row.kind == RowKind::kKeybind) return true;
      if (row.key == "user_language") return true;
      if (row.page == "Controls")
        return row.key != "input_backend" && row.action.empty();
      if (row.page == "Display") return row.key != "monitor";
      if (row.page != "Graphics") return false;
      static const char *keys[] = {"native_resolution_scale", "native_temporal_upscaler",
          "native_scene_upscale", "native_fsr_sharpness", "native_frame_generation",
          "present_effect", "present_fsr_sharpness_reduction", "present_cas_additional_sharpness",
          "swap_post_effect", "anisotropic_override", "pdz_disable_motion_blur",
          "pdz_disable_depth_of_field", "pdz_far_lighting", "pdz_light_draw_distance"};
      return std::ranges::any_of(keys, [&](const char *key) { return row.key == key; });
    }

    void Bindings(std::vector<Row> &rows)
    {
      const std::pair<const char *, const char *> keys[] = {
          {"a", "A / Interact"}, {"b", "B / Back"}, {"x", "X"}, {"y", "Y"},
          {"left_trigger", "Left trigger"}, {"right_trigger", "Right trigger"},
          {"left_shoulder", "Left shoulder"}, {"right_shoulder", "Right shoulder"},
          {"lstick_up", "Move forward"}, {"lstick_down", "Move backward"},
          {"lstick_left", "Move left"}, {"lstick_right", "Move right"},
          {"lstick_press", "Left stick click"}, {"rstick_up", "Look up"},
          {"rstick_down", "Look down"}, {"rstick_left", "Look left"},
          {"rstick_right", "Look right"}, {"rstick_press", "Right stick click"},
          {"dpad_up", "D-pad up"}, {"dpad_down", "D-pad down"},
          {"dpad_left", "D-pad left"}, {"dpad_right", "D-pad right"},
          {"back", "Back / Scoreboard"}, {"start", "Start / Pause"}, {"guide", "Guide"}};
      for (auto [key, label] : keys)
      {
        Row row;
        row.key = std::string("keybind_") + key;
        row.label = label;
        row.page = "Bindings";
        row.file = "mapping";
        row.kind = RowKind::kKeybind;
        row.help = "Keyboard and mouse assignments. Replace, add a key, or clear this action.";
        rows.push_back(std::move(row));
      }
    }
  }

  std::vector<Row> Catalog(const std::filesystem::path &schema, const Capabilities &caps,
                           std::string &error)
  {
    rex::launcher::Manifest manifest;
    if (!rex::launcher::LoadManifest(schema, manifest, error)) return {};
    std::vector<Row> rows;
    for (auto row : manifest.rows)
    {
      if (!Include(row) || row.key.empty()) continue;
      if (row.key == "user_language") row.page = "Game";
      // The guest video mode and the camera's aspect are set at start.
      if (row.key == "resolution" || row.key == "display_aspect") row.restart = true;
      if (row.kind == RowKind::kKeybind) row.page = "Bindings";
      if (row.source == "display_modes") row.choices = caps.resolutions;
      if (row.kind == RowKind::kToggle)
        row.choices = {{"false", row.invert ? "On" : "Off", ""},
                       {"true", row.invert ? "Off" : "On", ""}};
      if (row.kind == RowKind::kSlider && row.step > 0)
      {
        for (int i = 0, count = std::min(1000, int(std::round((row.max - row.min) / row.step)));
             i <= count; ++i)
        {
          const double value = row.min + i * row.step;
          const auto text = row.integer ? std::to_string(int(std::round(value))) : fmt::format("{:.6g}", value);
          row.choices.push_back({text, fmt::format("{:.{}f}{}", value, row.decimals, row.suffix), ""});
        }
      }
      std::erase_if(row.choices, [&](const Choice &choice) { return !caps.Allows(choice.only); });
      if (row.key == "native_temporal_upscaler" || row.key == "native_frame_generation")
      {
        const bool generation = row.key == "native_frame_generation";
        std::erase_if(row.choices, [&](const Choice &choice)
        {
          const auto provider = Unquote(choice.value);
          if (provider == "fsr3") return generation ? !caps.fg3 : !caps.fsr3;
          if (provider == "fsr4") return generation ? !caps.fg4 : !caps.fsr4;
          if (provider == "xess") return !caps.xess;
          if (provider == "dlss") return generation ? !caps.dlss_fg : !caps.dlss;
          return false;
        });
      }
      rows.push_back(std::move(row));
    }
    Bindings(rows);
    return rows;
  }
}
