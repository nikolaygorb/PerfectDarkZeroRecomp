#pragma once

#include <string_view>

namespace far_lighting
{
  struct State
  {
    bool on;
    float distance; // times Rare's
  };

  // What the values of pdz_far_lighting and pdz_light_draw_distance mean on the card in use.
  State Resolve(std::string_view lighting, std::string_view distance);
} // namespace far_lighting
