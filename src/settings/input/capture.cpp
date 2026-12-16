#include "capture.h"

#include <chrono>
#include <algorithm>
#include <array>
#include <mutex>
#include <utility>
#include <rex/input/input_system.h>
#include <rex/runtime.h>
#include <rex/ui/keybinds.h>
#include <rex/ui/window.h>
#include <rex/ui/window_listener.h>

namespace pc_settings
{
  namespace
  {
    using Clock = std::chrono::steady_clock;
    using Key = rex::ui::VirtualKey;
    class Capture final : public rex::ui::WindowInputListener, public rex::ui::WindowListener
    {
    public:
      std::mutex mutex;
      rex::ui::Window *window = nullptr;
      rex::input::InputSystem *input = nullptr;
      bool active = false;
      size_t index = 0;
      bool append = false;
      bool single_key = false;
      Key pending_modifier = Key::kNone;
      std::array<bool, 256> swallowed_keys{};
      std::array<bool, 6> swallowed_buttons{};
      Clock::time_point ready;
      std::optional<CapturedBinding> result;

      bool Ready() const { return Clock::now() >= ready; }
      void Finish(std::optional<std::string> key)
      {
        if (!active) return;
        active = false;
        result = CapturedBinding{index, append, std::move(key)};
        if (input) input->RemoveUIInputBlocker();
      }

      static bool Modifier(Key key)
      {
        return key == Key::kShift || key == Key::kLShift || key == Key::kRShift ||
               key == Key::kControl || key == Key::kLControl || key == Key::kRControl ||
               key == Key::kMenu || key == Key::kLMenu || key == Key::kRMenu;
      }

      void OnKeyDown(rex::ui::KeyEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (!active) return;
        event.set_handled(true);
        swallowed_keys[size_t(event.virtual_key()) & 255] = true;
        if (!Ready() || event.prev_state()) return;
        const auto key = event.virtual_key();
        if (key == Key::kEscape) { Finish(std::nullopt); return; }
        if (key == Key::kDelete) { Finish(std::string{}); return; }
        if (Modifier(key)) { pending_modifier = key; return; }
        std::string name = rex::ui::VirtualKeyToString(key);
        if (name.empty()) return;
        if (single_key)
        {
          // A held modifier would make its release the binding.
          pending_modifier = Key::kNone;
          if (!event.is_shift_pressed() && !event.is_alt_pressed() && !event.is_ctrl_pressed())
            Finish(name);
          return;
        }
        if (event.is_shift_pressed()) name = "Shift+" + name;
        if (event.is_alt_pressed()) name = "Alt+" + name;
        if (event.is_ctrl_pressed()) name = "Ctrl+" + name;
        Finish(name);
      }

      void OnKeyUp(rex::ui::KeyEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (!std::exchange(swallowed_keys[size_t(event.virtual_key()) & 255], false)) return;
        event.set_handled(true);
        if (active && Ready() && event.virtual_key() == pending_modifier)
          Finish(rex::ui::VirtualKeyToString(event.virtual_key()));
      }

      void OnKeyChar(rex::ui::KeyEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (active || std::ranges::any_of(swallowed_keys, [](bool held) { return held; }))
          event.set_handled(true);
      }

      void OnMouseDown(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (!active) return;
        event.set_handled(true);
        swallowed_buttons[size_t(event.button())] = true;
        if (!Ready() || single_key) return;
        using Button = rex::ui::MouseEvent::Button;
        switch (event.button())
        {
        case Button::kLeft: Finish("LMB"); break;
        case Button::kRight: Finish("RMB"); break;
        case Button::kMiddle: Finish("MMB"); break;
        case Button::kX1: Finish("MB4"); break;
        case Button::kX2: Finish("MB5"); break;
        default: break;
        }
      }

      void OnMouseUp(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (std::exchange(swallowed_buttons[size_t(event.button())], false)) event.set_handled(true);
      }

      void OnMouseMove(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (active) event.set_handled(true);
      }

      void OnMouseWheel(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (!active) return;
        event.set_handled(true);
        if (!single_key && Ready() && event.scroll_y())
          Finish(event.scroll_y() > 0 ? "WheelUp" : "WheelDown");
      }

      void OnLostFocus(rex::ui::UISetupEvent &) override
      {
        std::lock_guard lock(mutex);
        Finish(std::nullopt);
        swallowed_keys.fill(false);
        swallowed_buttons.fill(false);
      }
      void OnDestroying(rex::ui::UIEvent &) override
      {
        std::lock_guard lock(mutex);
        Disconnect();
      }

      // Under mutex. The caller removes the listeners from the returned window.
      rex::ui::Window *Disconnect()
      {
        Finish(std::nullopt);
        input = nullptr;
        result.reset();
        swallowed_keys.fill(false);
        swallowed_buttons.fill(false);
        return std::exchange(window, nullptr);
      }
    } listener;
  }

  void AttachCapture(rex::ui::Window *window)
  {
    DetachCapture();
    if (!window) return;
    auto *runtime = rex::Runtime::instance();
    window->AddInputListener(&listener, 64);
    window->AddListener(&listener);
    std::lock_guard lock(listener.mutex);
    listener.window = window;
    listener.input = runtime ? dynamic_cast<rex::input::InputSystem *>(runtime->input_system()) : nullptr;
  }

  void DetachCapture()
  {
    rex::ui::Window *window;
    {
      std::lock_guard lock(listener.mutex);
      window = listener.Disconnect();
    }
    if (window)
    {
      window->RemoveInputListener(&listener);
      window->RemoveListener(&listener);
    }
  }

  bool StartCapture(size_t index, bool append, bool single_key)
  {
    std::lock_guard lock(listener.mutex);
    if (listener.active || !listener.window || !listener.input) return false;
    listener.result.reset();
    listener.index = index;
    listener.append = append;
    listener.single_key = single_key;
    listener.pending_modifier = Key::kNone;
    listener.ready = Clock::now() + std::chrono::milliseconds(200);
    listener.active = true;
    listener.input->AddUIInputBlocker();
    return true;
  }

  bool Capturing()
  {
    std::lock_guard lock(listener.mutex);
    return listener.active;
  }

  std::optional<CapturedBinding> TakeCapture()
  {
    std::lock_guard lock(listener.mutex);
    auto result = std::move(listener.result);
    listener.result.reset();
    return result;
  }

  void CancelCapture()
  {
    std::lock_guard lock(listener.mutex);
    listener.Finish(std::nullopt);
  }
}
