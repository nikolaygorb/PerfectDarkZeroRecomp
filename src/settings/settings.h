#pragma once

#include <cstdint>

struct PPCContext;
namespace rex::ui { class Window; }

namespace pc_settings
{
  void Initialize(rex::ui::Window *window);
  void Shutdown();
  void OnRender(PPCContext &ctx, uint8_t *base, uint32_t object);
  bool OnSelectorPointer(PPCContext &ctx, uint8_t *base, uint32_t handle,
                         float x, float y, bool click);
}
