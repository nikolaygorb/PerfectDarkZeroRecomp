#pragma once

#include <cstdint>

namespace game_patches
{
  bool WriteGuestBytes(uint32_t address, const uint8_t *bytes, uint32_t size);
  // Big-endian; skips the write when the value is already there.
  bool WriteGuestFloat(uint32_t address, float value);

  // Override a byte only while the guest consumes it; preserve profile/script state.
  class ScopedByteOverride
  {
  public:
    ScopedByteOverride(uint8_t *address, uint8_t value)
        : address_(address), original_(*address)
    {
      *address_ = value;
    }
    ~ScopedByteOverride() { *address_ = original_; }
    ScopedByteOverride(const ScopedByteOverride &) = delete;
    ScopedByteOverride &operator=(const ScopedByteOverride &) = delete;

  private:
    uint8_t *address_;
    uint8_t original_;
  };
}
