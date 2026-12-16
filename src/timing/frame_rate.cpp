#include "frame_rate.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <string>

#include <rex/hook.h>
#include <rex/thread.h>

#include "generated/default/perfectdarkzerorecomp_init.h"
#include "../game_cvars.h"

REX_EXTERN(__imp__sub_826CE6B8);

namespace pdz::timing
{
  namespace
  {
    constexpr int32_t kScriptedMaxFps = 60;
    constexpr uint32_t kFlipCallSite = 0x826CFBB0;
    constexpr uint32_t kFlipIntervalMask = 0xFFFF0000;
    std::atomic<int32_t> target_fps{kDefaultFps};

    void UpdateFrameRate()
    {
      const auto fps = std::clamp(REXCVAR_GET(pdz_target_fps), kConsoleFps, kMaxFps);
      // The console's 30 FPS mode flips every other 60 Hz vblank. Other rates flip every vblank.
      const auto vblank_rate = fps == kConsoleFps ? 2 * fps : fps;
      rex::cvar::SetFlagByName("guest_vblank_rate", std::to_string(vblank_rate));
      target_fps.store(fps, std::memory_order_relaxed);
    }
  }

  void InitializeFrameRate()
  {
    if (rex::cvar::GetFlagSource("pdz_target_fps") == rex::cvar::Source::kDefault &&
        !REXCVAR_GET(pdz_fps60_unlock))
    {
      rex::cvar::SetFlagByName("pdz_target_fps", std::to_string(kConsoleFps));
    }
    static const bool subscribed = []
    {
      rex::cvar::RegisterChangeCallback("pdz_target_fps", [](auto, auto) { UpdateFrameRate(); });
      return true;
    }();
    (void)subscribed;
    UpdateFrameRate();
  }

  void PaceFrame(bool gameplay)
  {
    using Clock = std::chrono::steady_clock;
    static thread_local Clock::time_point previous{};

    const auto target = target_fps.load(std::memory_order_relaxed);
    const auto limit = gameplay ? target : std::min(target, kScriptedMaxFps);
    // Guest vblank normally paces gameplay. Scripted scenes also need the render
    // thread limiter because their timing depends on how often they submit frames.
    if (gameplay && rex::cvar::Query<bool>("vsync"))
    {
      previous = {};
      return;
    }

    const auto interval = std::chrono::nanoseconds{1'000'000'000 / limit};
    if (previous != Clock::time_point{})
    {
      const auto remaining = std::chrono::ceil<std::chrono::microseconds>(previous + interval - Clock::now());
      if (remaining > std::chrono::microseconds::zero())
      {
        rex::thread::Sleep(remaining);
      }
    }
    previous = Clock::now();
  }
}

REX_HOOK_RAW(sub_826CE6B8)
{
  using namespace pdz::timing;
  if (ctx.lr == kFlipCallSite)
  {
    const uint32_t interval = target_fps.load(std::memory_order_relaxed) == kConsoleFps ? 2 : 1;
    ctx.r7.u32 = (ctx.r7.u32 & ~kFlipIntervalMask) | (interval << 16);
  }

  __imp__sub_826CE6B8(ctx, base);
}
