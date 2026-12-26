# Server-Export: klein und ohne Grafik

Ein Spiel, das Spieler selbst hosten sollen, braucht weder Bilder noch Töne noch ein Fenster. Es gibt zwei Hebel: weniger **Inhalte** im Paket (`.pck`) und ein **Programm** (die Exportvorlage) ohne Renderer, Fenstersystem und Soundtreiber. Beides ändert nie die Projektdateien.

## Inhalte (Export-Modus „Export as dedicated server“)

Godot ersetzt in diesem Modus Texturen, Materialien und Meshes durch Platzhalter (`PlaceholderTexture2D` und so weiter, mit der Größe beziehungsweise dem Umriss des Originals). Godot-Noa ergänzt:

- **Töne** (WAV, Ogg, MP3, QOA) werden durch einen kurzen stillen Ton mit der gleichen Länge ersetzt, damit Code, der `get_length()` abwartet, weiterläuft. **Schriften** (`FontFile`) werden leer.
- **Daten, die Skripte lesen:** Skripte (`.gd`, `.cs`) werden vor dem Export durchsucht. Liest ein Skript Bilder als Daten (`get_image()`, `Image.load...`) und nennt es die Datei mit Pfad (`"res://heightmap.png"`), bleibt diese Datei erhalten. Dasselbe gilt für Meshes, die ein Skript in Daten verwandelt (`create_trimesh_shape()`, `create_convex_shape()`, `surface_get_arrays()`, `MeshDataTool` ...). Ohne Pfad im Skript (die Textur kommt aus einer Szene oder einer exportierten Variablen) kann der Export die Datei nicht finden: es gibt eine **Warnung** mit dem Namen des Skripts, und die Datei wird im Export-Dialog von Hand auf „Keep“ gestellt (so bleibt sie, auch ein ganzer Ordner).
- **Navigation:** Backt ein Skript zur Laufzeit ein Navigations-Mesh aus Meshes (`parse_source_geometry_data`, `bake_navigation_mesh`), gibt es ebenfalls eine Warnung, denn Platzhalter-Meshes haben keine Dreiecke. Im Editor gebackene Navigationsdaten bleiben.
- **Bericht** nach dem Export (Ausgabe und Datei `<Exportname>.server-report.txt`): was ersetzt wurde (Anzahl und Größe vorher), was erhalten blieb und warum, Warnungen. Die Größen im Bericht sind die Originale; ein Platzhalter kostet einige hundert Bytes bis wenige KB.

Bleibt in jedem Fall: Kollisionsformen, Navigationsdaten, Animationen, Szenen, Skripte.

Der Server-Modus ändert nichts an normalen Exporten: ohne den Modus passiert nichts davon.

## Programm (schlanke Server-Vorlage)

Mit „Godot Noa > Slim Template“ im Export-Preset (siehe `SLIM_EXPORT.md`) baut der Editor eine Vorlage nur aus dem, was das Projekt braucht. Ist das Preset ein Dedicated-Server-Preset, kommen dazu weg: Fenstersystem (X11, Wayland), Grafik-Schnittstellen (Vulkan, D3D12, Metal, OpenGL), beide Renderer, Raytracing, Soundtreiber (ALSA, PulseAudio), AccessKit und SDL. Das Modul `server_runtime` bleibt drin, auch wenn kein Skript es nennt. Von Hand:

    python3 tools/godot-noa/build_slim_template.py --editor bin/godot.linuxbsd.editor.x86_64 \
        --project /pfad/zum/Spiel --platform linuxbsd --server

Die Vorlage läuft nur ohne Fenster; ein Export mit dem Feature `dedicated_server` startet ohnehin ohne Grafik und ohne Ton (`--headless` ist nicht nötig). Auf einem Server ohne Grafikbibliotheken (kein X11, kein Vulkan) startet so ein Programm trotzdem.

## Beispieldateien

Bei einem Export als Dedicated Server schreibt der Export neben das Programm (Option „Godot Noa > Server Example Files“, an): `server.cfg` (Einstellungen für `ServerRuntime`), `start-server.sh` (Windows: `start-server.bat`), eine systemd-Datei `<name>.service` und ein `Dockerfile`. Vorhandene Dateien werden nie überschrieben. Es gibt keine Server-Uploads und keine Konten; die Dateien sind Vorlagen zum Anpassen (Benutzer, Pfade, Port). Die systemd-Datei und das Dockerfile geben `SIGTERM` weiter, sodass das Spiel vor dem Beenden speichern kann (siehe `SERVER_RUNTIME.md`).

## Messen

Messwerte stehen unten in „Gemessen“. Selbst nachprüfen: `tests/server_export/run_test.sh <Editor> [<normale Vorlage> <Server-Vorlage>]` exportiert ein Beispielspiel (Texturen, Ton, Mesh, Kollisionsform, Ray-Cast, Navigation) normal und als Server und prüft Größe, Bericht und gleiche Ergebnisse. Mit beiden Vorlagen läuft das Spiel auf beiden und vergleicht Physik, Ray-Cast, Navigation, Höhenkarte, Mesh-Größe und Tonlänge.

## Gemessen

Beispielspiel `tests/server_export` (drei Texturen 1024², 5 s Ton, Kugel-Mesh mit 300×150 Segmenten, Trimesh-Kollisionsform, Navigation, RigidBody, Ray-Cast), Linux, Cloud-VM mit 4 Kernen:

| | normaler Export | Server-Export |
| --- | --- | --- |
| Paket (`.pck`) | 12,9 MB | 3,3 MB (davon 3,26 MB die Kollisionsform, die bleibt) |
| Programm (Vorlage) | 55,2 MB | 38,3 MB |
| Arbeitsspeicher im Betrieb (Spitze) | 111,8 MB | 76,7 MB |
| Start bis Ende der 2 s Simulation | 2,28 s | 2,35 s |

Ergebnisse im Spiel, auf beiden gemessen: Höhenkarte (vom Skript gelesen), Mesh-Größe, Tonlänge (5,0 s), Navigationspfad (2 Punkte, gleiches Ziel), Endhöhe des fallenden RigidBody (0,163) und Ray-Cast-Treffer sind **gleich**. Die Programmgrößen sind ehrlich zu lesen: beide Vorlagen sind ohne X11, Wayland und Vulkan/OpenGL gebaut (die Cloud-VM hat keine Entwicklungsdateien dafür), die 17 MB kommen aus dem Weglassen nicht benutzter Klassen und Module (2D-Physik, 2D-Navigation, XR, Renderer-Code und anderes). Gegen eine Standardvorlage mit Fenstersystem und Grafik-Schnittstellen ist die Ersparnis größer; das wurde hier nicht gemessen. Auch die Startzeit hängt vom Inhalt ab; hier ist sie gleich.

Beim Bau fielen zwei Fehler auf, die schlanke Vorlagen ohne `RenderingDevice` trafen und behoben sind: `modules/post_process` übersetzte nicht, und `servers/rendering/renderer_viewport.cpp` rief `RenderingDevice` ohne Schutz auf (Linkfehler). Außerdem muss die Server-Vorlage die Platzhalter-Klassen behalten (`PlaceholderMaterial` und andere), die nur der Export erzeugt; die Projektsuche sieht sie nicht.

## Grenzen

- Die Suche nach Datenzugriffen liest nur Quelltext. Zugriffe, die ein Pfad aus Teilen zusammensetzt oder die über mehrere Skripte laufen, findet sie nicht (dann die Warnung oder „Keep“).
- Eine Szene, die nur ein sichtbares Mesh hat und eine Kollisionsform daraus beim Start baut (`MeshInstance3D.create_trimesh_collision()`), wird nicht gefunden, wenn der Aufruf in einem Skript steht, das das Mesh nicht mit Pfad nennt: Warnung.
- Windows, macOS und Android sind nicht gemessen. Die Vorlage für Server auf anderen Plattformen entsteht auf diesem Weg, wurde aber nur für Linux gebaut.

## Nur für den Server: der Ordner `server_only`

Alles in einem Ordner mit dem Namen `server_only` (an beliebiger Stelle unter `res://`, auch mehrere) ist nur im Server-Export. Ein normaler Export für Spieler lässt den Ordner samt Inhalt weg; Bilder, Skripte und Szenen darin kommen nicht in das Spielerpaket (kleiner, und niemand findet dort Serverlogik). Der Export als Dedicated Server enthält ihn.

Verweist anderer Code auf den Ordner, bricht das beim Spieler zur Laufzeit. Deshalb prüft der Export (nur für Spieler-Exporte) vorher und meldet jeden Fund als **Fehler** in der Export-Meldungsliste:

- ein Skript, eine Szene, eine Ressource oder ein Shader außerhalb des Ordners nennt einen Pfad in den Ordner (`res://game/server_only/...`),
- ein Skript außerhalb nutzt eine `class_name` aus einem Skript im Ordner,
- `project.godot` verweist hinein (zum Beispiel ein Autoload).

Server-Code, der Nur-Server-Teile laden will, prüft `OS.has_feature("dedicated_server")` und benutzt dann den Pfad aus einem Skript innerhalb des Ordners. Nicht erkannt werden Pfade, die zur Laufzeit zusammengesetzt werden. Projektdateien werden nie geändert, der Ordner bleibt im Projekt.
