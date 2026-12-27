// reflection_visibility.cpp - buildings missing from the water. From PerfectDarkZeroRestored (MIT)
// transparency_water.cpp.
//
// The reflection has its own camera but reuses the main one's visible rooms, so a tall building leaves the water when
// it leaves the screen.
#include <cstdint>
#include <cstring>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/system/kernel_state.h>

#include "../guest_memory.h"

REXCVAR_DEFINE_BOOL(pdz_fix_reflection_visibility, true, "Graphics",
                    "Water reflections keep the buildings that are off the screen. Not on Datacore and Trinity")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_82700F80); // world mesh drawer

namespace
{
  using namespace guest;

  constexpr uint32_t kInReflection = 0x82E3B945; // byte
  constexpr uint32_t kVisibleRooms = 0x82E216C8; // -> a bit per room
  constexpr uint32_t kRoomBytes = 8192;

  constexpr uint32_t kGame = kFrameClock;
  constexpr uint32_t kGameLevel = 0x19; // byte
  constexpr uint32_t kGameType = 0x28;
  constexpr uint32_t kMultiplayer = 2;

  // Datacore and both Trinity levels change the sky at the water line: every room would put the outdoor sky into
  // Datacore's underwater windows.
  bool HasWaterLine(const uint8_t *base)
  {
    const uint32_t game = Load32(base, kGame);
    if (!IsPointer(game) || Load32(base, game + kGameType) == kMultiplayer)
    {
      return false;
    }
    const uint8_t level = base[game + kGameLevel];
    return level == 0 || level == 7 || level == 8;
  }

  uint32_t AllRooms(uint8_t *base)
  {
    static const uint32_t rooms = [base]
    {
      const uint32_t address = REX_KERNEL_MEMORY()->SystemHeapAlloc(kRoomBytes);
      if (address)
      {
        std::memset(base + address, 0xFF, kRoomBytes);
      }
      return address;
    }();
    return rooms;
  }
} // namespace

REX_HOOK_RAW(sub_82700F80)
{
  const uint32_t rooms = base[kInReflection] && REXCVAR_GET(pdz_fix_reflection_visibility) && !HasWaterLine(base)
                             ? AllRooms(base)
                             : 0;
  if (!rooms)
  {
    __imp__sub_82700F80(ctx, base);
    return;
  }
  const uint32_t visible = Load32(base, kVisibleRooms);
  Store32(base, kVisibleRooms, rooms);
  __imp__sub_82700F80(ctx, base);
  Store32(base, kVisibleRooms, visible);
}
