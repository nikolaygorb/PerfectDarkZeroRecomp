#pragma once

namespace gpu_kind
{
  enum class Kind
  {
    kUnknown, // no graphics yet, or a backend that can't tell
    kIntegrated,
    kDiscrete,
  };

  // The card in use (not the cards installed), asked of the graphics API once and remembered.
  Kind Current();
} // namespace gpu_kind
