#include "generated/default/perfectdarkzerorecomp_init.h"

#include <rex/hook.h>

#include "../game_cvars.h"
#include <atomic>
#include <chrono>

REX_EXTERN(__imp__sub_82AC4CB8);

REX_HOOK_RAW(sub_82AC4CB8)
{
  const uint32_t state_address = ctx.r4.u32;
  __imp__sub_82AC4CB8(ctx, base);

  if (!base || !state_address || ctx.r3.u32 != 0)
  {
    return;
  }

  uint8_t *state = base + state_address;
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

  // The MNK driver drains its accumulated mouse delta on every poll
  // Hold the last nonzero sample and let it decay over a short window instead.
  static std::atomic<int64_t> last_nonzero_time_ms{0};
  static std::atomic<int16_t> held_x{0};
  static std::atomic<int16_t> held_y{0};
  constexpr int64_t kHoldWindowMs = 80;

  const int64_t now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now().time_since_epoch())
                             .count();

  if (right_x != 0 || right_y != 0)
  {
    held_x.store(right_x, std::memory_order_relaxed);
    held_y.store(right_y, std::memory_order_relaxed);
    last_nonzero_time_ms.store(now_ms, std::memory_order_relaxed);
  }
  else
  {
    const int64_t elapsed = now_ms - last_nonzero_time_ms.load(std::memory_order_relaxed);
    if (elapsed >= 0 && elapsed < kHoldWindowMs)
    {
      const double decay = 1.0 - static_cast<double>(elapsed) / static_cast<double>(kHoldWindowMs);
      right_x = static_cast<int16_t>(held_x.load(std::memory_order_relaxed) * decay);
      right_y = static_cast<int16_t>(held_y.load(std::memory_order_relaxed) * decay);
      write_be_i16(state + 12, right_x);
      write_be_i16(state + 14, right_y);
    }
  }
}

