# Settings

Two hand-authored, checked-in config files that the `perfectdarkzerorecomp`
binary loads automatically at startup, a downloaded controller mapping
database, this README, and reference pages copied from the SDK's `docs/`.

| File | Covers |
|---|---|
| [`hardware.toml`](hardware.toml) | Renderer/backend, image quality, window, vsync, resolution, debug output, gameplay patches, language, local split-screen players |
| [`mapping.toml`](mapping.toml) | Input backend, keyboard and mouse, native mouse look, key bindings |
| [`button_icons.toml`](button_icons.toml) | Where the game's textures have button icons, for the `button_icons` setting. Not a settings file: nothing to change here |
| [`gamecontrollerdb.txt`](gamecontrollerdb.txt) | SDL gamepad mappings for controllers it doesn't already recognize - not hand-authored, see below |
| [`faq.md`](faq.md) | Every SDK graphics option (copy of the SDK's `graphics-options.md`) |
| [`split-screen.md`](split-screen.md) | Split-screen players and device assignment (copy of the SDK page) |
| [`texture-replacement.md`](texture-replacement.md) | HD texture packs, linked from `faq.md` (copy of the SDK page) |

Split in two on purpose: rendering/perf tweaks and input tweaks are separate
concerns you'll want to touch independently, and both stay tiny because
they only list the cvars this project actually cares about, not the full
~80-flag surface the SDK exposes.

**Format: flat `key = value` only, no `[Table]` headers.** Confirmed via
`rex::cvar::SerializeToTOML()`, which itself dumps a flat list - the loader
reads root-level keys, it does not recurse into nested tables. A key put
under a `[Section]` header is silently ignored (found the hard way: values
under `[Display]`/`[GPU]` headers never took effect until the headers were
removed).

## How the binary consumes them

**PC Settings** in the game's Options menu and pause menu edits a draft of these
files. Select a toggle or an enumerated option with A/Enter, then use left/right
to change its value in place; A/B finishes editing the row. The selected row's
arrows also accept mouse clicks. Numeric options use the game's audio-style
slider, and bindings use the key capture screen. Apply saves the draft and applies
live settings, bindings included; Discard cancels edits since Apply, and Reset
stages release defaults. Rows marked `[R]` take effect after restarting. The menu
requires Native rendering and valid `hardware.toml` and `mapping.toml` files.

PDZ's own post effects can be overridden in Launcher > Graphics or in
`hardware.toml`: `pdz_disable_motion_blur = true` disables motion blur and
`pdz_disable_depth_of_field = true` disables out-of-focus blur. Both default
to `false` (original behavior), work with either GPU plugin, and can be changed
live through the F4 settings overlay. Launcher edits apply at the next launch.
These switches do not remove bloom, screen transitions or temporal-upscaler
ghosting. They override the game's per-view post-effect submission and preserve
the underlying gameplay/cutscene settings when switched back off.

`ReXApp` (the SDK base class) already auto-loads a single `<exe_dir>/<name>.toml`
config file via `rex::cvar::LoadConfig()`. `PerfectdarkzerorecompApp::
OnConfigurePaths()` in [`src/perfectdarkzerorecomp_app.h`](../src/perfectdarkzerorecomp_app.h)
redirects that single slot to `settings/hardware.toml`, then loads both files
a **second time** in `OnPostSetup()`. Both paths are resolved by walking up
from the exe's folder until an `assets/` directory is found, so it works from
any build preset's output directory.

The second pass exists because not every cvar is registered when
`OnConfigurePaths` runs: window/fullscreen/resolution/monitor (`rex::ui`)
are available immediately, but GPU-backend cvars like `vsync`,
`resolution_scale`, `d3d12_debug` (`rex::graphics`) only register once the
runtime/GPU backend spins up, which happens later. `LoadConfig()` is a
one-shot read, not a live watch, so without the second pass those keys would
be silently dropped (confirmed via `rex::cvar::GetFlagSource()` returning
`kDefault` for them after the first pass, `kConfig` after the second).
Re-applying an already-set value on the second pass is a harmless no-op.

## Why `game_data_root` isn't a key in `hardware.toml`

Unlike every other cvar here, `game_data_root` is read by the SDK (`ReXApp::
SetupEnvironment()`) *before* any config file loads at all - so a
`game_data_root = "..."` line in `hardware.toml` would silently have no
effect, the same one-shot-too-early problem as the two-pass cvars above but
with no later pass to catch it. Instead, `OnConfigurePaths()` defaults
`paths.game_data_root` directly to `<repo_root>/assets` in code whenever
`--game_data_root`/`REX_GAME_DATA_ROOT` didn't already set it, so
`perfectdarkzerorecomp.exe` with no flags at all just works from this repo
layout. `--game_data_root <path>` still overrides it for a game dump kept
elsewhere.

Precedence (highest wins), same as any other cvar:

```
--flag=value (CLI)  >  REX_FLAG=value (env var)  >  settings/*.toml  >  compiled-in default
```

So a `--vsync=false` on the command line, or `REX_VSYNC=false` in the
environment, always overrides whatever is in `hardware.toml`.

## Caveat: the in-game Settings overlay writes to `hardware.toml`

The SDK's built-in Settings overlay's "Save to config" button writes *every*
modified cvar into the one path `OnConfigurePaths` redirected
(`hardware.toml`), including anything you changed at runtime through the
overlay. If you experiment there, expect `git diff` to show more than the
hand-picked keys below - `git checkout -- settings/hardware.toml` reverts it
to the committed defaults.

The launcher (`perfectdarkzerorecomp_launcher.exe`, page in
[`../launcher/launcher.toml`](../launcher/launcher.toml)) also writes both
files, but in place: only the lines of the settings changed there differ,
comments and order stay. A setting missing from the file is added only when
it's changed in the launcher.

## Caveat: engine hotkeys aren't in `mapping.toml`

`mapping.toml` only covers static-flag input cvars (table below). The
console/debug/achievements overlay toggle keys ("Keybinds" category) are
registered by the SDK *after* these files load (once the window and
overlays exist), so a key added to `mapping.toml` for one of those would
silently have no effect. Rebind those from the in-game Settings overlay
instead - that persists through the same save mechanism described above.

The project's own hotkeys are the exception: `bind_third_person` (V),
`bind_fov_settings` (F6) and `bind_local_profiles` (F9) are registered in
`OnCreateDialogs()`, before `OnPostSetup()` reloads the settings files, so
they can be rebound from `mapping.toml`.

## Keyboard, mouse, and gamepad all work at once

The SDK always merges every input device assigned to a guest player rather
than picking one active source (`rex::input::MergeInto` - buttons OR'd,
sticks/triggers take whichever device pushed further), and the keyboard as a
gamepad ("MnK") driver marks itself a synthetic device that's always folded
into player one alongside any physical pad, never competing with it for a
slot. So there's no "backend" to choose between keyboard and gamepad the way
`input_backend` chooses between `sdl`/`xinput` - it's `mnk_mode`/`mnk_mouse`
turning the keyboard/mouse side on or off, independent of whatever pad is
also plugged in.

Per-action keybinds (`keybind_a`, `keybind_lstick_up`, ...) are listed in
`mapping.toml` with their WASD-style defaults - edit any of them there to
rebind it. They are defined in the SDK's
`thirdparty/rexglue-sdk/src/input/mnk/mnk_input_driver.cpp`; the in-game
Settings overlay's control rebinding screen shows the current values too.

## `hardware.toml` reference

The "Default" column shows the value committed in `hardware.toml` (what the
build actually ships with), not the SDK's compiled-in default.

| Key | Type | Default | Effect |
|---|---|---|---|
| `gpu_plugin` | string | `"native"` | GPU plugin to load: `"native"` (the SDK's native renderer `rexgpu-native`, Vulkan only) or `"xenos"` (GPU emulation `rexgpu-xenos`, D3D12 / Vulkan / D3D11). Both are built and copied next to the exe (`GPU_PLUGINS xenos native` in `CMakeLists.txt`); `xenos` is the fallback if the native renderer draws something wrong. A `--gpu_plugin` flag would still override this file. |
| `graphics_backend` | string | `"vulkan"` | Graphics API backend: `"any"` (D3D12 first when both are compiled in), `"d3d12"`, `"vulkan"`, or `"d3d11"` (experimental, Windows, never picked by `"any"`; see [`faq.md`](faq.md#direct3d-11-experimental)). Applies to `xenos`; the native renderer is always Vulkan. Project-defined cvar (not from the SDK), wired up in [`src/render/graphics_backend.cpp`](../src/render/graphics_backend.cpp) (called from `OnPreSetup()`) - it loads the plugin itself with the requested backend before the SDK's own auto-load (which only ever requests `"any"`) runs. Falls back to automatic selection with a warning if the requested backend isn't compiled into the plugin. |
| `native_resolution_scale` | double | commented out (`2.25`) | Native renderer only: render scale instead of `resolution_scale`, `1` to `4` in steps of `0.25` (fractional scales are cheaper than the next whole one). Read at start. See [`faq.md`](faq.md). |
| `vsync` | bool | `true` | Vertical sync. |
| `depth_float24_convert_in_pixel_shader` | bool | not in the file: `false` | Exact 24-bit float depth in the pixel shader. Not needed on any backend: the volumetric light shafts under lamps that broke off on Vulkan were fixed in the SDK (its SPIR-V translator didn't scale depth written by the game's shaders). It costs the early depth test, so leave it off. |
| `resolution_scale` | int | `2` | Internal render-target supersampling, independent of window/guest resolution. |
| `async_shader_compilation` | bool | `true` | Compile shaders on a background thread instead of blocking the render thread - reduces hitches when new shaders are first seen. |
| `native_2x_msaa` | bool | `true` | Native 2x MSAA on the emulated render targets. |
| `anisotropic_override` | int | `5` | Forces anisotropic texture filtering, `-1` to `5`; `5` = 16x (SDK default `3` = 4x). |
| `present_effect` | string | `"fsr"` | How the image is scaled to the window: `bilinear`, `cas`, `fsr`, `nis`. `present_fsr_sharpness_reduction` (`0.2`) sets FSR sharpening, `present_fsr_max_upsampling_passes` (`1`) limits FSR to one 2x pass, `present_cas_additional_sharpness` (`0.2`) is extra CAS sharpness, `present_fsr_quality_mode` (`"auto"`) is only used by the optional FSR 2 / 3 builds. |
| `stacked_texture_layer_wrap` | int | `8` | Water ripples and caustics loop smoothly instead of stopping and jumping back at the end of each loop. Vulkan (`xenos` and `native`) only. See [`faq.md`](faq.md). |
| `present_dither` | bool | `true` | Dithers the final image against banding. |
| `swap_post_effect` | string | `"smaa"` | Anti-aliasing on the final image: `none`, `fxaa`, `fxaa_extreme`, `smaa`. |
| `window_width` / `window_height` | int | `1920` / `1080` | Host window size. |
| `fullscreen` | bool | `true` | Host window fullscreen. |
| `monitor` | int | `0` | Host monitor index for fullscreen. |
| `resolution` | string | `"1920x1080"` | Guest ("TV") video mode reported to the game - affects the game's own UI scale/aspect logic, separate from the host window size above. |
| `present_letterbox` | bool | `true` | Letterbox instead of stretch when window and guest aspect ratios differ. |
| `display_aspect` | string | `"auto"` | Camera aspect ratio (SDK setting, launcher and **PC Settings > Display**): `auto` follows the window's or display's shape, so an ultrawide screen shows more at the sides; `original` keeps 16:9; or a ratio such as `21:9`, `43:18`, `32:9`. Limited to 16:9-32:9. Replaces `pdz_aspect_ratio_16_9`. HUD and menus stay 16:9 in the centre. Restart after changing it. |
| `d3d12_debug` | bool | `false` | D3D12 debug layer. Leave off - noticeably slower. |
| `pdz_target_fps` | int | `60` | Gameplay frame-rate cap. Launcher and **PC Settings > Game** offer 30, 60, 100, 120, 144 and 240 FPS. Changes apply live in game. Menus, cutscenes and scripted cameras cap at 60 FPS or the selected rate, whichever is lower. The game sets `guest_vblank_rate` from this option. With no `pdz_target_fps` in an older config, `pdz_fps60_unlock = false` starts the game at 30 FPS. |
| `pdz_skip_intro` | bool | `true` | Skips the startup intro movies and the title screen's attract demo. Hooks in [`src/patches/skip_intro.cpp`](../src/patches/skip_intro.cpp), ported from Perfect-Dark-Zero-Reinstated. |
| `pdz_fov` | double | `58.0` | Vertical field of view before zoom, range `40`-`120`. Changed in game with `bind_fov_settings` (F6). |
| `user_language` | int | `1` | Game language: `1` English, `3` German, `4` French. SDK cvar, applied by a hook in [`src/patches/language.cpp`](../src/patches/language.cpp) because the SDK's `XGetLanguage` ignores it. Languages missing from `loc/` fall back to English. Restart after changing it. |
| `pdz_gpu_wait_mode` | int | `1` | How the game's GPU wait loop idles: `0` busy spin (original), `1` yield the core, `2` sleep 200 µs, `3` 64 CPU pauses (stays on the core, sees the free space soonest). Hook in `src/render/`. |
| `pdz_tp_enable` | bool | `false` | Start in third person; toggled in game with `bind_third_person` (V). Offset keys `pdz_tp_offset_x` / `_y` / `_z` (`-80.0` / `10.0` / `-320.0`) are described in [`src/mod/README.md`](../src/mod/README.md). |
| `max_local_users` | int | `4` | Local split-screen players that can be signed in, 1 to 4. The shipped value is `4`; the SDK default is `1` (single player). SDK cvar, see [Split-screen](#split-screen). |
| `keyboard_own_player` | bool | `false` (commented out) | Keyboard and mouse are player 1 on their own and gamepads start at player 2. Shipped commented out in `hardware.toml`; uncomment to use. See [Split-screen](#split-screen). |

The rest of `hardware.toml` (`readback_*`, `render_target_path_*`,
`shared_memory_skip_unchanged_uploads`, `d3d12_*`, `vulkan_*`, `d3d11_*`,
`log_level`, `trace_gpu_prefix`, ...) are SDK GPU and debug settings, all
described in [`faq.md`](faq.md). `dev_debug_runtime` is described in the root
README's development notes. `unregistered_function_log` (SDK) appends every
guest address called without a recompiled function to that file, as a
`[functions]` entry ready for the manifest.

`native_memory` (bool, default `true`, not listed in `hardware.toml`) runs the
game's `memcpy`, `memset` and `memmove` as host code. It is defined by
`REX_NATIVE_MEMORY_HOOKS` in
[`src/render/native_memory_hook.cpp`](../src/render/native_memory_hook.cpp);
set it to `false` to rule it out when chasing a bug.

The source Xenia patch file also contains a "Bottomless Clip" patch. It is
not ported yet, so there is no corresponding cvar in this project.

## Far lighting

In `hardware.toml` and **PC Settings > Graphics**; can be changed while the game
runs. `auto` asks the graphics card in use, not the ones installed: on, but off
on integrated graphics. [`src/render/far_lighting.cpp`](../src/render/far_lighting.cpp),
ported from PerfectDarkZeroRestored.

| Key | Default | Effect |
|---|---|---|
| `pdz_far_lighting` | `"auto"` | `"on"`: every light in view is drawn (the game stops at the nearest 200) with the full light shader (the game: the first 25). `"off"`: the original lighting. |
| `pdz_far_lighting_beams` | `true`, not in the file | With far lighting: lamps with a beam are drawn even when the game hides the room they are in. |
| `pdz_light_draw_distance` | `"auto"` | How far lights are drawn, times the original distance (the camera's far plane, the fog end where there is fog): `"1"`, `"1.5"`, `"2"`, `"4"`. `auto` is 2, or 1 on integrated graphics. Scenery past that plane isn't drawn, so the difference can be small. |
| `pdz_far_lighting_log` | `false`, not in the file | Logs the first view's light counts every 5 s. |

## Fixes

Project cvars, not listed in `hardware.toml`: `true` by default unless noted, add
a line to change one. All can be changed while the game runs. Ported from
[PerfectDarkZeroRestored](https://github.com/EddieVanHelgen/PerfectDarkZeroRestored)
(MIT), its Title Update 3 addresses mapped to the launch executable; the
mid-function hooks are in [`../patches.toml`](../patches.toml).

| Key | Effect |
|---|---|
| `pdz_fix_door_motion` | Doors and other animated props open fully above 30 FPS. [`src/timing/rate_fixes.cpp`](../src/timing/rate_fixes.cpp), as the four below. |
| `pdz_fix_turret_rate` | Bridge's ship turret aims at Rare's 30 FPS speed. |
| `pdz_fix_idle_fidget_rate` | Gun idle fidgets come at Rare's 30 FPS rate. |
| `pdz_fix_screen_flicker_rate` | Framebuffer-effect screen flicker starts at Rare's 30 FPS rate. |
| `pdz_fix_blink_rate` | Characters blink at Rare's 30 FPS rate. |
| `pdz_fix_camera_motor_rate` | Security camera and sentry motor sounds use the original turning threshold above 30 FPS. Movement, volume, range and stop/start rules stay original. [`src/timing/rate_fixes.cpp`](../src/timing/rate_fixes.cpp). |
| `pdz_fix_near_effects` | Particle buffers near any active listener move every frame, including just outside the view, instead of catching up in 0.5 s steps. `pdz_near_effects_distance` (`12.0`, `1`-`100`) is the distance in metres. [`src/timing/near_effects.cpp`](../src/timing/near_effects.cpp). |
| `pdz_fix_scripted_visuals` | Above 30 FPS, interpolate local players' poses during scripted moves (such as mounting a turret) and the animated camera. Uses the game's linear sampling; root motion, collision, animation clocks and events keep their original behavior. [`src/timing/scripted_visuals.cpp`](../src/timing/scripted_visuals.cpp). |
| `pdz_fix_ramp_step` | Above 30 FPS the player's wall check sees Rare's 30 FPS move at low edges (Subway's end-train ramp); walls are unchanged. `pdz_fix_ramp_step_edge` (`0.2`, `0`-`1`) is the share of the push that counts as a low edge. [`src/timing/ramp_step.cpp`](../src/timing/ramp_step.cpp). |
| `pdz_fix_move_stop` | Joanna stops when the stick is let go; above 30 FPS she kept creeping about 1 cm/s. [`src/timing/move_stop.cpp`](../src/timing/move_stop.cpp). |
| `pdz_fix_ai_semiauto_rhythm` | Enemies with semi-automatic guns fire at Rare's 30 FPS rhythm (they fired up to 2x / 4x faster at 60 / 120 FPS). [`src/fixes/ai_rate_fixes.cpp`](../src/fixes/ai_rate_fixes.cpp), as the one below. |
| `pdz_fix_ai_taunt_rate` | Subway's pre-fight taunts start at Rare's 30 FPS rate. |
| `pdz_fix_distant_lights` | Off by default. Distant lights no longer switch on and off as the camera turns: kept by distance from the camera, not depth along the view. It only drops lights (those past the range that showed at the edge of the view); to draw further, use `pdz_light_draw_distance`. `pdz_distant_lights_reach` (`1.0`, `0.05`-`4`) multiplies the distance: above 1 lights go out nearer. [`src/fixes/distant_lights.cpp`](../src/fixes/distant_lights.cpp). |
| `pdz_fix_water_glows` | Rare's bug: water no longer covers the lamp glows in front of it (Nightclub's harbour). [`src/fixes/water_glows.cpp`](../src/fixes/water_glows.cpp). |
| `pdz_fix_tu_datacore_null`, `pdz_fix_tu_bot_task_null`, `pdz_fix_tu_base_slot_null` | Title Update 3 null checks: the Datacore script's tracked character, bot tasks without their mode object, empty slots of the multiplayer base table. [`src/fixes/tu_fixes.cpp`](../src/fixes/tu_fixes.cpp), as the rows below. |
| `pdz_fix_tu_lv10_health` | Title Update 3: the Jungle script gives list entry 14 the 15000 health entry 13 gets. |
| `pdz_fix_tu_flag_drop` | Title Update 3: a destroyed flag weapon drops the flag only when its holder is the carrier. |
| `pdz_fix_tu_teleport` | Title Update 3: teleported characters are re-inserted in the world lists, attached objects follow. |
| `pdz_fix_tu_cover_cooldown` | Title Update 3: no cover scan for 1 s after leaving cover (the Cover Move exploit). |
| `pdz_fix_ai_cover_min_distance` | Rare's bug: enemies picked cover closer than the 10 m their re-check requires, dropped it the next frame and turned back. [`src/fixes/ai_fixes.cpp`](../src/fixes/ai_fixes.cpp), as the rows below. |
| `pdz_fix_ai_cover_grace`, `pdz_fix_ai_cover_peek_roll` | Rare's bugs in the enemy cover task: the 5 s / 6 s cover test grace started before the walk to cover, and the 1-in-3 alternate peek roll never passed. |
| `pdz_fix_ai_grenade_height` | Rare's bug: the 1.3 grenade scale for targets more than 3 m above or below was unreachable. |
| `pdz_fix_ai_dodge_facing`, `pdz_fix_ai_dodge_clearance` | Rare's bugs: the FacingRight dodge never played, and backwards dodges checked for room in front. |
| `pdz_fix_ai_corner_speed` | Rare's bug: an off-by-one made enemies stop at 85-90 degree path corners instead of slowing down. |
| `pdz_fix_ai_speech_remap` | Rare's bug: Nightclub's guards asked for a Mansion line their voices don't have and stayed silent; they say their own line. |
| `pdz_fix_autoaim_zoom_bend` | Rare's bug: zoomed shots bent by auto-aim overshot the target by 1 / (1 - zoom). [`src/fixes/aim_fixes.cpp`](../src/fixes/aim_fixes.cpp), as the next one. |
| `pdz_fix_spread_cap_order` | Rare's bug: the first shot after standing up or leaving the zoom could spread wider than that stance allows. |
| `pdz_fix_ai_look_hold` | Guards who lose sight of their target for a moment keep looking at it for 0.25 s instead of twitching, more often at high frame rates. [`src/fixes/look_hold.cpp`](../src/fixes/look_hold.cpp). |
| `pdz_fix_reflection_visibility` | Rare's bug: tall buildings left the water's reflection when they left the screen. Draws the whole level in the reflection, which costs some GPU time near water. Datacore and Trinity keep the original. [`src/fixes/reflection_visibility.cpp`](../src/fixes/reflection_visibility.cpp). |
| `pdz_fix_cue_names` | Rare's bug: lines and sounds that never played because the game asks for a wrong name (Joanna at the Mansion door, bullets hitting wood, enemies' fight lines). [`src/fixes/cue_names.cpp`](../src/fixes/cue_names.cpp). |
| `pdz_fix_lab_tannoy_repeat` | Laboratory's power cut apology plays three times per power cut, not until the mission ends. [`src/fixes/lab_tannoy.cpp`](../src/fixes/lab_tannoy.cpp). |
| `pdz_subtitles` | Subtitles for speech, in missions and in cutscenes. Rare left the texts and the options on the disc but turned both off; this brings them back. Turn them on in the game: Options > Game Setup > Ingame Subtitles / Cutscene Subtitles. Off: the options are greyed out, as in the original. [`src/fixes/subtitles.cpp`](../src/fixes/subtitles.cpp). |
| `pdz_bots_31` | Offline multiplayer: up to 31 bots (32 players) instead of 15. Applies when the match setup opens. [`src/mod/bot_limit.cpp`](../src/mod/bot_limit.cpp). |

## Split-screen

Perfect Dark Zero has local split-screen, and the runtime can sign in several
local players the way a console does when another person picks up a
controller. `hardware.toml` ships with `max_local_users = 4`, so up to four
players work out of the box:

- Player 1: keyboard and mouse plus gamepad 1.
- Players 2 to 4: gamepads 2 to 4, each signed in when that gamepad is
  connected (and signed out when it is removed). The game sees the usual
  sign-in change notification.
- Each player keeps their own in-game options (look inversion, sensitivity,
  button layout) in a per-player profile folder; save games are shared and kept
  under player 1.

Common setups, all in `hardware.toml`:

```toml
# Up to four players, one gamepad each (default as shipped)
max_local_users = 4

# Two gamepads
max_local_users = 2

# One gamepad: keyboard and mouse against the pad
max_local_users = 2
keyboard_own_player = true
```

Beyond this, `input_player1` / `input_player2` pick devices explicitly and
`user_gamertag_2` names the second player. These are SDK cvars; they are not
listed in `hardware.toml` but can be added like any other key. The full
description, examples and troubleshooting are in
[`split-screen.md`](split-screen.md). Limits: at most four players, chosen
devices cover players 1 and 2 only, no per-player gamepad remapping, and the
game itself decides how split-screen looks and when it accepts new players.

## `mapping.toml` reference

| Key | Type | Default | Effect |
|---|---|---|---|
| `input_backend` | string | `"sdl"` | `""` is rejected by validation (logs a warning, falls back to default) - must be an explicit `"sdl"`, `"xinput"`, or `"nop"` (input disabled). |
| `hid_mappings_file` | string | `"gamecontrollerdb.txt"` | Extra SDL gamepad mappings loaded for controllers SDL doesn't already recognize, or `""` to skip. `gamecontrollerdb.txt` next to the exe is staged by `CMakeLists.txt` from [`gamecontrollerdb.txt`](gamecontrollerdb.txt) in this folder, sourced from [mdqinc/SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB) - re-copy that file from upstream any time to refresh it. |
| `button_icons` | string | `"auto"` | Button icons in the game's prompts: `original` (Xbox), `playstation`, `keyboard` (your key bindings; of several keys the first in the list) or `auto` (the device used last). Changes while the game runs. The textures they are in are listed in [`button_icons.toml`](button_icons.toml). |
| `guide_button` | bool | `true` | Whether the controller Guide/PS button is routed to the guest. |
| `mnk_mode` | bool | `true` | Enables keyboard-as-controller input, merged in alongside any physical gamepad (see below). |
| `mnk_mouse` | bool | `true` | Routes mouse movement to the right stick when `mnk_mode` is on. Off means the right stick only comes from the `keybind_rstick_*` keys. |
| `mnk_sensitivity` | double | `5.0` | Mouse sensitivity for the right stick, range `0.01`-`10.0` (SDK default `1.0`). With `pdz_mouse_look` on it only applies where native mouse look doesn't run (menus, cutscenes, vehicles). |
| `right_stick_deadzone_percentage` | double | `0.2` | Dead zone on the right stick, as a fraction of its range (SDK default `0.0`). |
| `pdz_mouse_look` | bool | `true` | Native mouse look: on foot the mouse turns the camera directly, skipping the game's stick dead zone, response curve and acceleration. Hook in [`src/mouse/mouse_look_hook.cpp`](../src/mouse/mouse_look_hook.cpp). Needs `mnk_mode` and `mnk_mouse`. |
| `pdz_mouse_sensitivity` | double | `2.0` | Native mouse look: camera turn per mouse count = 0.022 deg x this. Range `0.01`-`100.0`. Independent of the in-game sensitivity option. |
| `pdz_mouse_invert_x` / `pdz_mouse_invert_y` | bool | `false` | Invert native mouse look axes. The in-game Invert option doesn't apply to it. |
| `pdz_mouse_zoom_scaling` | bool | `true` | Scale native mouse look by `tan(fov/2) / tan(pdz_fov/2)` while zoomed, so the picture moves under the mouse at the same rate. |
| `pdz_mouse_zoom_sensitivity` | double | `1.0` | Extra factor on native mouse look while zoomed in. |
| `pdz_mouse_auto_aim_off` | bool | not in the file: `true` | No auto-aim (neither turning the view nor bending shots) while native mouse look aims. Moving a controller's right stick brings it back. |
| `pdz_mouse_menu_pointer` | bool | not in the file: `true` | The mouse in menus: point and left-click selects, right-click goes back, middle-click is Start, side buttons are LB / RB, the wheel moves up / down (Shift: left / right, Ctrl: LB / RB). [`src/mouse/menu_pointer.cpp`](../src/mouse/menu_pointer.cpp), ported from Perfect-Dark-Zero-Reinstated. |
| `pdz_mouse_steer` | bool | not in the file: `true` | The mouse steers the CamSpy, the guided rocket, the hovercraft and the jetpack (as the right stick) and aims mounted turrets directly. [`src/mouse/steer_look.cpp`](../src/mouse/steer_look.cpp), ported from PerfectDarkZeroRestored. |
| `pdz_fix_rocket_control_back` | bool | not in the file: `true` | Return the mouse to the player as soon as a guided rocket explodes. The rocket's remaining controller updates no longer claim it. [`src/mouse/steer_look.cpp`](../src/mouse/steer_look.cpp). |
| `pdz_locktopus_mnk` | bool | not in the file: `true` | The Locktopus on keyboard and mouse: the left stick keys turn the pick round the circle (left / right) and push it out / in (up / down), Shift slows it, the mouse moves it. A controller is unchanged. `pdz_locktopus_key_turn_s` (`2.5`) is the seconds for a full circle, `pdz_locktopus_key_slow` (`0.4`) the speed with Shift, `pdz_locktopus_mouse_counts` (`400`) the mouse counts to full deflection. [`src/mouse/locktopus_input.cpp`](../src/mouse/locktopus_input.cpp), ported from PerfectDarkZeroRestored. |
| `keybind_*` | string | WASD layout | Keyboard and mouse keys for each controller button and stick direction, see above. Mouse buttons `LMB`, `RMB`, `MMB`, `MB4`, `MB5` (side buttons) and the wheel (`WheelUp`, `WheelDown`) can be bound too. The launcher's Controls > Edit bindings edits them on a picture of the pad. |
| `bind_third_person` | string | `"V"` | Toggle the third-person camera (`pdz_tp_*`). |
| `bind_fov_settings` | string | `"F6"` | Toggle the field of view slider (`pdz_fov`). |
| `bind_local_profiles` | string | `"F9"` | Toggle the local profile list. Not listed in `mapping.toml`; add it to rebind. |

Gamepad button layout itself (DualShock 4, DualSense, Xbox, Switch Pro, ...)
isn't a setting here - SDL auto-detects the controller and maps it to the
Xbox 360 layout the game expects.

## Adding more cvars

Any SDK cvar (`REXCVAR_DEFINE_*` under `thirdparty/rexglue-sdk/src/`, most
GPU ones listed in [`faq.md`](faq.md)) can be added the same way: pick
the file matching its concern (hardware vs. input), add `key = value`. If it
needs to apply before the window/overlays exist (true for everything
currently listed), it belongs in one of these two files loaded from
`OnConfigurePaths`; if it's a Keybinds-category hotkey, see the caveat above
instead.

`graphics_backend` isn't an SDK cvar - it's defined with
`REXCVAR_DEFINE_STRING` in [`src/game_cvars.cpp`](../src/game_cvars.cpp),
with its declaration in [`src/game_cvars.h`](../src/game_cvars.h). Project
cvars register at static-init time, so they load with the first config pass.
Define future project-specific toggles there, read them with
`REXCVAR_GET(name)`, and document them in this table. Cvars used by one
module only (the `pdz_fix_*`, `pdz_bots_31`, `pdz_mouse_menu_pointer`,
`pdz_mouse_steer`, `pdz_locktopus_*`) are defined at the top of that module's
`.cpp` instead.
