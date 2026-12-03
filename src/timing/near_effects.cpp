// Keep nearby particle buffers moving when they leave the view for a frame.
// Ported from PerfectDarkZeroRestored (MIT), src/mod/fx_probe_Fri27Nov.cpp;
#include <cmath>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>

#include "../guest_memory.h"

REXCVAR_DEFINE_BOOL(pdz_fix_near_effects, true, "Gameplay",
                    "Nearby visual effects move every frame instead of catching up after leaving the view")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_DOUBLE(pdz_near_effects_distance, 12.0, "Gameplay",
                      "Distance from an active listener, in metres, for pdz_fix_near_effects")
    .range(1.0, 100.0)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_826058E8);

namespace
{
  using namespace guest;

  constexpr uint32_t kBufferEmitter = 0x440C;
  constexpr uint32_t kBufferThreshold = 0x4414;
  constexpr uint32_t kEmitterPosition = 0x64;
  constexpr uint32_t kListeners = 0x82D3DEAC;
  constexpr uint32_t kListenerCount = 6;
  constexpr uint32_t kListenerPosition = 128;
  constexpr uint32_t kListenerActive = 160;

  bool NearListener(const uint8_t *base, uint32_t emitter)
  {
    if (!Readable(emitter, kEmitterPosition + 12))
    {
      return false;
    }
    const float x = LoadF(base, emitter + kEmitterPosition);
    const float y = LoadF(base, emitter + kEmitterPosition + 4);
    const float z = LoadF(base, emitter + kEmitterPosition + 8);
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
    {
      return false;
    }
    const double distance = REXCVAR_GET(pdz_near_effects_distance) * 100.0;
    for (uint32_t i = 0; i < kListenerCount; ++i)
    {
      const uint32_t listener = Load32(base, kListeners + i * 4);
      if (!Readable(listener, kListenerActive + 1) || !base[listener + kListenerActive])
      {
        continue;
      }
      const double dx = double(x) - LoadF(base, listener + kListenerPosition);
      const double dy = double(y) - LoadF(base, listener + kListenerPosition + 4);
      const double dz = double(z) - LoadF(base, listener + kListenerPosition + 8);
      if (dx * dx + dy * dy + dz * dz < distance * distance)
      {
        return true;
      }
    }
    return false;
  }
} // namespace

REX_HOOK_RAW(sub_826058E8)
{
  const uint32_t buffer = ctx.r3.u32;
  bool smooth = false;
  uint32_t threshold = 0;
  if (REXCVAR_GET(pdz_fix_near_effects) && IsPointer(buffer) &&
      buffer <= 0xFFFF0000u - kBufferThreshold - 4 && Readable(buffer + kBufferEmitter, 12, true))
  {
    // Rare gives a buffer not drawn last frame a 0.5 s threshold. Use the visible-buffer
    // threshold for this call only; Rare still owns particle time, spawning and lifetime.
    threshold = Load32(base, buffer + kBufferThreshold);
    smooth = LoadF(base, buffer + kBufferThreshold) > 0.0f &&
             NearListener(base, Load32(base, buffer + kBufferEmitter));
    if (smooth)
    {
      Store32(base, buffer + kBufferThreshold, 0);
    }
  }
  __imp__sub_826058E8(ctx, base);
  if (smooth)
  {
    Store32(base, buffer + kBufferThreshold, threshold);
  }
}
