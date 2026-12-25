# RPG-Maker-Import (Erweiterung für Godot-Noa)

Importiert **editierbare Projektordner** von RPG Maker **MV und MZ** (JSON-Daten) in ein Godot-Projekt.
Die Erweiterung ist ein normales Editor-Plugin und **kein Teil der Engine**. Sie wird nur bei Bedarf
heruntergeladen, damit der Editor klein bleibt, und nur im Editor gebraucht, nie im exportierten Spiel.

## Installieren

1. Ordner `addons/rpgmaker_import` in das eigene Godot-Projekt kopieren (oder das Release-Paket `rpgmaker_import.zip` entpacken).
2. Projekt > Projekteinstellungen > Plugins > "RPG Maker Import" aktivieren.
3. Projekt > Werkzeuge > "RPG-Maker-Projekt importieren..." wählen, den RPG-Maker-Projektordner angeben, importieren.

Das Paket baut `tools/godot-noa/package_extension.sh rpgmaker_import`.

## Was importiert wird

- Karten als Szenen (`maps/*.tscn`): Ebenen 1 bis 4 als `TileMapLayer`, Schatten, Kacheln mit Stern über den Figuren, Regionen als Meta.
- Tilesets als `TileSet` (`tilesets/*.res`): Autotiles A1 bis A4 werden aus den Viertelkacheln zusammengesetzt, nur benutzte Kacheln kommen hinein.
  Passierbarkeits-Flags stehen als Custom Data `rpgm_flags`.
- Events als Knoten mit allen Seiten (Bedingungen, Bild, Befehlsliste); zur Laufzeit wählt jedes Event die aktive Seite nach Schaltern, Variablen, Selbstschaltern und Items.
- **Spielbar (Stufe 2):** Spielerfigur (erster Held der Startgruppe) mit Pfeiltasten und Aktionstaste (`ui_accept`), Kamera,
  Kollision mit Kacheln (Flags der Kacheln, Tresen) und Events, Kartenwechsel. Ausloeser: Aktionstaste, Spielerberührung, Autostart, Parallel.
- **Eventbefehle (Stufe 2):** Text (mit `\V[n]`, `\N[n]`, `\G`), Auswahl, Bedingungen (Schalter, Variable, Selbstschalter, Richtung, Gold, Items, Taste),
  Schleifen, Marken/Sprung, Schalter, Variablen (Konstante, Variable, Zufall, Items/Gold/Karten-ID), Selbstschalter, Gold, Items/Waffen/Rüstungen,
  Gruppe, Kartenwechsel, Event versetzen/löschen, Warten, Gemeinsame Events, BGM/BGS/SE (nur `.ogg`). Nicht unterstützte Befehle werden einmal als Warnung gemeldet und übersprungen.
- Datenbank (Actors, Classes, Skills, Items, Weapons, Armors, Enemies, Troops, States, Animations, CommonEvents, System, Tilesets) in `database.res`.
- `img/` und `audio/` des Projekts, `IMPORT_REPORT.md` mit Zählern, Plugins und Warnungen.

Das Ergebnis läuft ohne das Plugin (die nötigen Hilfsskripte liegen in `runtime/`). Mit der Option "Startkarte als Hauptszene setzen"
wird das Projekt direkt spielbar (Hauptszene, Fenstergröße aus `System.json`).

## Was nicht importiert wird

- Fertige, verschlüsselte Spiele anderer werden **nicht entschlüsselt** (verschlüsselte Dateien werden übersprungen und im Bericht gemeldet).
- Plugins (JavaScript) und RPG-Makers eigener Engine-Code werden nicht übernommen.
- Kampf, Menüs, Speichern, Bewegungsrouten und automatische Bewegung von Events, Bilder/Animationen/Bildschirmeffekte, Fahrzeuge.
- RPG Maker VX Ace, VX, XP, 2000/2003 (keine JSON-Daten) folgen später.

## Standard-Assets (RTP) und Lizenzen

Die mitgelieferten Grafiken und Sounds von RPG Maker dürfen je nach Version nur in RPG-Maker-Spielen genutzt werden.
Gib im Importdialog optional den Ordner mit den Standard-Assets an (z. B. den installierten RTP-Ordner). Gleiche Dateien
im Projekt werden dann nicht kopiert. Details: `docs/godot-noa/rpgmaker-import.md`.

## Tests

`tests/run_tests.gd`, `tests/check_sprite.gd` und `tests/run_stage2.gd` erzeugen ein kleines MV-Projekt und prüfen den Import ohne Fenster:

```bash
# Testprojekt mit Plugin und Testskripten anlegen
mkdir -p /tmp/rpgm_test/proj/addons && cd /tmp/rpgm_test/proj
printf 'config_version=5\n\n[application]\nconfig/name="RpgmTest"\n' > project.godot
cp -r <repo>/extensions/rpgmaker_import/addons/rpgmaker_import addons/
cp <repo>/extensions/rpgmaker_import/tests/*.gd .
godot --headless --path . --import
godot --headless --path . --script res://run_tests.gd
godot --headless --path . --import          # importiert die kopierten Bilder
godot --headless --path . --script res://check_sprite.gd
godot --headless --path . --script res://run_stage2.gd   # Kollision, Spieler, Eventbefehle
```

Geprüft mit Godot 4.5 (headless, Cloud). Lauf auf Godot-Noa 4.9-dev steht noch aus (Testplan im Pull Request).
