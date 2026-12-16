#include "controller.h"

#include <algorithm>
#include <cmath>
#include <rex/string/utf8.h>
#include "../../guest_memory.h"
#include "../input/slider_pointer.h"

REX_EXTERN(__imp__sub_82794EC0); // XuiSlider message handler

namespace pc_settings::xui
{
  namespace
  {
    std::string Caption(const Row &row)
    {
      // AUDIO's value and label share a 214-unit bar. The full setting name
      // stays in the scene header and the info card.
      if (row.key == "pdz_fov") return "FOV";
      if (row.key.ends_with("_scale")) return "SCALE";
      if (row.key.ends_with("_sensitivity")) return "SENSITIVITY";
      if (row.key.ends_with("_sharpness")) return "SHARPNESS";
      if (row.key == "present_fsr_sharpness_reduction") return "SOFTENING";
      return Upper(row.label);
    }
  }

  bool Controller::BuildSlider(Api &api, View &view)
  {
    const auto &entry = session.At(view.page.entry);
    if (entry.row.choices.empty()) return false;
    const uint32_t slider = api.Create("XuiSlider");
    if (!slider) return false;
    // AUDIO's native slider visual and dimensions. Use the plain base control:
    // DarkXuiMusic/SFXSlider also change audio volume in their message handlers.
    api.String(slider, "Id", "pdz_pc_row_0");
    api.String(slider, "Visual", "DarkSlider bar");
    api.String(slider, "Text", Caption(entry.row));
    api.Number(slider, "Width", 214.f);
    api.Number(slider, "Height", 59.f);
    api.Position(slider, std::array<float, 3>{373.f, 312.f, 0.f});
    api.Number(slider, "RangeMax", float(entry.row.choices.size() - 1));
    api.Number(slider, "RangeMin", 0.f);
    api.Number(slider, "Step", 1.f);
    if (!api.Add(view.scene, slider)) { api.Destroy(slider); return false; }
    api.Number(slider, "Value", float(session.ValueIndex(view.page.entry)));
    view.slider = api.Handle(slider);
    view.buttons.push_back(slider);

    // The game's own invisible focus watcher, as used by VIDEO's brightness
    // slider, selects the normal right-hand description card for this control.
    const uint32_t watch = api.Create("DarkXuiInfoWatchButton");
    if (!watch) return false;
    api.String(watch, "Id", "pdz_pc_slider_info");
    api.String(watch, "Target", "pdz_pc_row_0");
    api.String(watch, "InfoScene", InfoRoute(view.scene, 0));
    api.Number(watch, "Width", 0.f);
    api.Number(watch, "Height", 0.f);
    api.Number(watch, "Opacity", 0.f);
    api.Boolean(watch, "Tab", false);
    if (!api.Add(view.scene, watch)) { api.Destroy(watch); return false; }
    return true;
  }

  void Controller::ReadSlider(Api &api, const View &view)
  {
    if (!view.slider) return;
    float position = 0;
    if (api.ReadNumber(view.slider, "Value", position) && std::isfinite(position) && position >= 0)
      session.Select(view.page.entry, size_t(std::lround(position)));
  }

  void Controller::UpdateSliderPointer(Api &api, const View &view)
  {
    if (!view.slider || !view.focused) { ClearSliderPointer(); return; }
    const auto element = api.Object(view.slider);
    if (!guest::Readable(element, 216)) { ClearSliderPointer(); return; }
    SetSliderBounds(view.slider, guest::LoadF(api.base, element + 208),
        guest::LoadF(api.base, element + 212), guest::LoadF(api.base, element + 12),
        guest::LoadF(api.base, element + 16));
    const auto pointer = TakeSliderPointer();
    if (!pointer || pointer->slider != view.slider || !std::isfinite(pointer->fraction)) return;
    const auto &choices = session.At(view.page.entry).row.choices;
    if (choices.empty() || !session.Enabled(view.page.entry)) return;
    const auto value = size_t(std::lround(std::clamp(pointer->fraction, 0.f, 1.f) * float(choices.size() - 1)));
    api.Number(view.slider, "Value", float(value));
    session.Select(view.page.entry, value);
    api.Focus(view.slider, view.user);
  }
}

REX_HOOK_RAW(sub_82794EC0)
{
  auto &controller = pc_settings::xui::Get();
  std::lock_guard lock(controller.mutex);
  const auto instance = ctx.r3.u32, message = ctx.r4.u32;
  if (!controller.views.empty() && guest::Readable(message, 20, true) &&
      guest::Load32(base, message + 4) == 2015 && guest::Readable(instance, 76, true))
  {
    const auto data = guest::Load32(base, message + 16);
    if (guest::Readable(data, 16, true) && guest::Load32(base, data) == 0 &&
        guest::Load32(base, data + 4) == 1)
    {
      pc_settings::xui::Api api(ctx, base);
      const auto slider = api.Handle(guest::Load32(base, instance));
      for (const auto &[scene, view] : controller.views)
      {
        if (!view.slider || view.slider != slider) continue;
        controller.ReadSlider(api, view);
        // The base slider returns this 12-character UTF-16 buffer for its value
        // presenter. Format the real choice (58 / 0.50 / 1.25x), not its index.
        const auto text = rex::string::to_utf16(pc_settings::xui::ValueLabel(controller.session.At(view.page.entry)));
        const size_t count = std::min<size_t>(text.size(), 11);
        for (size_t i = 0; i <= count; ++i)
          guest::Store16(base, instance + 48 + uint32_t(i * 2), i < count ? text[i] : 0);
        guest::Store32(base, data + 12, instance + 48);
        guest::Store32(base, message + 8, 1);
        ctx.r3.u64 = 0;
        return;
      }
    }
  }
  __imp__sub_82794EC0(ctx, base);
}
