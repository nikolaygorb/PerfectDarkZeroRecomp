#pragma once

#include <cstddef>
#include <optional>
#include <string>

namespace rex::ui { class Window; }
namespace pc_settings
{
  struct CapturedBinding
  {
    size_t index;
    bool append;
    std::optional<std::string> key; // nullopt = cancelled; empty = clear
  };

  void AttachCapture(rex::ui::Window *window);
  void DetachCapture();
  // single_key: one keyboard key without modifiers, for rex::ui::RegisterBind hotkeys.
  bool StartCapture(size_t index, bool append, bool single_key);
  bool Capturing();
  std::optional<CapturedBinding> TakeCapture();
  void CancelCapture();
}
