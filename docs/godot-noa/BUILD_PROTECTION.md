# Godot-Noa: Schutz des eigenen exportierten Spiels

Dieser Schutz richtet sich an Entwickler, die **ihr eigenes** exportiertes Spiel
vor beiläufigem Ansehen des Quellcodes und der Assets schützen wollen.
Er macht das Spiel **nicht unknackbar** — wer entschlossen genug ist, kann den
Schlüssel aus der exportierten Binärdatei extrahieren. Das gilt für jede
clientseitige Verschlüsselung, auch außerhalb von Godot.

## Ausgangslage (Stand 4.9-dev, unverändert)

- Godot kann die PCK (Ressourcen) und GDScript-Dateien mit AES-256 verschlüsseln.
- Der Schlüssel liegt als 32 Byte fest einkompiliert in der ausführbaren Datei
  des Export-Templates (`script_encryption_key`).
- Damit Export (Editor) und Template (Binärdatei) denselben Schlüssel
  verwenden, musste man bisher **selbst** ein Export-Template mit
  `SCRIPT_AES256_ENCRYPTION_KEY` kompilieren.
- GDScript wird standardmäßig als komprimierte Binär-Tokens exportiert;
  Bezeichner/Strings bleiben lesbar (siehe eigenes Thema für Bezeichner-Umbenennung).

## Schritt 1: Ein-Klick-Schlüssel ohne eigenes Template

Datei `core/io/script_encryption_key_markers.h` definiert zwei feste,
16 Byte lange Marker. `core/core_builders.py` legt den (standardmäßig
nullgefüllten) Schlüssel beim Bauen **zusammenhängend** zwischen diesen
Markern ab (`core/object/script_language.h` zeigt jetzt per Zeiger darauf).

Beim Export sucht `EditorExportPlatformPC::_patch_script_encryption_key()`
(Windows, Linux/BSD — gemeinsame Basis in `editor_export_platform_pc.cpp`)
genau diese Byte-Folge in der bereits kopierten, offiziellen Template-Datei
und schreibt dort den projektspezifischen Schlüssel hinein — **ohne** dass
ein eigenes Template gebaut werden muss.

Bedienung: Button "Generate & Protect" neben dem Schlüsselfeld im
Export-Dialog (Reiter "Encryption"). Erzeugt einen zufälligen 256-Bit-Schlüssel
(`CryptoCore::generate_random`), aktiviert "Encrypt Exported PCK" und auf
Windows/Linux zusätzlich die neue Export-Option
`binary_format/auto_protect_script_key` (Standard: **aus**).

Grenzen:
- Nur Windows und Linux/BSD (gemeinsame `EditorExportPlatformPC`-Basis).
  macOS/iOS/Android/Web nutzen andere Export-Pfade und sind noch nicht angebunden.
- Wird der Marker-Block im Template nicht gefunden (älteres Template oder
  bereits mit eigenem Schlüssel kompiliert), wird **nichts** automatisch
  gepatcht; es gibt eine Warnung im Export-Log statt eines stillen Fehlers.
- Mods/DLC, die nach dem Export hinzukommen, werden nicht automatisch mit
  demselben Schlüssel verschlüsselt — das war vorher auch schon so.
- **Noch nicht auf echten Export-Templates getestet.** Dieser Teil braucht
  einen echten Build (Noa3/Godot-Noa erlaubt kein Testen per GitHub CI;
  Test läuft über den PC-Build-Thread).

## Schritt 2: Schlüssel nicht mehr im Klartext ablegen

`res://.godot/export_credentials.cfg` liegt zwar schon außerhalb der
Versionskontrolle, enthielt den Schlüssel bisher aber als 64 Klartext-Hex-
Zeichen. `editor/export/editor_export.cpp` verschlüsselt den gespeicherten
Wert jetzt mit AES-256-CFB und einem zufälligen IV, Schlüssel dafür ist fest
im Editor einkompiliert (`OBFUSCATION_PEPPER`).

**Das ist Verschleierung, keine echte Geheimhaltung**: Der Verschleierungs-
schlüssel steckt im offenen Quellcode dieses Forks und kann von jedem, der
den Code hat, in Sekunden rückgängig gemacht werden. Es verhindert nur das
beiläufige Ablesen des Schlüssels aus der Datei (z. B. bei Screen-Sharing
oder versehentlichem Teilen der Datei), keinen gezielten Angriff.

Alte Presets mit Klartext-Schlüssel werden beim nächsten Speichern
automatisch migriert.

Schritt 1 und 2 wurden in der Cloud auf einem echten Linux-Build von aktuellem
master geprüft (Editor + Export-Template selbst gebaut, Export mit und ohne
Schutz, Export mit auf Null gesetztem Schlüssel schlägt beim Start fehl wie
erwartet). Details und das Build-Rezept stehen in der Projekt-Erinnerung
(`build-schutz-export.md`), nicht in diesem Dokument.

## Schritt 3, Stufe 1: Lokale Namen umbenennen

Neue Export-Option `gdscript/obfuscate_local_names` (Standard: **aus**),
umgesetzt in `modules/gdscript/editor/gdscript_identifier_obfuscator.h/.cpp`
und eingehängt in `GDScriptExportPlugin::_export_file()`
(`modules/gdscript/register_types.cpp`), vor dem Tokenisieren/Schreiben der
Export-Datei — für alle drei Skript-Export-Modi (Text, Binär-Tokens,
komprimierte Binär-Tokens).

Umbenannt werden ausschließlich: lokale Variablen, Funktionsparameter,
`for`-Schleifenvariablen und `match`-Muster-Binds (auch innerhalb von
Lambdas). Mitgliedsvariablen, Funktionen, Klassennamen und lokale Konstanten
bleiben unverändert. Diese Stufe braucht **keine Ausschlussliste**, weil
GDScript keinen String-basierten Zugriff auf lokale Namen kennt (kein
`get()`/`set()`/`call()`-Äquivalent für Lokale) — die Umbenennung kann das
Verhalten also grundsätzlich nicht ändern.

Mechanismus: Das Skript wird ein zweites Mal geparst und analysiert
(`GDScriptParser` + `GDScriptAnalyzer`, dieselben Klassen, die der Compiler
auch sonst benutzt). Jede in Frage kommende Deklaration wird über Godots
eigene, bereits aufgelöste Zeiger identifiziert (derselbe Zeiger, den der
Analyzer selbst benutzt, um eine Verwendung auf ihre Deklaration
zurückzuführen) — nie über den Namenstext. Jede einzelne Fundstelle einer
Deklaration wird danach gegen den tatsächlichen Quelltext geprüft (exakte
Zeichenkette an der vom Parser gemeldeten Position); passt auch nur eine
Fundstelle nicht, wird diese eine Deklaration komplett übersprungen, nie nur
teilweise umbenannt. Funktionen, die mit `@native` markiert sind, werden
nicht angefasst, weil deren Code separat aus der Original-Datei in
native Bibliotheken übersetzt wird. Eine Mapping-Datei
(`<export-dateiname>_locals_mapping.txt`, alter Name → neuer Name → Zeile)
wird geschrieben, um einen Fehlerbericht zurückübersetzen zu können — **nicht**
neben die exportierte Datei (könnte versehentlich mitverschickt oder
mithochgeladen werden), sondern in den eigenen Cache-Ordner des Editors
(`EditorPaths::get_cache_dir()/build_protection_reports/<Projekt>/`, ein
Unterordner je Projekt). Der genaue Pfad steht bei jedem Export in der
Export-Log-Ausgabe.

**Getestet** (siehe unten): eigenes Testskript mit allen Zielarten
(Variablen, Parameter, Schleifen, `match`+`when`-Wächter, Lambdas mit
Capture, Schatten-Namen, einem String-Literal mit demselben Text wie eine
lokale Variable, Mitgliedsvariable mit ähnlichem Namen) sowie das reale
Testprojekt `tests/server_export/project` (typisierte Variablen,
`@onready`, `await`, Physik/Navigation) — Verhalten vor und nach der
Umbenennung über alle drei Skript-Export-Modi hinweg exakt gleich
(`diff` auf der Spielausgabe). Dabei wurde ein echter Fehler gefunden und
behoben: im Text-Export-Modus (`script_export_mode=0`) wurde die Umbenennung
berechnet, aber nie in die exportierte Datei geschrieben (fehlender
`add_file`-Aufruf) — jetzt behoben und erneut geprüft.

## Offene Folgeschritte (laut Empfehlung, noch nicht begonnen)

3. Stufe 2: Umbenennung privater Funktionen (Unterstrich-Methoden) mit
   automatischer und eigener Ausschlussliste, Warnung im Export-Dialog.
   Kommt als eigener PR nach Stufe 1 (siehe oben); braucht mehr Vorsicht,
   weil Methodennamen über `call()`/Szenenverbindungen/Animationsspuren
   erreichbar sein können.
4. Manipulationserkennung der PCK (eigener PR, noch offen).
5. Symbole entfernen / Linker-Optimierung für Rust/C++-Extensions beim Export.

## Testen

Schritte 1, 2 und 3 (Stufe 1) wurden in dieser Cloud-Umgebung mit einem
echten, selbst gebauten Linux-Editor + Export-Template von aktuellem master
geprüft (siehe `build-schutz-export.md` für das genaue Rezept). Vor dem
produktiven Einsatz zusätzlich auf dem PC-Test-Thread sinnvoll:

1. Editor bauen, Export-Dialog öffnen, "Generate & Protect" klicken, exportieren.
2. Exportiertes Spiel mit verschlüsselter PCK tatsächlich starten lassen.
3. Export ohne "Generate & Protect" (alter Weg mit eigenem Template +
   `SCRIPT_AES256_ENCRYPTION_KEY`) weiterhin prüfen — darf nicht kaputtgehen.
4. Export mit `gdscript/obfuscate_local_names` an und aus auf echten
   Projekten, Spielausgabe vergleichen (muss identisch sein); prüfen, dass
   die Mapping-Datei im Cache-Ordner des Editors landet (nicht im
   Export-Ordner) und ihr Pfad im Export-Log steht.
