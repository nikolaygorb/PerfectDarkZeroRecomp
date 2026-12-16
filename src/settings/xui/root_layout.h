#pragma once

#include <cstddef>
#include <cstdint>

namespace pc_settings::xui
{
  class Api;
  struct View;
  void LayoutRootButton(Api &api, const View &view, uint32_t button, size_t slot);
  void LinkRootActions(Api &api, const View &view);
}
