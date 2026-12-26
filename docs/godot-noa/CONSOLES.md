# Preparing the engine for consoles

Godot-Noa contains **no console SDK, no console header, no console documentation and no code derived from them**, and it will not. Everything described here is a neutral layer that works on a PC and that a developer who holds a console manufacturer's licence can connect to their own port. Everything is optional: a game that does not use it exports without any of it.

## What is public (state of 2026-12-26)

- The Godot manual says that developing for a console needs the console SDK and export templates for it, and that these are not part of the open source engine: <https://docs.godotengine.org/en/4.5/tutorials/platform/consoles.html>.
- <https://godotengine.org/consoles/index.html> lists third-party providers of console ports (among them W4 Games, RAWRLAB Games, Lone Wolf Technology, Pineapple Works). The page says the list is not complete and not a quality guarantee.
- The Godot Foundation announced that W4 Games donated its console porting technology (source code, tooling, infrastructure). According to the announcement, the Foundation will provide the export templates' source code free of charge under the MIT license (except for parts under other licenses); access to the porting middleware is restricted to developers licensed by the console manufacturer; the rollout is expected "sometime in 2027", for PlayStation 5 and Xbox Series X|S in the near future, Nintendo Switch is being worked on: <https://godotengine.org/article/godot-foundation-receives-donation-of-console-porting-technology-from-w4-games>.
- Microsoft publishes the Game Development Kit for PC on GitHub (<https://github.com/microsoft/GDK>, described as free for all developers). The tools for Xbox consoles are only available to licensed partners (<https://learn.microsoft.com/en-us/gaming/gdk/docs/gdk-dev/development-downloads/access-resources>). The text of the public GDK licence was not checked for this document, so **no GDK file is copied into this repository**. A developer installs it themselves under Microsoft's terms.

We therefore build no console port of our own. The goal is to stay compatible with what the Foundation will ship, and to give games one neutral place for what every platform adds around the game.

## Compatibility notes (where this fork differs from upstream)

A console port touches the platform folder, `drivers/SCsub`, `core/SCsub`, the display server and the rendering driver interface. Known differences to upstream Godot in those places:

- `servers/rendering/rendering_device_driver.h` has ray tracing entries (`AccelerationStructure`, `RaytracingPipeline`, `raytracing_pipeline_create`, ...) and `command_render_draw_indirect_count`, which come from the path tracing port (see `RAYTRACING.md`). They are pure virtual. A port written against upstream's driver interface has to give them an "unsupported" body to compile. The git history of this repository is flattened, so this list may be incomplete.
- `SConstruct` has the fork's profile handling (`profile_used_classes`, modules that opt in with `can_disable_if_unused()`), see `SLIM_EXPORT.md`. A platform folder is not affected.
- Nothing in this document's work changes platform detection, `drivers/SCsub`, `core/SCsub` or the driver interface.

If you find another difference that breaks a port, add it here.

## Platform services

Module `platform_services` (singleton `PlatformServices`, class `PlatformServicesProvider`). It is the one interface for what a platform adds around the game. It uses only generic terms; it knows no platform and no vendor.

| Area | Calls | Without a provider |
| --- | --- | --- |
| Users | `get_users`, `get_primary_user`, `is_signed_in`, `request_sign_in`, `request_user_switch`, signals `user_signed_in`/`user_signed_out` | one local user, always signed in |
| Controllers | `assign_controller`, `get_controller_user`, `get_user_controllers`, `get_unassigned_controllers`, `is_pause_recommended`, signals `controller_user_changed`, `controller_lost`, `controller_restored` | works (bookkeeping on top of `Input`) |
| Lifecycle | `notify_suspend`, `notify_resume`, `notify_constrained`, signals `suspending`, `resumed`, `constrained_changed` | works; suspend asks `SaveSystem` for an autosave and drains its writer |
| Save data | `get_save_limits`, `apply_save_limits` (lowers `savegame/max_size_mb`) | no limits |
| Achievements | `unlock_achievement`, `set_achievement_progress`, `get_achievements`, signal `achievement_changed` | stored in `user://platform_services_achievements.json` |
| Presence | `set_presence` | nothing (logged once with `--verbose`) |
| On-screen keyboard | `request_text_input`, signal `text_input_finished` | answers at once with `accepted = false`, so the game uses its own field |
| Safe area | `get_safe_area(size)` (pixels; the display's safe area on phones, else the whole window) | whole window |
| Language | `get_system_language`, `get_preferred_languages` | the OS locale |
| Content restrictions | `get_content_restrictions` (`age_limit`, `rating_system`, `chat_allowed`, `user_content_allowed`, `purchases_allowed`) | nothing restricted, age unknown (`-1`) |
| Permissions | `check_permission("online_play" / "chat" / "user_content" / "purchases" / "voice")` | allowed |

A provider extends `PlatformServicesProvider` (script or GDExtension) and implements only what its platform has. For everything else the services print one warning, "provider X does not implement Y". Providers must not block: start the work and report with `PlatformServices.notify_*`.

```gdscript
class_name MyPlatform extends PlatformServicesProvider
func _get_provider_name() -> String: return "My platform"
func _get_capabilities() -> PackedStringArray: return ["users", "achievements"]
func _get_users() -> Array[Dictionary]: return [{"id": "u1", "display_name": "Alex", "signed_in": true}]
func _set_achievement_progress(user_id, achievement, percent): ...  # call the platform
```

`PlatformServices.set_provider(MyPlatform.new())` at start-up (an autoload or the port's start code). Games can ask `PlatformServices.has_capability("achievements")` to decide what to show. Steam and other stores can use the same interface.

How the pieces fit with what exists: sign-out and suspend use `SaveSystem` (PR 213) and its `emit_autosave_requested("suspend")`; cloud saves of a platform go through `SaveCloudProvider` as before.

Where the pieces are:

- `modules/platform_services` (all builds, optional, slim-friendly), `modules/console_simulator` (editor builds only).
- One small core change: `Input::set_event_filter_function()` (an optional filter, null by default).

Not covered, on purpose: payments and purchases, online matchmaking, voice chat, store pages. They differ too much per platform and belong in the port.

## Console simulator

Module `console_simulator` (singleton `ConsoleSimulator`). It runs a game on a PC as if it were on a console and uses the platform services above with its own provider, so the game's console code paths run without any console. It is a development tool: it exists in **editor builds only** (a game started with the editor's Play button runs with the editor binary), never in export templates, and it does nothing inside the editor itself.

Start it:

- `--console-profile=NAME_OR_FILE` on the command line, for example `godot --path my_game --console-profile=home_like`, or
- the project setting `console_simulator/profile` (name or path of a `.cfg` file), so the editor's Play button uses it, or
- from a script: `ConsoleSimulator.start("handheld_like")`.

What it enforces:

| Rule | How |
| --- | --- |
| Controller-only input | keyboard, mouse and touch events are dropped before the game sees them (a small hook in `Input`, `set_event_filter_function`, null in normal runs). With `virtual_controller` (default) the keyboard drives a simulated pad, table below. |
| Memory limit | `limit_mb` of the engine's memory (editor builds count allocations) and `video_limit_mb`. At 90 % the game gets `NOTIFICATION_OS_MEMORY_WARNING`; above the limit the simulator logs an error (`action = "warn"`) or ends the game with exit code 77 (`action = "quit"`). |
| Suspend and resume | `suspend()` asks for an autosave (`SaveSystem`), emits `PlatformServices.suspending`, sends `NOTIFICATION_APPLICATION_PAUSED`, pauses the scene tree and drops all input; `resume()` reverses it. |
| User switching | several simulated users; `switch_user()` signs the next one in and gives the controller to it; `sign_out_current_user()`; controller unplug and plug-in raise `controller_lost` / `controller_restored`. |
| Safe area | a shaded border on screen and `PlatformServices.get_safe_area()` returns the same rectangle (`safe_area_percent`). |
| Fixed resolutions and frame rates | `modes = ["1920x1080@60", ...]`: window size, resizing off, `Engine.max_fps`. F6 switches between modes, like docked and handheld. |
| Services | denied permissions, content restrictions, save limits (fed into `savegame/max_size_mb`), language, an on-screen keyboard that answers with the initial text, achievements and presence kept in memory. |

Hotkeys (switch off with `hotkeys = false`): F6 next display mode, F8 memory warning, F9 suspend / resume, F10 switch user, F11 unplug / plug in the controller.

Virtual controller (keyboard to pad): Enter, Space = A; Backspace = B; X = X; C = Y; Q / E = left / right shoulder; 1 / 3 = left / right trigger; Tab = Back; P = Start; arrow keys = D-pad; W A S D = left stick; I J K L = right stick; R / F = stick clicks.

Profiles: built-in `home_like` (1080p60 and 2160p30, 8 GB, 90 % safe area, 3 users), `handheld_like` (720p30 and 1080p60, 3 GB, 1 user), `low_spec` (720p30, 2 GB). **The numbers are examples for testing, not the specification of any device.** A `.cfg` file:

```ini
[simulator]
name="my_profile"
controller_only=true
virtual_controller=true
hotkeys=true
hud=true
language="de"
# "seconds:action[:argument]". Actions: suspend, resume, switch_user, sign_out, disconnect_controller, reconnect_controller, memory_warning, display_mode[:index], quit[:code]
timeline=PackedStringArray("30:suspend", "35:resume", "60:disconnect_controller", "65:reconnect_controller")

[display]
modes=PackedStringArray("1920x1080@60", "1280x720@30")
safe_area_percent=90.0
show_safe_area=true

[memory]
limit_mb=3072
video_limit_mb=1536
action="warn"   # or "quit"

[users]
count=2
sign_in_at_start=true

[services]
denied_permissions=PackedStringArray("chat")
age_limit=12
chat_allowed=false
user_content_allowed=true
purchases_allowed=true
save_max_slot_bytes=1048576
save_max_slots=3
```

The timeline makes runs repeatable without anybody pressing keys (for example on a build machine).

What it does **not** do: it does not emulate CPU or GPU speed, memory layout, file system limits, store rules or any console API, and passing it is not a certification. A physical pad that is "unplugged" in the simulator keeps sending input from its driver; with the virtual controller unplugging is complete. Memory counting needs an editor build (debug allocations).

Not tested yet: Windows and macOS, a physical pad on the PC, running with the editor's Play button (the project setting path is the same code as the command line).

## External platform template

For a licensed developer: `misc/external_platform_template/` holds a skeleton platform folder (`externalstub`) that lives outside this repository. It has no SDK, no header and no manufacturer name. It builds a headless program on a Linux or BSD PC and reports "Not implemented" for everything a real port has to supply: display, rendering, audio, controllers, user accounts, suspend and resume, export. In the export dialog it appears as "External Stub" and refuses to export with a clear message.

Why a folder and not an option: the build system finds platforms by looking for `platform/*/detect.py`, so a platform can be any folder that is linked there. `tools/godot-noa/link_external_platform.py` does that (`check`, `add`, `remove`, `list`), keeps the link out of git (`.git/info/exclude`) and does not touch `SConstruct`, `drivers/SCsub`, platform detection or the rendering driver interface. These are the places where the Foundation's console port will change things, so this fork keeps clear of them.

```
python3 tools/godot-noa/link_external_platform.py check my_platform
python3 tools/godot-noa/link_external_platform.py add my_platform
scons platform=my_platform target=template_debug
tools/godot-noa/test_external_platform_template.sh      # tries the stub itself
```

What the template shows a port author (details in its README): the functions of `detect.py`, the include path `configure()` must add (`#platform/<name>`), that `core/SCsub` lists the platforms that get zstd's assembly by name (a new platform defines `ZSTD_DISABLE_ASM`), the pure virtuals of `OS`, the registration functions of the export plugin and of the platform API, and where each `PORT:` replacement goes.

What it cannot do: it is not a port. A port also needs a `DisplayServer`, a rendering driver (the fork's `RenderingDeviceDriver` has extra pure virtuals compared with upstream, see the notes above) and export templates; that is the licensed developer's work, or the Foundation's templates once available.

## What a licensed developer has to add

The engine part that decides everything is the port itself (OS, display server, rendering driver, audio, input, export templates). We do not provide it. A developer with a manufacturer licence either uses the Foundation's templates once they are available, or writes their own. On top of that, for this layer: write a `PlatformServicesProvider` that calls the manufacturer's service functions. That is all this fork needs from them.

## Slim rule

The module opts in with `can_disable_if_unused()`: when the project does not use any of its classes, the export template is built without it. Exports of projects that never call `PlatformServices` contain nothing of it. The console simulator is compiled into editor builds only: no export template contains any of it, whatever the project says.

## Tests

Unit tests: `bin/godot... --test --test-case="*PlatformServices*,*ConsoleSimulator*"`. Script tests: `bin/godot... --headless --path tests/platform_services --script test.gd` (fake provider) and `--path tests/console_simulator --script test.gd` (simulator with a timeline, about 3 seconds); both print `RESULT PASS`. Template for external platforms: `tools/godot-noa/test_external_platform_template.sh`. Not tested: the build without the `savegame` module, a template build with the services, Windows/macOS builds.
