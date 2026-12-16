#include "patches.h"
#include <rex/input/device.h>

#include <array>
#include <chrono>
#include <mutex>

namespace game_patches
{
  void ApplyStickHold(uint32_t user, uint8_t *state)
  {
    if (user >= rex::input::kMaxGuestUsers)
    {
      return;
    }

    const auto read_be_i16 = [](const uint8_t *bytes)
    {
      const uint16_t value = (uint16_t(bytes[0]) << 8) | bytes[1];
      return static_cast<int16_t>(value);
    };
    const auto write_be_i16 = [](uint8_t *bytes, int16_t value)
    {
      const auto unsigned_value = static_cast<uint16_t>(value);
      bytes[0] = static_cast<uint8_t>(unsigned_value >> 8);
      bytes[1] = static_cast<uint8_t>(unsigned_value);
    };

    int16_t right_x = read_be_i16(state + 12);
    int16_t right_y = read_be_i16(state + 14);

    // The MNK driver drains its accumulated mouse delta on every poll.
    // Keep each user's last nonzero sample for a short decay window.
    struct HeldStick
    {
      std::mutex mutex;
      int64_t last_nonzero_time_ms = 0;
      int16_t x = 0;
      int16_t y = 0;
    };
    static std::array<HeldStick, rex::input::kMaxGuestUsers> held_sticks;
    constexpr int64_t kHoldWindowMs = 80;

    auto &held = held_sticks[user];
    const std::lock_guard lock(held.mutex);
    const int64_t now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::steady_clock::now().time_since_epoch())
                               .count();

    if (right_x != 0 || right_y != 0)
    {
      held.x = right_x;
      held.y = right_y;
      held.last_nonzero_time_ms = now_ms;
    }
    else
    {
      const int64_t elapsed = now_ms - held.last_nonzero_time_ms;
      if (elapsed >= 0 && elapsed < kHoldWindowMs)
      {
        const double decay = 1.0 - static_cast<double>(elapsed) / static_cast<double>(kHoldWindowMs);
        right_x = static_cast<int16_t>(held.x * decay);
        right_y = static_cast<int16_t>(held.y * decay);
        write_be_i16(state + 12, right_x);
        write_be_i16(state + 14, right_y);
      }
    }
  }

}
