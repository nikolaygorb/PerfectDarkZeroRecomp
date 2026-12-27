#include <algorithm>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/ppc/stack.h>

#include "../guest_memory.h"

REXCVAR_DEFINE_BOOL(pdz_subtitles, true, "Gameplay",
                    "Speech subtitles: makes the game's own subtitle options in Options > Game Setup work")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_823B16A0); // is a setup option available (id)
REX_EXTERN(__imp__sub_82261CF0); // a spoken line's subtitle (string id)
REX_EXTERN(sub_823AFC00);        // setup option getter (id)
REX_EXTERN(sub_8261ED60);        // string: construct
REX_EXTERN(sub_826400B8);        // string: load (string id, string)
REX_EXTERN(sub_8261F460);        // string: assign (string, from)
REX_EXTERN(sub_8261F338);        // string: free its text (text)
REX_EXTERN(sub_823A8E20);        // HUD message for every local player (channel, string, seconds)

namespace
{
  using namespace guest;

  constexpr uint32_t kOptionIngame = 50;
  constexpr uint32_t kOptionCutscene = 51;
  constexpr uint32_t kDebugIds = 0x70000; // from here on: numbers for the developers, not texts
  constexpr uint32_t kSubtitleChannel = 18;

  // The game's string: text, length, storage (-1 = not owned).
  constexpr uint32_t kText = 0;
  constexpr uint32_t kLength = 4;
  constexpr uint32_t kStorage = 8;
  constexpr uint32_t kMissingText = 0x82FD62A8; // "__no string!__"

  constexpr uint32_t kCutscenePlayer = kFrameClock + 68;
  constexpr uint32_t kTime = kFrameClock + 108;
  constexpr uint32_t kPlayerState = 12; // 0 and 4 = no cutscene

  // The cutscene screen's line, drawn by sub_823A8C40.
  constexpr uint32_t kLine = 0x82E72750;
  constexpr uint32_t kLineDrawn = kLine + 12;
  constexpr uint32_t kLineStart = kLine + 20;
  constexpr uint32_t kLineEnd = kLine + 24;
  constexpr uint32_t kLineVisible = 0x82D6B58E;

  constexpr float kSecondsPerCharacter = 0.07f;
  constexpr float kSecondsExtra = 1.2f;
  constexpr float kSecondsMin = 2.5f;
  constexpr float kSecondsMax = 8.0f;

  uint32_t Call(PPCContext &ctx, uint8_t *base, PPCFunc *function, uint32_t r3, uint32_t r4 = 0, float f1 = 0.0f)
  {
    rex::CallFrame frame(ctx);
    frame.ctx.r3.u64 = r3;
    frame.ctx.r4.u64 = r4;
    frame.ctx.f1.f64 = f1;
    function(frame.ctx, base);
    return frame.ctx.r3.u32;
  }

  bool InCutscene(const uint8_t *base)
  {
    const uint32_t player = Load32(base, kCutscenePlayer);
    const uint32_t state = player ? Load32(base, player + kPlayerState) : 0;
    return state != 0 && state != 4;
  }

  void Show(PPCContext &ctx, uint8_t *base, uint32_t line, float seconds)
  {
    if (!InCutscene(base))
    {
      if (Call(ctx, base, sub_823AFC00, kOptionIngame))
      {
        Call(ctx, base, sub_823A8E20, kSubtitleChannel, line, seconds);
      }
      return;
    }
    if (Call(ctx, base, sub_823AFC00, kOptionCutscene))
    {
      const float now = LoadF(base, kTime);
      Call(ctx, base, sub_8261F460, kLine, line);
      base[kLineDrawn] = 0;
      StoreF(base, kLineStart, now);
      StoreF(base, kLineEnd, now + seconds);
      base[kLineVisible] = 1;
    }
  }
} // namespace

REX_HOOK_RAW(sub_823B16A0)
{
  const uint32_t option = ctx.r3.u32;
  if ((option == kOptionIngame || option == kOptionCutscene) && REXCVAR_GET(pdz_subtitles))
  {
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_823B16A0(ctx, base);
}

REX_HOOK_RAW(sub_82261CF0)
{
  const uint32_t id = ctx.r3.u32;
  if (!REXCVAR_GET(pdz_subtitles))
  {
    __imp__sub_82261CF0(ctx, base);
    return;
  }
  if (id == 0 || id >= kDebugIds)
  {
    return;
  }
  rex::ppc::stack_guard guard(ctx);
  // The string sits above the area the called functions may use in their caller's frame.
  constexpr uint32_t kCallerArea = 96;
  const uint8_t zeros[kCallerArea + 16] = {};
  const uint32_t line = rex::ppc::stack_push(ctx, base, zeros, sizeof(zeros)) + kCallerArea;
  Call(ctx, base, sub_8261ED60, line);
  Call(ctx, base, sub_826400B8, id, line);
  const uint32_t text = Load32(base, line + kText);
  const uint32_t length = Load32(base, line + kLength);
  if (text && length && text != Load32(base, kMissingText))
  {
    Show(ctx, base, line, std::clamp(float(length) * kSecondsPerCharacter + kSecondsExtra, kSecondsMin, kSecondsMax));
  }
  if (text && Load32(base, line + kStorage) != ~0u)
  {
    Call(ctx, base, sub_8261F338, text);
  }
}
