// move_stop.cpp - Joanna stops when the stick is let go, at any frame rate.
//
// Ported from PerfectDarkZeroRestored (MIT) src/mod/move_stop_Mon30Nov.cpp (TU3 sub_82698258).
//
// Rare's move adds speed * dt to the position and reads the speed back as (after - before) / dt, which is how walls
// take speed away. The controls then ease that speed to zero. The position is a 32-bit float: above 30 fps its
// rounding returns the last few steps of speed unchanged every frame, so she creeps on (about 1 cm/s at 120 fps,
// more further from the level's origin).
// Here a speed read back within that rounding is the speed asked for. Walls, edges and pushes change it by far more.
#include <atomic>
#include <cmath>
#include <cstdint>
#include <limits>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "../guest_memory.h"

REXCVAR_DEFINE_BOOL(pdz_fix_move_stop, true, "Gameplay",
                    "Joanna stops when the stick is let go (above 30 fps she kept creeping about 1 cm/s)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_826884C8); // the player's speed-driven move: (r3 character, r4 mover, f1 = dt)

namespace
{
  using namespace guest;

  // The mover: the speed read back, position, the speed asked for (then the one read back), whether that one is used.
  constexpr uint32_t kSpeed = 328, kPosition = 360, kInput = 372, kInputUsed = 620;
  constexpr float kMaxDt = 0.1f;
  // The position passes through the ground and wall checks, which work at the whole vector's size.
  constexpr float kRoundingSteps = 4.0f;
  std::atomic<bool> g_logged{false};
} // namespace

REX_HOOK_RAW(sub_826884C8)
{
  const uint32_t character = ctx.r3.u32, mover = ctx.r4.u32;
  const float dt = float(ctx.f1.f64);
  const bool ours = REXCVAR_GET(pdz_fix_move_stop) && IsPointer(character) && IsPointer(mover) &&
                    Load32(base, character) == kPlayerVtable && base[mover + kInputUsed] != 0 && dt > 0.0f &&
                    dt <= kMaxDt; // dt 0: a teleport
  if (!ours)
  {
    __imp__sub_826884C8(ctx, base);
    return;
  }
  const float asked = std::hypot(LoadF(base, mover + kInput), LoadF(base, mover + kInput + 8));
  __imp__sub_826884C8(ctx, base);

  const float x = LoadF(base, mover + kSpeed), z = LoadF(base, mover + kSpeed + 8);
  const float read = std::hypot(x, z);
  if (!(read > 0.0f) || read == asked)
  {
    return;
  }
  const float size = std::hypot(LoadF(base, mover + kPosition), LoadF(base, mover + kPosition + 4),
                                LoadF(base, mover + kPosition + 8));
  const float step = std::nextafter(size, std::numeric_limits<float>::infinity()) - size;
  if (!(std::fabs(read - asked) <= kRoundingSteps * step / dt))
  {
    return; // a wall, an edge or a push: Rare's reading stands
  }
  const float scale = asked / read;
  for (const uint32_t speed : {kSpeed, kInput})
  {
    StoreF(base, mover + speed, x * scale);
    StoreF(base, mover + speed + 8, z * scale);
  }
  if (!g_logged.exchange(true, std::memory_order_relaxed))
  {
    REXLOG_INFO("move_stop: speed kept as asked, {:.4f} cm/s (read back {:.4f}, dt {:.4f})", asked, read, dt);
  }
}
