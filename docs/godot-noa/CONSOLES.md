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

Not covered, on purpose: payments and purchases, online matchmaking, voice chat, store pages. They differ too much per platform and belong in the port.

## What a licensed developer has to add

The engine part that decides everything is the port itself (OS, display server, rendering driver, audio, input, export templates). We do not provide it. A developer with a manufacturer licence either uses the Foundation's templates once they are available, or writes their own. On top of that, for this layer: write a `PlatformServicesProvider` that calls the manufacturer's service functions. That is all this fork needs from them.

## Slim rule

The module opts in with `can_disable_if_unused()`: when the project does not use any of its classes, the export template is built without it. Exports of projects that never call `PlatformServices` contain nothing of it.

## Tests

Unit tests for the default behaviour: `bin/godot... --test --test-case="*PlatformServices*"`. Script test with a fake provider: `bin/godot... --headless --path tests/platform_services --script test.gd` (prints `RESULT PASS`). Not tested: the build without the `savegame` module, a template build, Windows/macOS builds.
