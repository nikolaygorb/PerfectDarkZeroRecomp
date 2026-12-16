#pragma once

#include <cstdint>
#include <optional>

namespace rex::ui { class Window; }
namespace pc_settings
{
  struct SliderPointer { uint32_t slider; float fraction; };
  void AttachSliderPointer(rex::ui::Window *window);
  void DetachSliderPointer();
  void SetSliderBounds(uint32_t slider, float x, float y, float width, float height);
  void ClearSliderPointer();
  std::optional<SliderPointer> TakeSliderPointer();
}
