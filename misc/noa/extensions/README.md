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
| Steamworks SDK | Das Zip enthält Valves Steam-API-Bibliotheken (Valves Lizenz); die Zustimmung nennt das. Der Entwickler braucht ein Steam-Entwicklerkonto. |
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

## Discord und Xbox (geprüft, vorerst nicht herunterladbar)

Beide haben Katalogdateien (`discord.json`, `xbox.json`) mit `status`, stehen aber **nicht** in `index.json`.

- **Discord:** Die Social-SDK-Bedingungen (gültig ab 2025-03-17) erlauben Nutzung und Weitergabe nur eingebunden in die eigene Anwendung und verbieten Kopieren, Weitergeben und Verändern des SDK. Eine Erweiterung mit SDK-Binärdateien von uns wäre Weitergabe. Der Community-Wrapper `DiscordGodot/SocialSDK` hat nur einen Commit "init" (2026-07), keine lesbare Lizenz und keine Versionsangabe. Deshalb nicht aufgenommen.
- **Xbox:** Microsofts `XBOX-Godot-Sample` ist MIT (Wrapper), eine GDExtension für GDK, Xbox-Dienste und PlayFab, nur Xbox auf PC, von Microsoft mit Godot 4.7.1 getestet, ausdrücklich Beispielcode ohne Update-Rhythmus. Es ist nur als Quellcode veröffentlicht; ein fertiges Release zum Herunterladen ist nicht bekannt. Aufnahme erst, wenn es Release-Dateien gibt oder Noa einen Build-Schritt will.

## Katalogformat (wie im Paketmanager, PR 99, docs/godot-noa/PACKAGES.md)

`catalog/index.json` listet die Einträge (`{"entries": ["steam.json"]}`), pro Eintrag eine JSON-Datei mit `id`, `name`, `version`,
`description`, `install_to` (`res://addons/<ordner>`), `download_url` (nur https, fester Link auf das Zip), `sha256` (Hash der Zip-Datei)
und `requires_user_consent {title,text}`. Ohne gültigen `sha256` wird nichts installiert; `release_api` gibt es nicht mehr.
Der Hash muss aus der echten offiziellen Datei berechnet werden, nie geraten.

**Stand:** `steam.json` ist vollständig (Link und sha256 vom PC-Thread aus der echten Datei berechnet, nicht entpackt, nicht ausgeführt) und steht in `index.json`.
Das Zip enthält neben dem MIT-lizenzierten GodotSteam auch Valves `libsteam_api`/`steam_api64` (Valves Steamworks-Lizenz); die Zustimmung nennt das. Das Zip hat `addons/` an der Wurzel; der Paketmanager entfernt einen einzelnen obersten Ordner, hier also `addons`, was falsch einsortieren würde. Prüfen. Der Updater im Zip wird nicht aktiviert. Ob die Binärdateien in Godot-Noa 4.9-dev laden, ist **nicht geprüft** (PC-Test).
