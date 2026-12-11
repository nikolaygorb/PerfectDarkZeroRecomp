#pragma once

#include <cstdint>

namespace game_patches
{
  void ApplyStartupPatches();
  void ApplyAspectRatioPatch();
  void UpdateFov();

  uint8_t MotionBlurFlag(uint8_t original);
  uint8_t DepthOfFieldFlag(uint8_t original);
  uint64_t ViewBobOption(uint64_t original);
  uint64_t StaticCrosshairOption(uint64_t original);
}
