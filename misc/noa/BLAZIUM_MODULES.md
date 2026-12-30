# Blazium modules: assessment for GodotN

Status: 2026-12-25, source: branch `blazium_4.8` (MIT, Godot 4.8). Size = module source without third-party code (estimate). "Effort" = upkeep on Godot updates. The ratings are based on module descriptions, dependencies and build files; licences of third-party code and SDKs must be checked individually before taking a module over.

## Already taken over
dotenv, dotini, dotcsv, yaml, jwttool, autowork, httpserver, remote_control, goap, justamcp, assettags, semanticsearch. Open as separate PRs (one module each, without SDK and account): sqlite3, tiled_importer, json_module, clickertools (BigNum), socketio, rcon, dragonbones, trenchbroom, navimesh_export.

## Recommended as an optional extension (proprietary SDK or online service)

| Module | Use | SDK / service | Size | Effort | Recommendation |
|---|---|---|---|---|---|
| steam | Steamworks: tickets, achievements, workshop | Steamworks SDK (Valve terms, not allowed in the repo) | 615 KB | high | Extension; the developer gets the SDK |
| discord_module | Rich presence, OAuth, invitations | Discord Social SDK (proprietary) | 248 KB | medium | Extension |
| socialexports | Discord embedded app | Discord service | 113 KB | low | Extension, together with discord |
| xbox_module | Xbox on PC | Microsoft GDK (proprietary, Windows only) | 868 KB | high | Extension |
| portals | Web portals (CrazyGames, Poki, Newgrounds, Meta ...) | their web SDKs and accounts | 102 KB | medium | Extension, web export only |
| blazium_games, town_sdk, warcry | Blazium multiplayer services, voice | Blazium server needed | 95-275 KB | high | Do not take over |
| anticheat | Anti-cheat runtime | loads closed-source runtimes | 127 KB | high | Do not take over |
| crash_reporter, analytics, coldstorage | Crash reports, telemetry, cold storage | Blazium backend or own server | 176-457 KB | medium | Later, only with an own server |
| twitchapi, kickapi, obsclient, crowdcontrol, ircclient | Streaming integration | no SDK, but the developer's accounts/tokens | 123-490 KB | low | Extension, bundled as "Streaming" |

## Without SDK, but large or with an open question

| Module | Use | Licence / third-party code | Size | Effort | Recommendation |
|---|---|---|---|---|---|
| gif | Load/save GIF, capture | cgif (MIT) | 187 KB | medium (needs image hooks in core) | Next, with a small core patch |
| multiuser_editor | Shared editing in the editor | uses ENet (in Godot) | 711 KB | high (editor changes) | Later |
| enet_server, games_enet_webrtc | ENet server, ENet over WebRTC | ENet (in Godot) | 130 KB | medium | Later, for dedicated servers |
| luau_module | Luau scripting language | Luau (MIT), very large third-party code | 696 KB | high | Not now |
| llama_cpp, sherpa_onnx, ai_context, ai_controller, justaacp | Local AI, speech, agents in game/editor | llama.cpp (MIT), sherpa-onnx (Apache-2.0), models needed | 115-260 KB + huge third-party code | high | Later, individually and switchable; does not fit "stay small" |
| openssl_tls | OpenSSL instead of mbedTLS | OpenSSL (Apache-2.0) | 98 KB | high | Do not take over |
| obfuscation | Blazium branding (identity, marks) | Blazium-specific | 388 KB | - | Do not take over (our build protection is a separate path) |
| dddbrowser | Luau browser/debug | needs luau_module | 253 KB | medium | Not now |
| inter_dvd, livewallpaper, screensaver, device_autorun | Special Windows exports (DVD, wallpaper, screensaver, autorun) | none | 33-588 KB | medium | Only on request |
