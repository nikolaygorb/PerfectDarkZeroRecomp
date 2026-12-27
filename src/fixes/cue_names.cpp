#include <atomic>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/ppc/stack.h>

#include "../guest_memory.h"

REXCVAR_DEFINE_BOOL(pdz_fix_cue_names, true, "Audio",
                    "Lines and sounds that never played because the game asks for a wrong name")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_821FAC08); // cue reference from a name (reference, name)

namespace
{
  using namespace guest;

  constexpr uint32_t kReferenceCue = 256; // -1 = no such cue
  constexpr size_t kNameMax = 255;
  constexpr std::string_view kPrefix = "XACT_SOUNDBANK_";

  constexpr std::string_view kNoVoice[] = {""};
  constexpr std::string_view kScientists[] = {"SCI1_", "SCI2_"};
  constexpr std::string_view kTroopers[] = {"TROOPER1_", "TROOPER2_", "TROOPER3_"};
  constexpr std::string_view kGangsters[] = {"GANGSTA1_", "GANGSTA2_", "GANGSTA3_"};

  struct Cue
  {
    std::string_view asked;
    std::span<const std::string_view> voices; // any of them
    std::string_view recorded;
  };
  constexpr Cue kCues[] = {
      {"BULLETHIT_WOOD", kNoVoice, "GUNS_BULLETHIT_WOOD"},
      {"GUNS_HITFLESH", kNoVoice, "GUNS_HIT_FLESH"},
      {"XACT_SOXACT_SOUNDBANK_GUNS_BULLETHIT_METAL", kNoVoice, "GUNS_BULLETHIT_METAL"},
      {"STOCK_FLARE_BURNING_LP", kNoVoice, "STOCK_FLARE_BURNING"},
      {"MUSIC_CHN_CHINA_AMBI_SPAWN", kNoVoice, "MUSIC_MLT_CHN_CHINA_AMBI_SPAWN"},
      {"LV00_SPEECH_SCIENTIST_SHOOT_SPDRBOT_SOLO", kScientists, "LVL0_SHOOTING_SPIDERBOTS_SOLO"},
      {"LV00_SPEECH_SCIENTIST_SHOOT_SPDRBOT_TEAM", kScientists, "LVL0_SHOOTING_SPIDERBOTS_TEAM"},
      {"LV00_SPEECH_TROOPER_SHOOT_SPDRBOT_SOLO", kTroopers, "LVL0_SHOOTING_SPIDERBOTS_SOLO"},
      {"LV00_SPEECH_TROOPER_SHOOT_SPDRBOT_TEAM", kTroopers, "LVL0_SHOOTING_SPIDERBOTS_TEAM"},
      {"GANGSTA1_FIRE_ALARMED_TRIGGERED", kGangsters, "FIRE_ALARM_TRIGGERED"},
      {"TROOPERX_SEE_ENEMY_SQUAD_TEAM", kTroopers, "SEE_ENEMY_SQUAD_TEAM"},
      {"LV13_SPEECH_INS_TROOPER_02", kNoVoice, "LV13_SPEECH_INS_TROOPER_04"},
      {"LV13_SPEECH_INS_TROOPER_03", kNoVoice, "LV13_SPEECH_INS_TROOPER_04"},
      {"ELITE1_PLAYER_RETREATS_TEAM", kNoVoice, "ELITE1_PLAYER_RETREATS\x7fTEAM"}, // the bank's own typo
      {"LV04_SPEECH_JO_J", kNoVoice, "LV04_SPEECH_GUARD_S"},
      {"LV04_SPEECH_JO_I", kNoVoice, "LV04_SPEECH_GUARD_S"},
      {"LV04_SPEECH_JO_H", kNoVoice, "LV04_SPEECH_GUARD_S"},
  };

  // Recorded for the Mai Hem fight, but Mansion's door conversation picks it too.
  constexpr std::string_view kMaiHemAnswer = "LV04_SPEECH_JO_H";
  constexpr uint32_t kConversationReturn = 0x8261CD48;

  // <voice>_BEEN_SHOT_MISS_AWARE_TEAM_MALE was recorded without the "TEAM".
  constexpr std::string_view kMissedMeAsked = "_BEEN_SHOT_MISS_AWARE_TEAM_MALE";
  constexpr std::string_view kMissedMeRecorded = "_BEEN_SHOT_MISS_AWARE_MALE";

  std::atomic<uint32_t> g_next_voice{0};

  bool Refer(PPCContext &ctx, uint8_t *base, uint32_t reference, const std::string &name)
  {
    rex::CallFrame frame(ctx);
    rex::ppc::stack_guard guard(frame.ctx);
    frame.ctx.r3.u64 = reference;
    frame.ctx.r4.u64 = rex::ppc::stack_push_string(frame.ctx, base, name.c_str());
    __imp__sub_821FAC08(frame.ctx, base);
    return Load32(base, reference + kReferenceCue) != ~0u;
  }

  bool ReferRecorded(PPCContext &ctx, uint8_t *base, uint32_t reference, std::string_view asked)
  {
    const std::string prefix(kPrefix);
    if (asked.ends_with(kMissedMeAsked))
    {
      const auto voice = asked.substr(0, asked.size() - kMissedMeAsked.size());
      return Refer(ctx, base, reference, prefix + std::string(voice) + std::string(kMissedMeRecorded));
    }
    for (const Cue &cue : kCues)
    {
      if (cue.asked != asked)
      {
        continue;
      }
      const size_t count = cue.voices.size();
      const size_t first = count > 1 ? g_next_voice.fetch_add(1, std::memory_order_relaxed) : 0;
      for (size_t i = 0; i < count; ++i)
      {
        const auto voice = cue.voices[(first + i) % count];
        if (Refer(ctx, base, reference, prefix + std::string(voice) + std::string(cue.recorded)))
        {
          return true;
        }
      }
      return false;
    }
    return false;
  }
} // namespace

REX_HOOK_RAW(sub_821FAC08)
{
  const uint32_t reference = ctx.r3.u32;
  const bool conversation = uint32_t(ctx.lr) == kConversationReturn;
  __imp__sub_821FAC08(ctx, base);
  const bool missing = Load32(base, reference + kReferenceCue) == ~0u;
  if (!(missing || conversation) || !REXCVAR_GET(pdz_fix_cue_names))
  {
    return;
  }
  const char *copied = reinterpret_cast<const char *>(base + reference);
  const std::string name(copied, strnlen(copied, kNameMax));
  std::string_view asked = name;
  if (asked.starts_with(kPrefix))
  {
    asked.remove_prefix(kPrefix.size());
  }
  if ((missing || asked == kMaiHemAnswer) && !name.empty() && !ReferRecorded(ctx, base, reference, asked))
  {
    Refer(ctx, base, reference, name);
  }
}
