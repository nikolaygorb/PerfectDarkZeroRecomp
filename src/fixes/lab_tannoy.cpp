// lab_tannoy.cpp - Laboratory's endless power cut announcement. From PerfectDarkZeroRestored (MIT).
//
// While the power is off the level script repeats "we apologize for the delay" every 30-60 s, for good if the player
// never restores it.
#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>

#include "../guest_memory.h"

REXCVAR_DEFINE_BOOL(pdz_fix_lab_tannoy_repeat, true, "Gameplay",
                    "Laboratory's power cut apology plays three times per power cut, not until the mission ends")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_82313500); // announcement scheduler (level script)

namespace
{
  using namespace guest;

  constexpr uint32_t kPending = 1132;
  constexpr uint32_t kPendingNone = 0;
  constexpr uint32_t kPendingPower = 2;
  constexpr uint32_t kInterval = 2372;
  constexpr float kPowerCutInterval = 10.0f; // only right after the power goes: "power failure", not the apology
  constexpr int kApologiesMax = 3;           // as many as were recorded

  int g_apologies = 0;
} // namespace

REX_HOOK_RAW(sub_82313500)
{
  const uint32_t script = ctx.r3.u32;
  const uint32_t before = Load32(base, script + kPending);
  const bool apology = LoadF(base, script + kInterval) != kPowerCutInterval;
  __imp__sub_82313500(ctx, base);
  const uint32_t after = Load32(base, script + kPending);
  if (before == kPendingPower && after == kPendingNone)
  {
    g_apologies = apology ? g_apologies + 1 : 0;
  }
  // Taken back rather than left pending: a pending one would also block the ordinary announcements after the power
  // is restored.
  else if (before == kPendingNone && after == kPendingPower && apology && g_apologies >= kApologiesMax &&
           REXCVAR_GET(pdz_fix_lab_tannoy_repeat))
  {
    Store32(base, script + kPending, kPendingNone);
  }
}
