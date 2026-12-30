// The loading screen stays until the shaders of the level are compiled.

#include <rex/graphics/title_shader.h>

REX_EXTERN(__imp__sub_822711A0);

// Loads a level, on the worker thread whose end the main thread waits for behind the loading
// screen.
REX_HOOK_RAW(sub_822711A0) {
  __imp__sub_822711A0(ctx, base);
  rex::graphics::title::AwaitShadersOfLoading();
}
