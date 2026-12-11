#include <array>

#include "../game_cvars.h"
#include "../game_constants.h"
#include "patches.h"
#include "memory.h"

namespace game_patches
{
  void ApplyAspectRatioPatch()
  {
    if (!REXCVAR_GET(pdz_aspect_ratio_16_9))
    {
      return;
    }

    const auto patch = GameConstants::PatchConstants::AspectRatio();
    const std::array<uint8_t, 4> bytes{
        static_cast<uint8_t>(patch.value >> 24),
        static_cast<uint8_t>(patch.value >> 16),
        static_cast<uint8_t>(patch.value >> 8),
        static_cast<uint8_t>(patch.value)};
    WriteGuestBytes(static_cast<uint32_t>(patch.address), bytes.data(),
                    static_cast<uint32_t>(bytes.size()));
  }
}
