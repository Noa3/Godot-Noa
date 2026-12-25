# Erweiterungen zum Herunterladen (Steam, Discord, Xbox)

Entscheidung (Noa, 2026-12-25): Anbindungen, die ein fremdes SDK oder ein Konto brauchen, kommen
nicht in den Editor, sondern als Erweiterung, die der Entwickler bei Bedarf lädt. Twitch, Kick und
OBS sind vorerst gestrichen. Keine SDK-Dateien liegen in diesem Repository.

## Steam: GodotSteam

Wir bauen kein eigenes Steam-Modul. Das Blazium-Modul `steam` bleibt draußen. Stattdessen wird die
vorhandene **GodotSteam-GDExtension** angeboten.

| Punkt | Stand (aus Projektseiten gelesen, nicht ausprobiert) |
|---|---|
| Lizenz | MIT (Codeberg, Datei `license.md`) |
| Herkunft | `codeberg.org/godotsteam/godotsteam`, Branch `godot4`, Version 4.24. Das alte GitHub-Repo ist archiviert. |
| Godot-Versionen | Ziel 4.4 und neuer; das Changelog nennt Korrekturen für 4.6 und 4.7. Für 4.9-dev ist nichts belegt. |
| Steamworks SDK | Nicht enthalten. Der Entwickler lädt es von Valves Partnerseite und braucht ein Steam-Entwicklerkonto. |
| Einbindung | GDExtension nach `addons/godotsteam/` kopieren, kein Eingriff in die Engine |

Ablauf in Godot-Noa (Umsetzung beim Paketmanager):
1. Der Entwickler wählt "GodotSteam" im Erweiterungs-Katalog (`catalog/steam.json`).
2. Ein Hinweis nennt die Steamworks-SDK-Bedingungen; der Entwickler bestätigt, dass er sie selbst akzeptiert.
3. Der Editor lädt das Release von der Upstream-Seite auf den Rechner des Entwicklers nach `addons/godotsteam/`.
4. Das SDK holt der Entwickler selbst und legt die `steam_api`-Bibliothek daneben.

Offen und nicht geprüft: ob die veröffentlichten Binärdateien in Godot-Noa 4.9-dev laden (GDExtensions sind
zu älteren Versionen kompatibel gebaut, aber ein Test mit 4.9-dev fehlt), die genauen Namen der Release-Dateien
und ob ein eigener Build mit `api_version` für 4.9 nötig ist. Die Hosts `codeberg.org` und `godotsteam.com` waren aus
dieser Umgebung nicht erreichbar.

## Discord und Xbox

Später, gleiches Muster. Discord braucht das Discord Social SDK (proprietär, Konto nötig), Xbox das Microsoft GDK
(Windows, Partnerprogramm). Vor der Aufnahme in den Katalog sind Lizenz und Weitergabebedingungen jeweils zu prüfen.
