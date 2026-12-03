// ai_fixes.cpp - bugs in Rare's enemy AI, present at 30 fps too; each fix does what the code was meant to do.
//
// Ported from PerfectDarkZeroRestored (MIT) src/mod/ai_game_fixes.cpp and ai_cover_fixes.cpp
#include <bit>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <numbers>
#include <string>
#include <unordered_set>
#include <utility>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/ppc/stack.h>

#include "../guest_memory.h"

REXCVAR_DEFINE_BOOL(pdz_fix_ai_grenade_height, true, "Gameplay",
                    "Enemies aim grenades at targets more than 3 m above or below with Rare's 1.3 scale")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(pdz_fix_ai_dodge_facing, true, "Gameplay",
                    "Enemy dodges pick all four facings (FacingRight never played)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(pdz_fix_ai_dodge_clearance, true, "Gameplay",
                    "Enemy backwards dodges check for room behind, not in front")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(pdz_fix_ai_corner_speed, true, "Gameplay",
                    "Enemies slow down at 85-90 degree path corners instead of stopping")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(pdz_fix_ai_cover_min_distance, true, "Gameplay",
                    "Enemies pick cover at least 10 m from the player, as the cover re-check requires")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(pdz_fix_ai_cover_grace, true, "Gameplay",
                    "Enemy cover tests give their 5 s / 6 s grace from arrival, not from the start of the walk")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(pdz_fix_ai_cover_peek_roll, true, "Gameplay",
                    "Enemies in cover use the alternate peeks 1 time in 3, as Rare's roll intends")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(pdz_fix_ai_speech_remap, true, "Gameplay",
                    "A guard whose voice lacks a scripted line says its own line instead of nothing")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_821B2E88); // cover goal A pad picker
REX_EXTERN(__imp__sub_821B2DC8); // cover goal B pad picker
REX_EXTERN(__imp__sub_82155EB8); // cover goal pad filter (pad, search)
REX_EXTERN(__imp__sub_821C6AC8); // move-to-cover task constructor
REX_EXTERN(__imp__sub_821C7268); // move-to-cover task update
REX_EXTERN(__imp__sub_8214DA40); // one-shot speech remap (character, event) -> event
REX_EXTERN(sub_821FAB60); // cue name -> cue, -1 when no loaded bank has it

namespace
{
  using namespace guest;

  // AI21: the dodge type in the caller's r31 reaches its clearance ray through this flag.
  constexpr uint32_t kDodgeLeftBackwards = 150;
  constexpr uint32_t kDodgeRightBackwards = 152;
  thread_local bool t_dodge_behind = false;

  // AI35
  constexpr uint32_t kSearchTarget = 112;
  constexpr uint32_t kPadPosition = 16;
  constexpr float kRecheckMin2 = 1.0e6f;
  thread_local int t_cover_pick = 0;

  // AI8
  constexpr uint32_t kTaskState = 12;
  constexpr uint32_t kTaskSequence = 60;
  constexpr uint32_t kTaskLastSight = 112;
  constexpr uint32_t kTaskLastInArc = 120;
  constexpr uint32_t kStateRunning = 1;
  std::mutex g_cover_mutex;
  std::unordered_set<uint32_t> g_cover_arrived;

  // AI49
  constexpr uint32_t kEventNames = 0x82D2A3C0;
  constexpr uint32_t kVoiceNames = kEventNames + 692;
  constexpr uint32_t kVoiceNameSize = 36;
  constexpr uint32_t kVoiceCount = 26;
  constexpr uint32_t kEventCount = 171;
  constexpr uint32_t kCharacterVoice = 12704;

  void CoverPick(PPCContext &ctx, uint8_t *base, void (*picker)(PPCContext &, uint8_t *))
  {
    ++t_cover_pick;
    picker(ctx, base);
    --t_cover_pick;
  }

  bool WithinRecheck(const uint8_t *base, uint32_t pad, uint32_t search)
  {
    const uint32_t target = Load32(base, search + kSearchTarget);
    if (!IsPointer(target))
    {
      return false;
    }
    float d2 = 0.0f;
    for (uint32_t i = 0; i < 3; ++i)
    {
      const float d = LoadF(base, pad + kPadPosition + i * 4) - LoadF(base, target + i * 4);
      d2 += d * d;
    }
    return d2 <= kRecheckMin2;
  }

  bool Arrived(const uint8_t *base, uint32_t task)
  {
    if (Load32(base, task + kTaskState) != kStateRunning || Load32(base, task + kTaskSequence) != 0)
    {
      return false;
    }
    std::lock_guard lock(g_cover_mutex);
    return g_cover_arrived.insert(task).second;
  }

  void StoreDouble(uint8_t *base, uint32_t address, double value)
  {
    const uint64_t bits = std::bit_cast<uint64_t>(value);
    Store32(base, address, uint32_t(bits >> 32));
    Store32(base, address + 4, uint32_t(bits));
  }

  std::string GuestString(const uint8_t *base, uint32_t address, size_t limit)
  {
    std::string s;
    while (IsPointer(address) && s.size() < limit && base[address + s.size()])
    {
      s += char(base[address + s.size()]);
    }
    return s;
  }

  bool VoiceHasLine(PPCContext &ctx, uint8_t *base, uint32_t voice, uint32_t event)
  {
    const std::string voice_name = GuestString(base, kVoiceNames + voice * kVoiceNameSize, kVoiceNameSize - 4);
    const std::string event_name = GuestString(base, Load32(base, kEventNames + event * 4), 80);
    if (voice_name.empty() || event_name.empty())
    {
      return true;
    }
    for (const char *suffix : {"", "_MALE"})
    {
      const std::string cue = "XACT_SOUNDBANK_" + voice_name + "_" + event_name + suffix;
      rex::CallFrame frame(ctx);
      rex::ppc::stack_guard guard(frame.ctx);
      frame.ctx.r3.u64 = rex::ppc::stack_push_string(frame.ctx, base, cue.c_str());
      sub_821FAB60(frame.ctx, base);
      if (int32_t(frame.ctx.r3.u32) != -1)
      {
        return true;
      }
    }
    return false;
  }
} // namespace

// AI18, before 821ABB48 in sub_821ABA00: the 300 cm test sits behind the 100 cm one and never passes.
bool PdzAiGrenadeHeight(PPCRegister &height_gap, PPCRegister &scale)
{
  if (!REXCVAR_GET(pdz_fix_ai_grenade_height) || !(height_gap.f64 > 300.0))
  {
    return false;
  }
  scale.f64 = double(1.3f);
  return true;
}

// AI20, before 821CB638 in sub_821CB0C0: rand() % 3 picks one of four facings.
void PdzAiDodgeFacing(PPCRegister &roll, PPCRegister &facing)
{
  if (REXCVAR_GET(pdz_fix_ai_dodge_facing))
  {
    facing.u64 = roll.u32 % 4;
  }
}

// AI21, before the clearance call at 821CB664 (r31 = the dodge type).
void PdzAiDodgeType(PPCRegister &type)
{
  t_dodge_behind = REXCVAR_GET(pdz_fix_ai_dodge_clearance) &&
                   (type.u32 == kDodgeLeftBackwards || type.u32 == kDodgeRightBackwards);
}

// AI21, before 821CAC98 in sub_821CAC10: the ray direction is the character's yaw.
void PdzAiDodgeClearance(PPCRegister &f1, PPCRegister &yaw)
{
  if (std::exchange(t_dodge_behind, false))
  {
    yaw.f64 += std::numbers::pi;
    f1.f64 = yaw.f64;
  }
}

// AI23, before the loop bound in the three corner speed lookups: i < n - 2 leaves the last segment out.
void PdzAiCornerSpeed(PPCRegister &points)
{
  if (REXCVAR_GET(pdz_fix_ai_corner_speed))
  {
    points.s64 += 1;
  }
}

// AI8, before 821C6BC8 in sub_821C6AC8: rand01() * 3 == 0 almost never holds.
void PdzAiCoverPeekRoll(PPCRegister &roll)
{
  if (REXCVAR_GET(pdz_fix_ai_cover_peek_roll))
  {
    roll.f64 = std::floor(roll.f64);
  }
}

REX_HOOK_RAW(sub_821B2E88)
{
  CoverPick(ctx, base, __imp__sub_821B2E88);
}

REX_HOOK_RAW(sub_821B2DC8)
{
  CoverPick(ctx, base, __imp__sub_821B2DC8);
}

REX_HOOK_RAW(sub_82155EB8)
{
  const uint32_t pad = ctx.r3.u32;
  const uint32_t search = ctx.r4.u32;
  __imp__sub_82155EB8(ctx, base);
  if (t_cover_pick > 0 && (ctx.r3.u32 & 0xFF) && REXCVAR_GET(pdz_fix_ai_cover_min_distance) &&
      WithinRecheck(base, pad, search))
  {
    ctx.r3.u64 = 0;
  }
}

REX_HOOK_RAW(sub_821C6AC8)
{
  const uint32_t task = ctx.r3.u32;
  __imp__sub_821C6AC8(ctx, base);
  std::lock_guard lock(g_cover_mutex);
  g_cover_arrived.erase(task);
}

REX_HOOK_RAW(sub_821C7268)
{
  const uint32_t task = ctx.r3.u32;
  if (REXCVAR_GET(pdz_fix_ai_cover_grace) && Arrived(base, task))
  {
    const double now = LoadF(base, kAiClock);
    StoreDouble(base, task + kTaskLastSight, now);
    StoreDouble(base, task + kTaskLastInArc, now);
  }
  __imp__sub_821C7268(ctx, base);
}

// AI49: Nightclub remaps 12 gangsters' first sighting lines to a Mansion line only troopers recorded.
REX_HOOK_RAW(sub_8214DA40)
{
  const uint32_t character = ctx.r3.u32;
  const uint32_t event = ctx.r4.u32;
  __imp__sub_8214DA40(ctx, base);
  const uint32_t remapped = ctx.r3.u32;
  if (remapped == event || remapped >= kEventCount || !REXCVAR_GET(pdz_fix_ai_speech_remap) ||
      !Readable(character + kCharacterVoice, 4))
  {
    return;
  }
  const uint32_t voice = Load32(base, character + kCharacterVoice);
  if (voice < kVoiceCount && !VoiceHasLine(ctx, base, voice, remapped))
  {
    ctx.r3.u64 = event;
  }
}
