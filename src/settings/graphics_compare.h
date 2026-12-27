#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>

struct ImFontAtlas;
namespace rex::ui { class ImGuiDrawer; class ImmediateDrawer; }
namespace pc_settings { class Session; }

namespace pc_settings::comparison
{
  // Before Init, while the overlay builds its fonts.
  void AddFonts(ImFontAtlas *atlas);
  void Init(rex::ui::ImGuiDrawer *drawer, rex::ui::ImmediateDrawer *immediate,
            std::function<bool()> other_overlay);
  void Shutdown();
  bool Active();
  void OnSwap();

  // Called by the guest XUI thread. Only Consume edits the settings draft.
  void Open(Session &session, uint32_t scene, std::optional<size_t> last_selection);
  void Consume(Session &session, uint32_t scene);
}
