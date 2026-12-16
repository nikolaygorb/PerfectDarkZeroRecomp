#pragma once

#include <cstddef>
#include <optional>
#include "api.h"

namespace pc_settings::xui
{
  class Controller;
  struct View;
  struct SelectorRef { View &view; size_t slot; };

  std::optional<SelectorRef> FindSelector(Controller &controller, uint32_t handle);
  bool BuildSelector(Api &api, View &view, size_t slot);
  void SelectRowControl(Api &api, View &view, size_t slot, bool selector);
  bool StepSelector(Controller &controller, const SelectorRef &row, bool next);
  void SelectorKey(Api &api, uint32_t instance, uint16_t key);
}
