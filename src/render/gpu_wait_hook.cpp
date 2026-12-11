// sub_826E3968 is the XDK poll behind the command-ring space wait: it returns nonzero to
// keep waiting for the GPU and zero once the wait is over. The original poll does no
// pausing, so the render thread spins flat out while the emulated GPU is behind. Only the
// pause between polls changes; the result is untouched.
#include <rex/system/gpu_ring_wait.h>

#include "../game_cvars.h"

// The SDK's hook (rex/system/gpu_ring_wait.h): the original poll, then the pause.
REX_GPU_RING_WAIT_HOOK(sub_826E3968, REXCVAR_GET(pdz_gpu_wait_mode))
