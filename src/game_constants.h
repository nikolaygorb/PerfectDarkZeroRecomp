// game_constants.h - Game-specific constants
#pragma once

#include <cstdint>

namespace GameConstants
{
  constexpr uint32_t kCodeBase = 0x82140000;
  constexpr uint32_t kCodeEnd = 0x82CE62AC;
  constexpr uint32_t kImageBase = 0x82000000;
  constexpr uint32_t kImageSize = 0x013D0000;
}

namespace GameConstants::PatchConstants
{
  // Base camera FoV, multiplied by the native zoom factor. The compiler merged
  // every 58.0f into this one constant, so it isn't only the camera's: the
  // render pass sub_825F0AD0 also reads it, as a size in pixels.
  constexpr uint32_t kFovAddress = 0x820EC228;
  constexpr float kFovOriginal = 58.0f;
  constexpr float kFovMin = 40.0f;
  constexpr float kFovMax = 120.0f;

  // Every 16.0f / 9.0f, merged: the video setup copies it into the device's aspect at start.
  constexpr uint32_t kAspectRatioAddress = 0x820EC158;

  struct LanguagePatch
  {
    std::uintptr_t call_site;
    std::uint32_t address;
    std::uint32_t max_language;
  };

  // sub_82393540 -> sub_82394750, which builds the loc path from the language global.
  constexpr LanguagePatch Language()
  {
    return LanguagePatch{
        0x82393690,
        0x82D280E8,
        10};
  }
}
