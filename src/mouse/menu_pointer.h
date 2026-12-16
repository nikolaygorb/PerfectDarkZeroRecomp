// menu_pointer.h - the mouse in the game's menus: point, click, wheel.
#pragma once

#include <cstdint>

namespace rex::ui
{
  class Window;
} // namespace rex::ui

namespace menu_pointer
{
  // Once, after the main window has opened.
  void Attach(rex::ui::Window *window);
  void ApplyConfirmationInput(uint8_t *base, uint32_t user, uint32_t out);
} // namespace menu_pointer
