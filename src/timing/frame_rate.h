#pragma once

#include <cstdint>

namespace pdz::timing
{
  constexpr int32_t kConsoleFps = 30;
  constexpr int32_t kDefaultFps = 60;
  constexpr int32_t kMaxFps = 240;

  void InitializeFrameRate();
  void PaceFrame(bool gameplay);
}
