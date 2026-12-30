# Official Unity packages and what GodotN has for them

Basis: the public package lists of the Unity manual ("Released packages" and "Core packages", Unity 6.6, state of the pages 2026-11) plus a few well-known packages that are not listed there (Burst, Mathematics, Netcode for GameObjects, TextMeshPro; these from knowledge, not from the list). Everything is rebuilt from documented behaviour, **no Unity package code**, no Unity assets, no copied documentation text. Purpose: whoever imports a Unity project should find a counterpart for each package used, and the import can read `Packages/manifest.json` and map the names below (`com.unity.*` → counterpart).

Legend: ✅ available (built in, module or catalogue package), 🟡 partial or in progress, ❌ missing, 🚫 deliberately not (a Unity service, does not fit the engine or not worth it). "Package" = an entry in the package manager (optional, from the catalogue).

## Graphics and look

| Unity package | Counterpart | State |
|---|---|---|
| Universal / High Definition Render Pipeline, SRP Core | renderers Forward+/Mobile/Compatibility; no pipeline swapping | 🚫 1:1. The import translates materials and settings, not the pipeline |
| Shader Graph | VisualShader (+ graph editor extensions) | 🟡 import of Shader Graph files missing |
| Visual Effect Graph | `particle_system`, `particle_effects`, `UNITY_PARTICLES*.md`, `VFX_GRAPH_STUDIE.md` | 🟡 |
| Post Processing (v2) | module `post_process` (volumes, profiles) | ✅ |
| Cinemachine | module `virtual_camera` (3D); 2D follows | ✅ 3D |
| Timeline | module `timeline` | ✅ |
| Unity Denoising | lightmapper denoiser (built in) | ✅ |
| Terrain Tools | terrain module (BBTerrain) | 🟡 |
| ProBuilder | package Level Kit | ✅ |
| Splines | package Spline Kit | ✅ |
| Alembic | – | ❌ small, little demand |
| FBX Exporter | FBX import yes, export no | ❌ small |
| Recorder | Movie Maker mode (built in) | ✅ |
| Decals (URP/HDRP) | package Decal Kit | ✅ |

## 2D

| Unity package | Counterpart | State |
|---|---|---|
| 2D Sprite, 2D Tilemap Editor | Sprite2D, TileMap (built in) | ✅ |
| 2D Animation (skinning, bones) | Skeleton2D, Polygon2D (built in); editor extensions in progress | 🟡 |
| 2D SpriteShape | curve shapes in progress | 🟡 |
| 2D Tilemap Extras (Rule Tiles) | tile rules in progress | 🟡 |
| 2D Pixel Perfect | pixel snap in the viewport exists, a dedicated camera component is missing | ❌ small, widely used |
| 2D PSD Importer, 2D Aseprite Importer | – | ❌ importer as a package |
| 2D Tooling | – | 🚫 |

## UI, input, text

| Unity package | Counterpart | State |
|---|---|---|
| uGUI, TextMeshPro | Control nodes, RichTextLabel | ✅ (import mapping handled by the Unity import) |
| UI Toolkit | UI Builder | 🟡 in progress |
| Input System | module `input_system`; import of the Input Manager axes | ✅ |
| Localization | translation server (built in); import of string tables missing | 🟡 |

## Gameplay and AI

| Unity package | Counterpart | State |
|---|---|---|
| AI Navigation | navigation + `NavigationMover3D` | ✅ |
| Animation Rigging | `ik_posing`, skeleton IK | 🟡 |
| Character Controller | CharacterBody2D/3D (built in) | ✅ |
| Behavior (behaviour trees) | `goap`, `graph_script`; no behaviour tree editor | 🚫 not for now |
| ML Agents, Sentis (inference) | – | 🚫 built in; possible later as a GDExtension package |
| Visual Scripting | `graph_script` / `VISUAL_SCRIPT.md` | ✅ |
| Entities, Collections, Burst, Mathematics, Unity Physics, Entities Graphics | `packed_math`, `@native` functions, Jolt; **no ECS conversion** (users' systems are not converted) | 🚫 / 🟡 |

## Networking, server

| Unity package | Counterpart | State |
|---|---|---|
| Netcode for GameObjects, Unity Transport, Multiplayer Tools | module `netcode`, ENet/WebSocket/WebRTC | ✅ |
| Netcode for Entities | – | 🚫 (ECS) |
| Dedicated Server | `server_runtime`, server export | ✅ |
| Multiplayer Play Mode | several instances (built in) | ✅ |
| Multiplayer Services, Vivox, Friends, Leaderboards, Authentication, Player Accounts, Cloud Save, Economy, Analytics, Remote Config, Moderation, User Reporting, Push Notifications, Cloud Build, CCD, Cloud Diagnostics, Ads Mediation, Advertisement | Unity services that exist only with Unity's servers | 🚫. Counterparts where sensible: Steam/Discord/Xbox packages (friends, leaderboards), module `savegame` (local save games) |

## Platforms and XR

| Unity package | Counterpart | State |
|---|---|---|
| Steamworks API | package Steam (GodotSteam) + Steam export profile | ✅ |
| Microsoft GDK (+Tools, Intelligent Delivery) | package Xbox | 🟡 |
| OpenXR, XR Plugin Management, Oculus XR, Meta OpenXR, Android XR, XR Hands, XR Composition Layers | OpenXR (built in), `mobile_vr`, `webxr` | ✅ |
| visionOS, PolySpatial | module `visionos_xr` | 🟡 |
| ARKit, ARCore, AR Foundation | – | ❌ package (large work) |
| XR Interaction Toolkit | – | ❌ package (grabbing, teleport, UI in space) |
| In-App Purchasing, Mobile Notifications | – | ❌ packages per store (Android/iOS plugins) |
| Adaptive Performance | – | 🟡 in progress |
| Android Logcat, Device Simulator Devices | – | ❌ small |
| Addressables (+ Android), Scriptable Build Pipeline, Asset Manager | `content_packs` (downloadable content), PCK | 🟡 |
| Web Stripping Tool | slim export (web) | ✅ |
| Platform Toolkit | – | 🚫 |
| Sysroot/toolchain packages | – | 🚫 |

## Tools

| Unity package | Counterpart | State |
|---|---|---|
| Unity Version Control (collab-proxy) | package Git Support | ✅ |
| JetBrains Rider, Visual Studio Editor | external editors (built in) | ✅ |
| Editor Coroutines | `await` | ✅ |
| Memory Profiler, Frame Debugger | Memory Profiler, Frame Debugger | 🟡 |
| Profile Analyzer, Profiling Core API | – | ❌ small |
| Project Auditor (rules) | module `project_checker` | ✅ |
| Test Framework (+ Performance, UI Test, Code Coverage) | – (own scripts only) | ❌ package, useful for teams |
| External Dependency Manager, SharpZipLib, Services Tooling, Deployment, Cloud Services Apis | – | 🚫 |
| Tutorial Framework / Authoring Tools | – | 🚫 |
| Occlusion Culling, portals | – | 🟡 in progress |

## What the import does with this

1. Read `Packages/manifest.json` (and `packages-lock.json`); check every `com.unity.*` line against this table.
2. With a counterpart ✅/🟡: name in the report what was mapped and offer to load the matching package from the catalogue (one question, see `PACKAGES.md`, "Project in a team"). One bundle per group is possible.
3. 🚫/❌: list clearly ("not taken over: Unity Analytics, because it is a Unity service"), without stopping the import.
4. Unknown packages (third party): only name them.

The mapping is stored as data in `misc/noa/unity_package_map.json` (id → counterpart, state, note; for catalogue packages `catalog_id` = id of the entry in the extension catalogue), so the import reads it without code and gaps that get closed need to be changed only there.
