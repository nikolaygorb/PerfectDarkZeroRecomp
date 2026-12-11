#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace confirmation_pointer
{
  // Legends have wide invisible left padding; don't overlap OK and Cancel.
  inline uint16_t Action(std::u16string_view id, std::u16string_view parent,
                         float x, float y, float width, float height)
  {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(width) ||
        !std::isfinite(height) || width <= 0 || height <= 0 ||
        x < std::max(0.f, width - 130.f) || x > width ||
        y < 0 || y > std::min(height, 40.f)) return 0;
    return id == u"A_Button" && parent == u"buttonOK" ? 0x1000 :
           id == u"B_Button" && parent == u"buttonCancel" ? 0x2000 : 0;
  }

  class Press
  {
  public:
    void Start(uint16_t button, int64_t now) { button_ = button; until_ = now + 80; }
    uint16_t Poll(int64_t now) const { return now < until_ ? button_ : 0; }
    void Clear() { button_ = 0; until_ = 0; }
  private:
    uint16_t button_ = 0;
    int64_t until_ = 0;
  };
}
