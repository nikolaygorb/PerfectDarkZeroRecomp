#pragma once

#include <cstdint>

namespace game_patches
{
  void ApplyStartupPatches();
  void ApplyAspectRatioPatch();
  void AfterComposition(uint8_t *base);
  void BeforeSwap(uint8_t *base);
  void UpdateFov();
  void ApplyStickHold(uint32_t user, uint8_t *state);

  uint8_t MotionBlurFlag(uint8_t original);
  uint8_t DepthOfFieldFlag(uint8_t original);
}
