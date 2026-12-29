# Godot-Noa: Bestehende Godot-Projekte weiter öffnen

Ziel: Ein vorhandenes Godot-4.x-Projekt öffnet und läuft in Godot-Noa wie in Upstream-Godot 4.9.
Das Original des Entwicklers wird dabei nicht verändert, wenn man das nicht ausdrücklich will.

## Kurzfassung

- Godot-Noa ist 4.9-dev (config_version 5). Jedes Projekt, das Upstream 4.9 öffnet, öffnet auch Godot-Noa. Das Dateiformat (`project.godot`, `.tscn`, `.tres`, `.godot/`) ist unverändert.
- Projekte aus Godot 4.0 bis 4.8 laufen über denselben Weg wie in Upstream (Projektmanager fragt nach, optional Upgrade-Werkzeug). Die Kompatibilitätsschicht für alte API-Aufrufe (`deprecated=yes`) bleibt in allen Godot-Noa-Builds an.
- Godot-3.x-Projekte: der Upstream-Konverter (`--convert-3to4`) ist unverändert drin. Er ist Best-Effort und braucht danach Handarbeit.
- Neu in diesem Fork: Beim Öffnen eines älteren Projekts ist **„Back Up Project First“ jetzt vorausgewählt** (es wird eine Kopie geöffnet und umgewandelt, das Original bleibt unberührt), und es gibt **„Check Compatibility“** (siehe unten) sowie `--check-project-compat <Pfad>` für die Kommandozeile.

## Was Upstream schon kann (und wir nicht neu bauen)

| Werkzeug | Wo | Was es tut |
|---|---|---|
| Projektmanager-Abfrage | `editor/project_manager/project_manager.cpp` | erkennt ältere `config_version`, ältere Versions-Features (z. B. `4.5`), Double Precision, C# ohne .NET-Build |
| Backup als Kopie | Checkbox „Back Up Project First“ | dupliziert das Projekt, öffnet/konvertiert die Kopie |
| Project Upgrade Tool | Projekt → Werkzeuge → „Upgrade Project Files…“ oder Checkbox im Dialog | lädt und speichert alle Szenen/Ressourcen neu, UID-Cache neu, Reimport |
| Minor-Migration | `_minor_project_migrate()` | kleine 4.x-Anpassungen (z. B. Layout nach Skalierungsänderung 4.3) |
| 3→4-Konverter | `editor/project_upgrade/project_converter_3_to_4.cpp`, `--convert-3to4`, `--validate-conversion-3to4` | benennt Klassen, Methoden, Signale, Enums, Eingaben von Godot 3 nach 4 um |
| Compat-Einstellungen | `*/compatibility/*` in den Projekteinstellungen | alte Projekte behalten altes Verhalten, neue Projekte bekommen das neue |
| GDExtension-Prüfung | `compatibility_minimum` / `compatibility_maximum`, `misc/scripts/validate_extension_api.sh` | Erweiterungen, die gegen ältere 4.x gebaut sind, laufen weiter |

## Neu: Kompatibilitätsprüfung (nur lesend)

`editor/project_manager/project_compat_check.{h,cpp}`. Ändert nie etwas im Projekt. Sie meldet:

- `config_version` zu neu / zu alt / Godot 3.x, zuletzt benutzte Godot-Version, C# ohne .NET-Build, Double Precision
- fehlende Hauptszene und fehlenden `.godot`-Ordner (erster Start importiert dann alles, das dauert)
- jede `.gdextension`: fehlende Pflichtfelder, `compatibility_minimum` neuer als diese Version, `compatibility_maximum` älter als diese Version, keine Bibliothek für dieses System, Bibliotheksdatei fehlt
- Klassen in `.tscn`/`.tres`, die dieser Build nicht kennt (zum Beispiel weil sie aus einem Build ohne das Modul stammen). Hat das Projekt GDExtensions, ist das nur eine Info, weil deren Klassen im Projektmanager nicht geladen sind.

Ebenfalls gemeldet (nur Info, 2026-12-28): ein C#-Projekt mit anderer `Godot.NET.Sdk`-Version in der `.csproj` im Projektordner (der Editor ändert sie beim Öffnen), Textur-`.import`-Dateien, die beim Öffnen die neue Zeile `export/lower_resolution` bekommen, fehlende Export-Vorlagen für diese Version, wenn das Projekt Export-Voreinstellungen hat, und der Hinweis, ein umgewandeltes Projekt nicht mehr mit der älteren Version zu öffnen. Veraltete API-Aufrufe (zum Beispiel `SpinBox.suffix`) sucht `editor/project_manager/project_deprecation_check.{h,cpp}`: Die Liste kommt aus der Klassenreferenz (`deprecated=` in den Doc-XML, rund 450 Einträge), durchsucht werden `.gd`- und `.cs`-Dateien als Text sowie `.tscn`/`.tres` nach Knotentyp. Es ist ein Hinweis (Info, mit Dateiname und Zeile), keine Typprüfung. Die Regeln im Einzelnen:

- Text in Strings und Kommentaren zählt nie (auch mehrzeilige `"""`-Blöcke und `/* */`).
- **Mit Punkt** (`box.suffix`, `Gadget.OLD_MODE`): Ein Name wird gemeldet, wenn die Datei auch die deklarierende Klasse oder eine davon abgeleitete nennt, auch über die Basisklasse des Skripts. Konstanten nur mit ihrem Klassennamen davor (nur GDScript).
- **Ohne Punkt** (`auto_translate = false`, `NOTIFICATION_MOVED_IN_PARENT`, `set_suffix(...)`, `item_selected.connect(...)`): Der Name wird gegen die Basisklasse des Skripts aufgelöst. Die Basisklasse ist das erste `extends` ohne Einrückung (GDScript) bzw. `class X : Basis` (C#), auch über eine Kette eigener Klassen (`class_name` oder Pfad, bis zu 16 Stufen), bis eine Engine-Klasse erreicht ist. Ein Name zählt nur, wenn diese Klasse von der deklarierenden abgeleitet ist. Namen, die das Skript selbst deklariert (`var`, `const`, `func`, `signal`, `enum`, `class`, `for`, Funktionsparameter; in C# ein Typ davor), gelten als eigene und werden nicht gemeldet. Innere Klassen (`class X extends Y:`) werden nicht aufgelöst.
- **Text-Szenen:** nach Knotentyp, auch über Elternklassen.

**Grenzen (werden nicht gefunden):** ein Aufruf auf einem Objekt, dessen Klasse die Datei nie nennt, zum Beispiel `get_viewport().push_unhandled_input(...)` oder `$Foo.bar` ohne Typangabe (die Suche rät keine Typen), eine Basisklasse, die nur über `extends` auf einen Pfad in einem anderen Projekt führt, und Konstanten in C#. Bei C# meldet der Compiler zusätzlich CS0618.

Als Warnung gemeldet: C#-Dateien, die `using Godot;` und `System.Threading.Tasks` (ausdrücklich oder über `ImplicitUsings`) haben und `Parallel.` ohne Namensraum schreiben. Dieser Build hat eine eigene Klasse `Godot.Parallel` (Modul `parallel`), der Compiler meldet dann CS0104 (mehrdeutig). Umgehung: `global using Parallel = System.Threading.Tasks.Parallel;` in einer Datei oder der volle Name. Die Prüfung steht in `ProjectCompatCheck::_check_csharp_parallel`.

Wurde eine Klasse in Godot 4 umbenannt (Tabelle des 3→4-Konverters), steht der neue Name in der Meldung, z. B. „`AudioStreamRandomPitch` … neuer Name `AudioStreamRandomizer`“. Klassen ohne Nachfolger (z. B. `FontData` aus frühen 4.0-Vorabversionen) bekommen nur die Meldung „nicht vorhanden“.

Aufruf im Projektmanager: Projekt wählen → Öffnen → im Dialog „Check Compatibility“ (erscheint, wenn das Projekt umgewandelt oder aktualisiert werden müsste).
Aufruf auf der Kommandozeile (Exit-Code 1 bei Fehlern, sonst 0):

```bash
bin/godot.linuxbsd.editor.x86_64 --headless --check-project-compat /pfad/zum/projekt
```

## GDExtension-API-Prüfung (`validate_extension_api.sh`) richtig laufen lassen

`misc/scripts/validate_extension_api.sh bin/<editor>` vergleicht die API des Builds mit den Referenzdateien von 4.0 bis 4.8. Das Ergebnis taugt nur mit einem Build, der so konfiguriert ist wie der von Upstream-CI:

```bash
scons platform=linuxbsd target=editor dev_mode=yes module_text_server_fb_enabled=yes
```

- **Alle Standard-Module müssen drin sein.** Fehlt ein Modul (z. B. durch `modules_enabled_by_default=no` oder ein Slim-Build), meldet das Skript für jede seiner Klassen „API was removed: classes/…“. Bei einem Testbuild mit nur 8 Modulen waren das über 2000 Zeilen, dazu `Performance.MONITOR_MAX` „60 → 59“, weil Monitore der fehlenden Module fehlen.
- **`TextServerFallback`:** In Upstream 4.9-dev ist `module_text_server_fb` standardmäßig **aus** (`modules/text_server_fb/config.py`, `is_enabled()` gibt `False` zurück). Upstream-CI schaltet es deshalb in `.github/workflows/linux_builds.yml` ausdrücklich mit `module_text_server_fb_enabled=yes` ein. Ohne dieses Flag kommt „API was removed: classes/TextServerFallback“ für 4.7 und 4.8. Das liegt nicht am Fork.
- **Der Fork entfernt keine API:** Der Vergleich Upstream-Stand beim Fork-Start gegen `master` zeigt keine entfernten Bindings (`D_METHOD`, `ADD_PROPERTY`, `ADD_SIGNAL`, `BIND_ENUM_CONSTANT`, …) außerhalb der eigenen Module. Änderungen an der API sind nur Zusätze (neue Klassen wie `Timeline`, `BBMeshInstance`, `NodeTags`).
- Fehler für 4.0 bis 4.6, die nicht „API was removed“ lauten, sind mit einem vollständigen Build noch nicht nachgeprüft. Wenn nach einem Lauf mit den obigen Flags noch Zeilen übrig sind, die Ausgabe ablegen und mit einem Upstream-Build gleicher Konfiguration vergleichen, erst dann dem Fork zuschreiben.

## Was die Fork-Änderungen an normalen Projekten ändern

Stand der offenen PRs (2026-12-25). Alles ist additiv; ein normales 4.x-Projekt bleibt unverändert, solange es die neuen Dinge nicht benutzt.

| PR | Berührt Projektdaten? |
|---|---|
| Unity-Werkzeuge: Components, Tags, Layer-Matrix, Error Pause, Prefab-Werkzeuge (#9, #10, #14, #16, #18, #22) | Neue Klassen/Editor-Helfer in `modules/unity_api`. Tags liegen als Gruppe `tag:<name>`, Layer-Matrix als zusätzliche Projekteinstellung. Beides versteht auch Upstream (Gruppen) bzw. ignoriert es (unbekannte Einstellung bleibt in `project.godot` stehen). |
| Timeline (#21), BBMesh (#6) | Neue Klassen (`Timeline`, `BBMeshInstance`, …). Ein Projekt ohne diese Knoten ist unberührt. Szenen, die sie enthalten, lädt Upstream-Godot nicht vollständig. |
| GDExtensions pro Projekt abschalten (#20) | Neue Einstellung `gdextension/disabled_extensions`. Standard: leer, also alles wie vorher. |
| Export-Schlüssel (#17), Slim-Export (#5, #13) | Nur Export; Slim-Templates entfernen nichts, was das Projekt braucht (Erkennung über das Projekt), `deprecated` bleibt an. |
| Editor-Look, Layout, Inspector (#3, #11) | Nur Editor, keine Projektdaten. |
| Unity-Import (#7) | Eigener Weg „Unity-Projekt importieren“, ändert Godot-Projekte nicht. |
| Community-Fixes (#12) | Bugfixes im Engine-Code, kein Formatwechsel. |

### Sichtbare Änderung: eigene Himmels-Shader mit `HALF_RES_COLOR` / `QUARTER_RES_COLOR` (PR 121)

Das ist die eine Fork-Änderung, die ein bestehendes Projekt anders aussehen lassen kann. Ein eigener Himmels-Shader (`shader_type sky`) mit `render_mode use_half_res_pass` oder `use_quarter_res_pass`, der `HALF_RES_COLOR` oder `QUARTER_RES_COLOR` liest, bekam bisher den Helligkeitsfaktor des Environments (`Environment.background_energy_multiplier`) doppelt: einmal beim Schreiben des Puffers und noch einmal beim Zusammensetzen. Außerdem wurde die Alpha des Puffers durch den Belichtungsfaktor der Kamera geteilt. Beides ist in `sky.glsl` behoben (nur die Farbe wird zurückgerechnet, die Alpha bleibt wie geschrieben).

Wer wirkt betroffen: nur Projekte, die einen solchen Himmels-Shader selbst geschrieben haben **und** `background_energy_multiplier` ≠ 1 oder Kamera-Belichtung (Auto-Exposure, physikalische Kamera) benutzen. Bei Energie 1 und ohne Belichtung ändert sich nichts. Die eingebauten Himmel (Procedural, Physical, Panorama, `AtmosphereSkyMaterial` ohne Wolken) benutzen die Puffer nicht. Wolken des Fork-Himmels benutzen sie (siehe `CLOUDS.md`).

Wenn ein solcher Himmel nach dem Wechsel dunkler (Energie > 1) oder heller (Energie < 1) wirkt als vorher: vorher war er falsch skaliert (um Energie² statt Energie). Wer das alte Aussehen braucht, rechnet im Shader die Farbe aus `HALF_RES_COLOR` mit dem alten Faktor selbst um oder stellt die Energie entsprechend ein.

## Hin und zurück (Godot-Noa → Upstream)

Ein Projekt, das nur Standard-Knoten benutzt, lässt sich jederzeit wieder mit Upstream 4.9 öffnen. Benutzt es Fork-Klassen (z. B. `Timeline`, `BBMeshInstance`), fehlen diese in Upstream: die Knoten werden dort nicht geladen. Das ist gewollt und ändert die Dateien nicht von allein; wer zurück will, sollte vorher keine Fork-Knoten in den Szenen haben. `--check-project-compat` in Upstream gibt es nicht; in Godot-Noa zeigt die Prüfung nur, was **dieser** Build nicht kennt.

## Regeln für alle Änderungen am Fork (damit alte Projekte nicht brechen)

1. **Neue Standardwerte gelten nur für neue Projekte.** Wer ein Einstellungsdefault ändert (Grafik, Physik, Eingabe, …), setzt es beim Anlegen eines neuen Projekts bzw. in der Vorlage, nicht über `GLOBAL_DEF`. Ändert es das Verhalten für Bestandsprojekte, braucht es eine `compatibility/`-Einstellung, die für alte Projekte das alte Verhalten behält.
2. **Neue Daten additiv.** Neue Eigenschaften und Einstellungen haben einen Standardwert, der dem bisherigen Verhalten entspricht. Nichts umbenennen, was Upstream schon so heißt.
3. **Keine API entfernen oder ändern.** Erweiterungen gegen 4.0–4.8 müssen weiter laufen: `misc/scripts/validate_extension_api.sh bin/<editor>` prüft das gegen die Referenzdateien von `godot-headers` (Netzwerk nötig, kein GitHub-CI).
4. **`deprecated=yes` in jedem Release-Build und in Slim-Templates**, sonst brechen Skripte, die alte 4.x-Aufrufe benutzen.
5. **Neue Dateiformate nur, wenn Upstream-Formate nicht reichen**, und dann mit Versionsfeld.

## Grenzen

- Godot 3.x → 4.x bleibt Best-Effort. Wir pflegen die Umbenennungstabellen nicht selbst, sondern übernehmen Upstream-Änderungen am Konverter.
- Godot 2.x und Projekte aus Versionen **neuer** als dieser Build (`config_version` > 5) öffnen nicht; die Prüfung sagt das vorher.
- C#-Projekte brauchen einen Build mit .NET-Unterstützung.
- Binäre GDExtensions, die nicht für diese Plattform gebaut sind, laufen nicht. Die Prüfung meldet das vorher.
- Andere Engines (Unity, RPG Maker) sind eigene Importer in eigenen Threads, nicht Teil dieser Datei.
