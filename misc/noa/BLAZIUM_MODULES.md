# Blazium-Module: Bewertung für Godot-Noa

Stand: 2026-12-25, Quelle: Branch `blazium_4.8` (MIT, Godot 4.8). Größe = Quelltext des Moduls
ohne Fremdcode (Schätzung). "Aufwand" = Pflege bei Godot-Updates. Die Einstufungen beruhen auf
Modulbeschreibung, Abhängigkeiten und Build-Dateien; Lizenzen von Fremdcode und SDKs sind vor
einer Übernahme einzeln zu prüfen.

## Schon übernommen
dotenv, dotini, dotcsv, yaml, jwttool, autowork, httpserver, remote_control, goap, justamcp,
assettags, semanticsearch (PR 8, 32). Als eigene PRs offen (je ein Modul, ohne SDK und Konto):
sqlite3, tiled_importer, json_module, clickertools (BigNum), socketio, rcon, dragonbones,
trenchbroom, navimesh_export.

## Als optionale Erweiterung empfohlen (proprietäres SDK oder Online-Dienst)

| Modul | Nutzen | SDK / Dienst | Größe | Aufwand | Empfehlung |
|---|---|---|---|---|---|
| steam | Steamworks: Tickets, Erfolge, Workshop | Steamworks-SDK (Valve-Bedingungen, nicht im Repo erlaubt) | 615 KB | hoch | Erweiterung, SDK holt der Entwickler |
| discord_module | Rich Presence, OAuth, Einladungen | Discord Social SDK (proprietär) | 248 KB | mittel | Erweiterung |
| socialexports | Discord Embedded App | Discord-Dienst | 113 KB | niedrig | Erweiterung, zusammen mit discord |
| xbox_module | Xbox auf PC | Microsoft GDK (proprietär, nur Windows) | 868 KB | hoch | Erweiterung |
| portals | Web-Portale (CrazyGames, Poki, Newgrounds, Meta ...) | deren Web-SDKs und Konten | 102 KB | mittel | Erweiterung, nur Web-Export |
| blazium_games, town_sdk, warcry | Blazium-Multiplayer-Dienste, Voice | Blazium-Server nötig | 95-275 KB | hoch | nicht übernehmen |
| anticheat | Anti-Cheat-Runtime | lädt Closed-Source-Runtimes | 127 KB | hoch | nicht übernehmen |
| crash_reporter, analytics, coldstorage | Absturzberichte, Telemetrie, Cold Storage | Blazium-Backend bzw. eigener Server | 176-457 KB | mittel | später, nur mit eigenem Server |
| twitchapi, kickapi, obsclient, crowdcontrol, ircclient | Streaming-Integration | kein SDK, aber Konten/Tokens des Entwicklers | 123-490 KB | niedrig | Erweiterung, gebündelt als "Streaming" |

## Ohne SDK, aber groß oder mit offener Frage

| Modul | Nutzen | Lizenz / Fremdcode | Größe | Aufwand | Empfehlung |
|---|---|---|---|---|---|
| gif | GIF laden/speichern, Aufnahme | cgif (MIT) | 187 KB | mittel (braucht Image-Hooks im Core) | als Nächstes, mit kleinem Core-Patch |
| multiuser_editor | Gemeinsames Bearbeiten im Editor | nutzt ENet (in Godot) | 711 KB | hoch (Editor-Eingriffe) | später |
| enet_server, games_enet_webrtc | ENet-Server, ENet über WebRTC | ENet (in Godot) | 130 KB | mittel | später, für Dedicated Server |
| luau_module | Luau-Skriptsprache | Luau (MIT), sehr großer Fremdcode | 696 KB | hoch | nicht jetzt |
| llama_cpp, sherpa_onnx, ai_context, ai_controller, justaacp | Lokale KI, Sprache, Agenten im Spiel/Editor | llama.cpp (MIT), sherpa-onnx (Apache-2.0), Modelle nötig | 115-260 KB + riesiger Fremdcode | hoch | später, einzeln und abschaltbar; passt nicht zu "klein bleiben" |
| openssl_tls | OpenSSL statt mbedTLS | OpenSSL (Apache-2.0) | 98 KB | hoch | nicht übernehmen |
| obfuscation | Blazium-Kennzeichnung (Identität, Marken) | Blazium-spezifisch | 388 KB | - | nicht übernehmen (Noas Build-Schutz ist eigener Weg) |
| dddbrowser | Luau-Browser/Debug | braucht luau_module | 253 KB | mittel | nicht jetzt |
| inter_dvd, livewallpaper, screensaver, device_autorun | Windows-Spezialexporte (DVD, Wallpaper, Screensaver, Autorun) | keine | 33-588 KB | mittel | nur auf Wunsch |
