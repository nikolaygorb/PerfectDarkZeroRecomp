#pragma once

#include <array>
#include <cstdint>
#include <string>
#include "pages.h"

namespace pc_settings::xui
{
  // The native value presenter retains a guest UTF-16 pointer. Its text must
  // live with the page, rather than in a temporary PPC call frame.
  class RowValues
  {
  public:
    RowValues();
    ~RowValues();
    RowValues(const RowValues &) = delete;
    RowValues &operator=(const RowValues &) = delete;
    bool Valid() const { return address_ != 0; }
    void Set(uint8_t *base, size_t slot, const std::string &text);
    void Reply(uint8_t *base, size_t slot, const std::string &text,
               uint32_t data, uint32_t message);
    uint32_t At(size_t slot) const;
    void Abandon() { address_ = 0; }

  private:
    static constexpr uint32_t kCharacters = 256;
    uint32_t address_ = 0;
    std::array<std::string, kMaxRows> drawn_;
  };
}
