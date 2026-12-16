#include "memory.h"

#include <bit>
#include <cstring>

#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/xmemory.h>

namespace game_patches
{
  bool WriteGuestBytes(uint32_t address, const uint8_t *bytes, uint32_t size)
  {
    if (!bytes || !size)
    {
      REXLOG_WARN("Cannot apply game patch at guest address {:08X}: empty patch data", address);
      return false;
    }

    auto *rt = rex::Runtime::instance();
    auto *memory = rt ? rt->memory() : nullptr;
    auto *heap = memory ? memory->LookupHeap(address) : nullptr;
    if (!heap)
    {
      REXLOG_WARN("Cannot apply game patch at guest address {:08X}: no guest heap", address);
      return false;
    }

    const uint64_t last_address = static_cast<uint64_t>(address) + size - 1;
    if (last_address > UINT32_MAX ||
        address / heap->page_size() != last_address / heap->page_size())
    {
      REXLOG_WARN("Cannot apply game patch at guest address {:08X}: range crosses a guest page",
                  address);
      return false;
    }

    constexpr uint32_t writable = rex::memory::kMemoryProtectRead |
                                  rex::memory::kMemoryProtectWrite;
    uint32_t old_protect{};
    if (!heap->Protect(address, size, writable, &old_protect))
    {
      REXLOG_WARN("Cannot make guest range {:08X}+{:X} writable for game patch", address, size);
      return false;
    }

    std::memcpy(memory->TranslateVirtual(address), bytes, size);
    if (!heap->Protect(address, size, old_protect, nullptr))
    {
      REXLOG_WARN("Cannot restore guest protection for game patch at {:08X}", address);
      return false;
    }
    return true;
  }

  bool WriteGuestFloat(uint32_t address, float value)
  {
    const uint32_t bits = std::bit_cast<uint32_t>(value);
    const uint8_t bytes[] = {uint8_t(bits >> 24), uint8_t(bits >> 16), uint8_t(bits >> 8),
                             uint8_t(bits)};
    auto *rt = rex::Runtime::instance();
    if (rt && std::memcmp(rt->memory()->TranslateVirtual(address), bytes, sizeof(bytes)) == 0)
    {
      return true;
    }
    return WriteGuestBytes(address, bytes, sizeof(bytes));
  }
}
