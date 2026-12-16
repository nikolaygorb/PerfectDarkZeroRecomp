#include "slider_pointer.h"

#include <algorithm>
#include <chrono>
#include <mutex>
#include <utility>
#include <rex/cvar.h>
#include <rex/ui/window.h>
#include <rex/ui/window_listener.h>
#include "../../mouse/mouse_look.h"

namespace pc_settings
{
  namespace
  {
    using Clock = std::chrono::steady_clock;
    class Listener final : public rex::ui::WindowInputListener, public rex::ui::WindowListener
    {
    public:
      std::mutex mutex;
      rex::ui::Window *window = nullptr;
      uint32_t slider = 0;
      float x = 0, y = 0, width = 0, height = 0;
      bool dragging = false;
      Clock::time_point refreshed;
      std::optional<SliderPointer> pending;

      bool Active() const
      {
        return slider && window && window->HasFocus() && width > 0 && height > 0 &&
            Clock::now() - refreshed < std::chrono::milliseconds(250) &&
            rex::cvar::GetFlagByName("mnk_mode") == "true" &&
            rex::cvar::GetFlagByName("pdz_mouse_menu_pointer") == "true" &&
            !pdz::mouse::MouseLook::Get().OverlayActive();
      }

      std::pair<float, float> Point(const rex::ui::MouseEvent &event) const
      {
        return {float(event.x()) * 1280.f / std::max(1u, window->GetActualPhysicalWidth()),
                float(event.y()) * 720.f / std::max(1u, window->GetActualPhysicalHeight())};
      }

      void OnMouseDown(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (event.button() != rex::ui::MouseEvent::Button::kLeft || !Active()) return;
        const auto [px, py] = Point(event);
        if (px < x || px > x + width || py < y || py > y + height) return;
        dragging = true;
        pending = SliderPointer{slider, std::clamp((px - x) / width, 0.f, 1.f)};
        event.set_handled(true);
      }

      void OnMouseMove(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (!dragging) return;
        if (!Active()) { dragging = false; return; }
        pending = SliderPointer{slider, std::clamp((Point(event).first - x) / width, 0.f, 1.f)};
        event.set_handled(true);
      }

      void OnMouseUp(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (!dragging || event.button() != rex::ui::MouseEvent::Button::kLeft) return;
        if (Active()) pending = SliderPointer{slider, std::clamp((Point(event).first - x) / width, 0.f, 1.f)};
        dragging = false;
        event.set_handled(true);
      }

      void OnLostFocus(rex::ui::UISetupEvent &) override
      {
        std::lock_guard lock(mutex);
        dragging = false;
        pending.reset();
      }
      void OnDestroying(rex::ui::UIEvent &) override
      {
        std::lock_guard lock(mutex);
        window = nullptr;
        dragging = false;
        pending.reset();
      }
    } listener;
  }

  void AttachSliderPointer(rex::ui::Window *window)
  {
    DetachSliderPointer();
    if (!window) return;
    window->AddInputListener(&listener, 33);
    window->AddListener(&listener);
    std::lock_guard lock(listener.mutex);
    listener.window = window;
  }

  void DetachSliderPointer()
  {
    rex::ui::Window *window;
    {
      std::lock_guard lock(listener.mutex);
      listener.slider = 0;
      listener.dragging = false;
      listener.pending.reset();
      window = std::exchange(listener.window, nullptr);
    }
    if (!window) return;
    window->RemoveInputListener(&listener);
    window->RemoveListener(&listener);
  }

  void SetSliderBounds(uint32_t slider, float x, float y, float width, float height)
  {
    std::lock_guard lock(listener.mutex);
    listener.slider = slider;
    listener.x = x; listener.y = y; listener.width = width; listener.height = height;
    listener.refreshed = Clock::now();
  }

  void ClearSliderPointer()
  {
    std::lock_guard lock(listener.mutex);
    listener.slider = 0;
    listener.dragging = false;
    listener.pending.reset();
  }

  std::optional<SliderPointer> TakeSliderPointer()
  {
    std::lock_guard lock(listener.mutex);
    auto result = listener.pending;
    listener.pending.reset();
    return result;
  }
}
