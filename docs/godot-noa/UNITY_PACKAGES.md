# Offizielle Unity-Pakete und was Godot-Noa dafür hat

Grundlage: die öffentlichen Paketlisten des Unity-Handbuchs ("Released packages" und "Core packages", Unity 6.6, Stand der
Seiten 2026-11) plus ein paar bekannte Pakete, die dort nicht stehen (Burst, Mathematics, Netcode for GameObjects, TextMeshPro;
diese aus Kenntnis, nicht aus der Liste). Alles ist nach dokumentiertem Verhalten nachgebaut, **kein Unity-Paketcode**, keine
Unity-Assets, kein kopierter Doku-Text. Zweck: Wer ein Unity-Projekt importiert, soll für jedes benutzte Paket ein Gegenstück
finden, und der Import kann `Packages/manifest.json` lesen und die Namen unten zuordnen (`com.unity.*` → Gegenstück).

Legende: ✅ vorhanden (eingebaut, Modul oder Katalog-Paket), 🟡 teilweise oder in Arbeit, ❌ fehlt, 🚫 bewusst nicht
(Dienst von Unity, passt nicht zur Engine oder lohnt nicht). "Paket" = Eintrag im Paketmanager (optional, aus dem Katalog).

## Grafik und Aussehen

| Unity-Paket | Gegenstück | Stand |
|---|---|---|
| Universal / High Definition Render Pipeline, SRP Core | Renderer Forward+/Mobile/Compatibility; kein Pipeline-Austausch | 🚫 1:1. Der Import übersetzt Materialien und Einstellungen, nicht die Pipeline |
| Shader Graph | VisualShader (+ Graph-Editor-Ausbau) | 🟡 Import von Shader-Graph-Dateien fehlt |
| Visual Effect Graph | `particle_system`, `particle_effects`, `UNITY_PARTICLES*.md`, `VFX_GRAPH_STUDIE.md` | 🟡 |
| Post Processing (v2) | Modul `post_process` (Volumes, Profile) | ✅ |
| Cinemachine | Modul `virtual_camera` (3D); 2D folgt im 2D-Thread | ✅ 3D |
| Timeline | Modul `timeline` | ✅ |
| Unity Denoising | Lightmapper-Denoiser (eingebaut) | ✅ |
| Terrain Tools | Terrain-Modul (BBTerrain), Gelände-Thread | 🟡 |
| ProBuilder | Paket Level Kit | ✅ |
| Splines | Paket Spline Kit | ✅ |
| Alembic | – | ❌ klein, wenig Bedarf |
| FBX Exporter | FBX-Import ja, Export nein | ❌ klein |
| Recorder | Movie Maker Modus (eingebaut) | ✅ |
| Decals (URP/HDRP) | Paket Decal Kit | ✅ |

## 2D

| Unity-Paket | Gegenstück | Stand |
|---|---|---|
| 2D Sprite, 2D Tilemap Editor | Sprite2D, TileMap (eingebaut) | ✅ |
| 2D Animation (Skinning, Bones) | Skeleton2D, Polygon2D (eingebaut); Editor-Ausbau im 2D-Thread | 🟡 |
| 2D SpriteShape | Kurvenformen im 2D-Thread | 🟡 |
| 2D Tilemap Extras (Rule Tiles) | Tile-Regeln im 2D-Thread | 🟡 |
| 2D Pixel Perfect | Pixel-Snap im Viewport vorhanden, eigene Kamerakomponente fehlt | ❌ klein, viel genutzt |
| 2D PSD Importer, 2D Aseprite Importer | – | ❌ Importer als Paket, 2D-Thread abstimmen |
| 2D Tooling | – | 🚫 |

## UI, Eingabe, Text

| Unity-Paket | Gegenstück | Stand |
|---|---|---|
| uGUI, TextMeshPro | Control-Nodes, RichTextLabel | ✅ (Import der Zuordnung: Import-Thread) |
| UI Toolkit | UI Builder (eigener Thread) | 🟡 in Arbeit |
| Input System | Modul `input_system`; Import der Input-Manager-Achsen (PR 262) | ✅ |
| Localization | Übersetzungs-Server (eingebaut); Import der String Tables fehlt | 🟡 |

## Gameplay und KI

| Unity-Paket | Gegenstück | Stand |
|---|---|---|
| AI Navigation | Navigation + `NavigationMover3D` | ✅ |
| Animation Rigging | `ik_posing`, Skeleton-IK | 🟡 |
| Character Controller | CharacterBody2D/3D (eingebaut) | ✅ |
| Behavior (Verhaltensbäume) | `goap`, `graph_script`; kein Verhaltensbaum-Editor | 🚫 vorerst nicht (Entscheidung von Noa) |
| ML Agents, Sentis (Inference) | – | 🚫 eingebaut; später als GDExtension-Paket möglich |
| Visual Scripting | `graph_script` / VISUAL_SCRIPT.md | ✅ |
| Entities, Collections, Burst, Mathematics, Unity Physics, Entities Graphics | `packed_math`, `@native`-Funktionen, Jolt; **kein ECS-Umbau** (Entscheidung von Noa: Systeme der Nutzer werden nicht umgewandelt) | 🚫 / 🟡 |

## Netzwerk, Server

| Unity-Paket | Gegenstück | Stand |
|---|---|---|
| Netcode for GameObjects, Unity Transport, Multiplayer Tools | Modul `netcode`, ENet/WebSocket/WebRTC | ✅ |
| Netcode for Entities | – | 🚫 (ECS) |
| Dedicated Server | `server_runtime`, Server-Export | ✅ |
| Multiplayer Play Mode | mehrere Instanzen (eingebaut) | ✅ |
| Multiplayer Services, Vivox, Friends, Leaderboards, Authentication, Player Accounts, Cloud Save, Economy, Analytics, Remote Config, Moderation, User Reporting, Push Notifications, Cloud Build, CCD, Cloud Diagnostics, Ads Mediation, Advertisement | Dienste von Unity, die es nur mit Unitys Servern gibt | 🚫. Gegenstücke, wo sinnvoll: Steam/Discord/Xbox-Pakete (Freunde, Bestenlisten), Modul `savegame` (lokale Spielstände) |

## Plattformen und XR

| Unity-Paket | Gegenstück | Stand |
|---|---|---|
| Steamworks API | Paket Steam (GodotSteam) + Steam-Exportprofil | ✅ |
| Microsoft GDK (+Tools, Intelligent Delivery) | Paket Xbox | 🟡 |
| OpenXR, XR Plugin Management, Oculus XR, Meta OpenXR, Android XR, XR Hands, XR Composition Layers | OpenXR (eingebaut), `mobile_vr`, `webxr` | ✅ |
| visionOS, PolySpatial | Modul `visionos_xr` | 🟡 |
| ARKit, ARCore, AR Foundation | – | ❌ Paket (große Arbeit) |
| XR Interaction Toolkit | – | ❌ Paket (Greifen, Teleport, UI im Raum) |
| In-App Purchasing, Mobile Notifications | – | ❌ Pakete je Store (Android/iOS-Plugins) |
| Adaptive Performance | eigener Thread | 🟡 in Arbeit |
| Android Logcat, Device Simulator Devices | – | ❌ klein |
| Addressables (+ Android), Scriptable Build Pipeline, Asset Manager | `content_packs` (nachladbare Inhalte), PCK | 🟡 |
| Web Stripping Tool | Slim Export (Web) | ✅ |
| Platform Toolkit | – | 🚫 |
| Sysroot-/Toolchain-Pakete | – | 🚫 |

## Werkzeuge

| Unity-Paket | Gegenstück | Stand |
|---|---|---|
| Unity Version Control (collab-proxy) | Paket Git Support | ✅ |
| JetBrains Rider, Visual Studio Editor | Externe Editoren (eingebaut) | ✅ |
| Editor Coroutines | `await` | ✅ |
| Memory Profiler, Frame Debugger | Memory Profiler (PR), Frame Debugger (PR) | 🟡 |
| Profile Analyzer, Profiling Core API | – | ❌ klein |
| Project Auditor (Rules) | Modul `project_checker` | ✅ |
| Test Framework (+ Performance, UI Test, Code Coverage) | – (nur eigene Skripte) | ❌ Paket, nützlich für Teams |
| External Dependency Manager, SharpZipLib, Services Tooling, Deployment, Cloud Services Apis | – | 🚫 |
| Tutorial Framework / Authoring Tools | – | 🚫 |
| Occlusion Culling, Portale | eigener Thread | 🟡 in Arbeit |

## Was der Import damit macht

1. `Packages/manifest.json` (und `packages-lock.json`) lesen; jede `com.unity.*`-Zeile gegen diese Tabelle prüfen.
2. Mit Gegenstück ✅/🟡: im Bericht nennen, was zugeordnet wurde, und anbieten, das passende Paket aus dem Katalog zu laden
   (eine Frage, siehe PACKAGES.md "Projekt im Team"). Sammelpaket pro Gruppe ist möglich.
3. 🚫/❌: klar auflisten ("nicht übernommen: Unity Analytics, weil es Unitys Dienst ist"), ohne den Import zu stoppen.
4. Unbekannte Pakete (Drittanbieter): nur nennen.

Die Zuordnung steht als Daten in `misc/noa/unity_package_map.json` (id → Gegenstück, Stand, Hinweis, bei Katalog-Paketen `catalog_id` = Id des Eintrags im Erweiterungskatalog), damit der Import sie ohne Code
liest und Lücken, die geschlossen werden, nur dort geändert werden müssen.
