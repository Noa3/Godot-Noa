# Prozedurale Texturen (Paket `noa_textures`)

Ziel: Entwickler bauen Texturen als Graph (wie in Substance Designer oder Material Maker) und liefern im Spiel
nur das **Rezept** aus. Die Texturen entstehen beim Laden auf dem Rechner des Spielers. Das macht Spiele sehr klein
(Zahlen unten). Das Paket ist optional: Ohne es ist nichts davon im Editor oder im Spiel.

Ort im Repository: `packages/procedural-textures/` (ein Godot-Projekt, das zugleich das Test-Projekt ist; das
Plug-in liegt in `addons/noa_textures`). Installieren: den Ordner `addons/noa_textures` ins Projekt kopieren und
das Plug-in aktivieren (es trägt die Autoloads ein).

## Entscheidung: Material Maker als Grundlage, nicht der VisualShader

Geprüft am Code von Material Maker (MIT, Stand 2026-12-24) und am VisualShader dieses Forks:

| | VisualShader | Material Maker |
|---|---|---|
| Datenfluss | Wert-Fluss: jeder Knoten bekommt fertige Zwischenwerte | **Funktions-Eingänge**: ein Knoten bekommt seinen Eingang als Funktion `in(uv)` und darf ihn an beliebigen Stellen neu auswerten |
| Blur, Warp, Tiler, Kantenabnutzung | geht nicht ohne Puffer | geht direkt, auflösungsfrei, ohne Zwischentextur |
| Mehrere Durchgänge (Distanz, Mehrfach-Blur) | kein Konzept | Puffer-Knoten und Iterations-Puffer, eigene Compute-Läufe |
| Ausgabe | ein Shader pro Modus | mehrere Kanäle (Albedo, ORM, Normal, Höhe, Emission, ...) aus einem Graph |
| Bestand | im Fork | 385 fertige Knoten und Beispielgraphen der Community (`.ptex`) |

Der VisualShader müsste dafür im Kern umgebaut werden (neue Port-Art, Code je Knoten als Funktion). Das kollidiert
mit dem Editor-Thread und bringt nichts, was Material Maker nicht schon hat. Darum: Datenmodell und Erzeugung aus
Material Maker (Lizenz MIT, Hinweis bleibt), die Oberfläche später auf den allgemeinen Klassen des Graph-Editors
(`ShaderGraphBlackboard`, `ShaderGraphInspector`, schwebende Felder), damit beides wie ein Editor wirkt.
Vorhandene `.ptex`-Dateien aus Material Maker laufen unverändert.

## Aufbau

```
packages/procedural-textures/addons/noa_textures/
  plugin.gd, plugin.cfg   Editor: Autoloads, Export-Filter, Inspector-Knöpfe (nur im Editor)
  editor/                 Export-Plugin, Inspector-Plugin, Minifier (nicht im Spiel)
  runtime/                TextureGraph (Resource), TextureGraphs (Autoload, Warteschlange), Cache, Ergebnis
  engine/ types/ parser/  Material-Maker-Erzeugung (gekürzt, siehe CHANGES-FROM-MATERIAL-MAKER.md)
  nodes/                  385 Knoten (.mmg); im Export nur die benutzten
  examples/               14 Beispielgraphen (Ziegel, Holz, Lava, Marmor, Fels, Erde, Pflaster, Rinde, Sand, ...)
```

## Drei Wege, vom Entwickler pro Graph gewählt

1. **Beim Export backen** (`TextureGraph.bake_to_files(prefix)` oder der Knopf „Bake to files“ im Inspector):
   schreibt normale Bilddateien (`_albedo.png`, `_orm.png`, `_normal.png`, `_height.exr`, ...). Der Editor
   importiert sie wie jede Textur (VRAM-Kompression, Mipmaps). Mit `baked_folder` am Graph lädt das Spiel diese
   Dateien statt zu erzeugen; Rezept, Knoten und Erzeuger kommen dann nicht in den Export. Der einzige Weg für den
   Compatibility-Renderer und Web.
2. **Beim Spielstart erzeugen**: `var result := await graph.generate()` (etwa im Ladebildschirm, vor oder zusammen
   mit dem Shader-Warm-up). `result.create_material()` oder `result.apply_to(material)` füllt ein
   `StandardMaterial3D`; die einzelnen Texturen stehen in `result.textures["albedo"|"orm"|"emission"|"normal"|"height"|"sss"]`.
3. **Im Spiel nachladen** über die Warteschlange: `var r := TextureGraphs.request(graph, priority)`;
   `await r.wait()` oder `r.completed`. Höhere Priorität zuerst, `r.cancel()` bricht ab, solange es nicht läuft,
   `TextureGraphs.paused = true` hält die Schlange an (Cutscenes). Die GPU-Arbeit läuft auf einem eigenen
   RenderingDevice in einem eigenen Thread, Mipmaps und Formatumwandlung im Worker-Thread-Pool. Der Hauptthread
   erzeugt nur die fertigen `ImageTexture` (ein Ergebnis pro Bild). Ein laufender Durchgang lässt sich auf der GPU
   nicht mehr abbrechen, sein Ergebnis wird dann verworfen.

Dazu kommt ein **Cache** unter `user://noa_texture_cache/` (Rezept, Größe, Seed und Parameter bestimmen den
Schlüssel): der zweite Start braucht 2 ms statt Sekunden (Test: 4191 ms, danach 2 ms). 16-Bit-Höhe und Mipmaps
bleiben darin erhalten.

## Qualität

- Zwischenstufen sind 16 Bit Gleitkomma (RGBA16F); Höhe bleibt als 16-Bit-Textur (R16F), Albedo, ORM, Normal und
  Emission werden zum Schluss 8 Bit. Backen schreibt Höhe als EXR (16 Bit).
- Normal: Ausgabe des Material-Knotens in Godots Ausrichtung; Mipmaps der Normal-Karte werden normalisiert.
- ORM (Occlusion, Roughness, Metallic in einer Textur) spart zwei Texturen je Material; `apply_to` stellt die
  Kanäle am `StandardMaterial3D` ein.
- Nahtlos: Albedo und Normal beider Richtungen jedes Beispiels; der Schritt über den Rand darf nicht größer sein als
  das 1,5-fache der größten Schritte im Bild (und mindestens 0,012 über drei Kanäle), siehe `tests/run_tests.gd`
  `tiling`. Die erste Messung (nur 3 Spalten, nur Albedo) meldete bei `tiles` einen Fehlalarm (Randlinie, ein Pixel
  Versatz); bei `wooden_floor` lag eine Brettfuge genau auf dem Rand, das Beispiel ist jetzt verschoben.
- Mipmaps: Standard an.

## Zahlen (lavapipe in der Cloud-Sandbox, ohne GPU; auf Noas PC wird es deutlich schneller sein, das ist ungemessen)

Zehn Beispiel-Materialien bei 1024 × 1024, jeweils alle Kanäle:

| | Größe |
|---|---|
| Rezepte (JSON, roh) | 95 KB (4 bis 35 KB je Material) |
| Dieselben Texturen als PNG/EXR | 28,5 MB |
| Dieselben Texturen als importierte, VRAM-komprimierte Texturen (BPTC/S3TC, mit Mipmaps) | **27,0 MB** |

Das Spiel liefert also rund 0,35 % davon aus. Dazu kommt einmalig der Erzeuger: Quelltext von Engine und Laufzeit
433 KB (zstd etwa 67 KB), und je Rezept die benutzten Knoten (nach dem Verkleinern im Export 15 bis 57 KB,
zstd 4 bis 11 KB). Beispiel Ziegel: Rezept 16 KB + 11 Knoten gegenüber 3,4 MB Texturen.

Erzeugungszeit (lavapipe, CPU-Emulation einer GPU, 1024², alle Kanäle): Ziegel 4,4 s, Stein 1,9 s, Holz 2,2 s,
Lava 3,0 s, Marmor 8,6 s. Das sagt nur etwas über die Größenordnung; eine echte GPU rechnet diese Läufe in
Millisekunden bis wenigen Zehntel-Sekunden (Messung auf dem PC steht aus).

Startkosten eines Spiels, das das Paket enthält, aber beim Start keine Textur erzeugt: Thread, Renderinggerät,
Knotenbibliothek und Generator-Skripte laden erst bei der ersten Anfrage. Die sieben Autoload-Skripte selbst kosten
trotzdem Startzeit: gemessen auf der langsamen Cloud-Maschine (Quelltext, kein Export) 0,65 s ohne Paket und etwa
0,85 s mit Paket (Schwankung ±50 ms, im Export sind die Skripte vorübersetzt, daher dort weniger; nicht gemessen).
Wer ausschließlich gebackene Dateien lädt, schaltet das Plug-in vor dem Export ab (dann verschwinden die Autoloads) und
hat keine Startkosten.

## Vorhandene Normal Maps und Bilder des Projekts als Eingang

Der Knoten **Texture Input** liest ein Bild aus dem Projekt (Normal Map, Höhenkarte, Farbe, Maske) in den Graphen.
Er liest die Quelldatei, nicht die importierte Textur, damit die Import-Kompression (VRAM) das Bild nicht verändert.
Beliebige Größe, auch eine andere als der Graph.

- **Art** (`kind`): 0 Farbe/Daten, 1 Normal Map OpenGL (Godot, Y+), 2 Normal Map DirectX (grün gespiegelt, Unity/Unreal).
  Zweikanalige Normal Maps (blau fehlt) erkennt der Knoten und baut Z neu. Passt der Dateiname nicht zur Art
  (`_dx` gelesen als OpenGL und umgekehrt), zeigt `get_hint()` einen Hinweis; die Art wird nie heimlich geändert.
- **Intern** nutzt Material Maker für Normal Maps (1−r, g, 1−b) einer OpenGL-Karte, die flache Normale ist
  `(0.5, 0.5, 0.0)`. Texture Input und der Material-Ausgang rechnen das hin und zurück (Test: Hin- und
  Rückweg ist bis 0,003 identisch, DirectX ebenso).
- **Normal → Normal**: `normal_strength` (Stärke, danach normalisiert), `normal_rotate` (dreht mit dem Bild, Test:
  gleich wie die Höhe vorher drehen), `normal_blend2` (Detail-Normal darüber, reoriented normal mapping; flache
  Ebene oder Deckkraft 0 ändert nichts, getestet), `normal_map_convert` (OpenGL ↔ DirectX).
  Kachelbar machen: die Knoten „Make Tileable“ aus der Bibliothek, dann Normal Map neu bilden.
- **Normal → anderes**: `normal2height` (Höhe aus der Normal Map, vorhanden; Test: Korrelation 1,00 mit der
  Ursprungshöhe auf glattem Rauschen. Es ist eine Schätzung, weil die Normal Map nur die Steigung kennt; bei
  harten Kanten und nicht kachelnden Bildern ungenauer), `normal_curvature` (Krümmung, getrennt Kanten und
  Mulden; Test: Korrelation 0,99 mit der negativen Laplace der Höhe), `normal_to_ao` (Verdeckung über die
  Höhe), `normal_roughness` (Rauheit aus feinem Detail). Aus Höhe oder Farbe eine Normal Map: `normal_map` (vorhanden).
- Beispiel `normal_worn`: eigene Normal Map hinein, abgenutzte Farbe über Metall heraus (Kanten blank, Schmutz in den Mulden).
- **Export**: Wird ein Graph beim Start oder im Spiel erzeugt, gehören seine Eingangsbilder ins Spiel; das Export-Plugin
  legt sie unverändert dazu und zählt sie in der Größenzeile mit. Nutzt ein Spiel das Bild sonst nirgends, liegt es
  zusätzlich als importierte Textur im Paket (Godot importiert jedes Bild); dann in der Import-Einstellung des Bildes
  „Keep File (exported as is)“ wählen, um die doppelte Größe zu sparen. Gebackene Graphen bringen nur die Ergebnisse mit.
  Der Zwischenspeicher-Schlüssel enthält die Eingangsbilder (SHA-256): ein geändertes Bild gibt ein neues Ergebnis.
  Der Export selbst ist in der Cloud nicht geprüft (keine Export-Vorlagen); der Editor lädt das Plugin ohne Fehler.

## Export

Das Export-Plugin nimmt nur auf, was die `TextureGraph`-Ressourcen des Projekts brauchen: die Rezepte (verkleinert),
die Knoten-Dateien, die sie direkt oder über andere Knoten benutzen, ohne die Export-Vorlagen des Material-Knotens.
Beispiele, Editor-Skripte und alle anderen Knoten bleiben draußen. Graphen mit `baked_folder` und vorhandenen
Dateien bringen nichts davon mit. Die verkleinerten Dateien erzeugen Bild für Bild dasselbe Ergebnis (Test `minified`).
Ein „fertiger Shader statt Erzeuger“ (Rezept im Editor zu GLSL-Passes übersetzen, im Spiel nur den Shader laufen
lassen) ist die nächste Stufe, siehe unten.

## Lizenz

- Material Maker: MIT, Copyright 2018-present Rodolphe Suescun and contributors. Die Datei
  `addons/noa_textures/LICENSE-MATERIAL-MAKER.md` muss mit ausgeliefert werden; `COPYRIGHT.txt` führt die Dateien.
- Knotenbibliothek geprüft (zweite, genauere Suche nach Shadertoy, Quilez, Copyright, License, Links in allen
  Knoten, Beispielen und `shader_functions.tres`; die erste Fassung dieser Doku behauptete fälschlich, es gebe
  keine Hinweise). Ergebnis:
  - **Mit eigener Lizenzzeile, MIT oder BSD-2, bleiben** (23 Knoten: Quilez, Hoskins, Gunnell, fiveko, Morrone);
    ihre Hinweise stehen in den Knoten und in `THIRD-PARTY-NOTICES.md`, die mit ausgeliefert werden muss.
  - **Entfernt** (11 Knoten): `skewed_bricks` (CC BY-SA 3.0, Share-Alike) und `skewed_uneven_bricks` (bindet ihn ein), `shard_fbm`, `voronoi_triangle`, `runes`,
    `scratches`, `scratches2`, `splines`, `sdf3d_fbm`, `sdf3d_fbm2`, `hbao` (Quelle genannt, keine Lizenz).
  - Alle übrigen Knoten tragen keinen Fremdhinweis; für sie gilt Material Makers MIT-Erklärung. Das ist keine
    Zusicherung, dass jede Funktion neu erfunden wurde: viele SDF-Formeln folgen öffentlich bekannten Entwürfen
    (z. B. Quilez' Distanzfunktionen), Rauschfunktionen und `rgb2hsv`/`hsv2rgb` stehen in vielen Projekten.
    Jurist:in fragen, wenn das für ein Produkt wichtig ist.
- Bilder: keine Texturen von Material Makers Website, keine Bild-Knoten mit eingebetteten Bildern in den Beispielen
  (geprüft). Nichts von Substance, nichts von Unity oder Unreal.

## Graph-Editor (Hauptansicht „Textures“)

Das Paket bringt einen eigenen Editor für `.ptex`-Graphen (EditorPlugin `noa_textures`, Hauptansicht „Textures“, ein
`GraphEdit` des Pakets, keine Änderung an der Engine). Er arbeitet auf demselben Graphen, den der Generator im Spiel
benutzt: was im Editor zu sehen ist, erzeugt das Spiel.

- **Knoten** mit kleiner Vorschau je Knoten (64/128/256 px), Drähte nach Port-Typ gefärbt, Knoten ziehen, löschen
  (Entf), „Arrange“ ordnet in Spalten von den Quellen zum Material (wird beim Öffnen automatisch einmal angewendet,
  wenn sich Knoten überdecken, z. B. bei Rezepten aus Material Maker), die Ansicht passt sich beim Öffnen ein.
- **Suche**: Leertaste, „Add Node“ oder einen Draht in leeren Raum ziehen. 297 Einträge mit Kategorien und
  Material-Maker-Aliasen (`tools/build_catalog.py` baut den Katalog aus Material Makers Knotenliste, MIT, plus die
  Knoten dieses Pakets). Ältere Knotenversionen (z. B. `blend`, `bricks`) laden noch, werden aber nicht angeboten.
- **Parameter** des gewählten Knotens im Inspector: Zahlen, Auswahl, Größe, Schalter, Farbe, Verlauf, Kurve, Text, und
  für Texture Input die Bilddatei. Polygone, Splines und Pixel-Editoren lassen sich noch nicht bearbeiten.
- **Material-Knoten** („Material (output)“) ist der Ausgang; mehrere Ausgänge (Albedo, ORM, Normal, Höhe ...) laufen
  über seine Eingänge.
- Vorschauen laufen über die Hintergrund-Warteschlange des Generators, der Editor wird nicht blockiert; wer schneller
  tippt, als gerendert wird, bricht die laufende Vorschau ab und startet sie neu.
- **Gemeinsame Klassen**: Hat der Editor `GraphFloatingPanel`, `GraphInspector`, `GraphBlackboard` und `GraphSearchPopup`
  (Fork, Modul `visual_shader`), schweben Inspector und Knotenliste wie im Shader-Graph-Editor über dem Graphen
  (Lage wird im Projekt gemerkt), und die Suche ist dasselbe Fenster. Ohne sie benutzt das Paket den normalen
  `EditorInspector`, ein einfaches Suchfenster und ein geteiltes Fenster; alles funktioniert gleich.
- **Test ohne Bedienung**: `NOA_TEXTURES_SELFTEST="edit|<bild.png>"` startet den Editor, baut einen Graphen über die
  Funktionen des Editors (Knoten anlegen, verbinden, Parameter setzen, Bilddatei wählen), speichert, öffnet neu,
  prüft die Suche und macht ein Bild. `NOA_TEXTURES_SELFTEST="<rezept.ptex>|<bild.png>"` öffnet ein Rezept.
  Getestet mit Godot 4.8 (Standard) und mit einem Fork-Build aus PR 250 unter lavapipe; nicht mit der Maus bedient,
  nicht auf einer echten Grafikkarte.
  Einfacher und ohne Hänger: `python3 packages/procedural-textures/tests/run_editor_selftest.py <test> --godot <godot>`
  mit `edit`, `undo`, `preview`, `nodes`, `params` (oder einem `.ptex`). Das Skript macht ein kleines Projekt mit
  eingeschaltetem Plugin, importiert, startet den Editor und meldet klar: Exit 0 bestanden, 1 durchgefallen, 2 der
  Editor hat den Test nicht gestartet (Plugin nicht geladen, unbekannter Test), 3 Zeit überschritten (`--timeout`,
  Standard 300 s; der Editor bricht selbst ab und sagt, wo er stand).
- **Rückgängig/Wiederholen** für jede Änderung (Knoten anlegen und löschen, Drähte, Verschieben, Anordnen, jeder Parameter):
  Knöpfe „Undo“/„Redo“, Strg+Z, Strg+Y oder Strg+Umschalt+Z über dem Editor, und die Schritte stehen im History-Dock des
  Editors (Undo-Manager des Editors, globale Historie). Änderungen an der Struktur speichern den ganzen Graphen davor und
  danach (ein Graph hat wenige Kilobyte), darum ist Rückgängig genau; Verschieben und Parameter sind kleine Schritte,
  ein Regler ziehen ist ein Schritt. Schritte einer anderen geöffneten Datei werden ignoriert.
- **Parameter an einem Ort**: In der Werkzeugleiste „Parameters“ wählt, ob die Parameter des gewählten Knotens im Fenster
  des Editors (schwebendes Panel oder Seitenleiste) oder im Inspector-Dock des Editors stehen; es ist immer nur einer
  davon sichtbar. Die Wahl wird im Projekt gemerkt. Die Zoom-Knöpfe sind in der Werkzeugleiste (die von GraphEdit
  verdeckten den ersten Knoten).
- **Große 3D-Vorschau** („3D Preview“ in der Werkzeugleiste, schwebendes Fenster „Material“): das fertige Material auf
  Kugel, Würfel oder gekachelter Fläche (Auswahl, Größe 128–1024 px, Kachelzahl). Mit der Maus drehen, mit dem
  Mausrad zoomen. Nach jeder Änderung wartet sie 0,8 s und rechnet dann im Hintergrund über die Warteschlange mit
  niedriger Priorität; kommen unterwegs weitere Änderungen, wird nur der neueste Stand gerechnet. Der Editor
  wartet nie darauf. Lage und Größe des Fensters merkt sich das Projekt. Ohne die gemeinsamen Panel-Klassen
  steht die Vorschau in der Seitenleiste.
- **Kopieren, Ausschneiden, Einfügen, Duplizieren** (Strg+C / X / V / D, Strg+A wählt alles, Entf löscht): kopiert werden
  die gewählten Knoten und die Drähte zwischen ihnen (nicht die Material-Ausgabe, die es nur einmal gibt). Die Zwischenablage
  ist JSON-Text, man kann also auch in ein anderes Graph-Fenster einfügen. Eingefügte Knoten bekommen neue Namen und
  sind danach gewählt. Alles ist rückgängig zu machen. Beim Tippen in einem Titel- oder Notizfeld gehören die Tasten dem Textfeld.
- **Gruppen und Notizen** („Group“ / Strg+G, „Note“): eine Gruppe ist ein Rahmen um die gewählten Knoten, mit Titel und Farbe;
  zieht man den Rahmen, ziehen die Knoten mit. Eine Notiz ist ein Rahmen mit freiem Text. Beides ist das „Comment“ von
  Material Maker und steht in der Rezeptdatei (Titel, Text, Farbe, Größe); „Arrange“ lässt sie, wo sie sind.
- **Eigene Parameter des Graphen** („Graph Parameters“): man wählt Knoten und Parameter (Zahl, Auswahl, Schalter, Farbe, Größe)
  und gibt ihnen ein Etikett, zum Beispiel „Rost“. Das Spiel setzt den Wert über die Ressource, ohne das Rezept zu ändern:
  `texture_graph.parameters = { "Rost": 0.7 }` (das Etikett, oder `"knoten/parameter"`). Ein Wert gleich dem Standard ändert
  nichts, die Werte gehören zum Cache-Schlüssel. Im Editor erscheinen sie im Inspector, solange kein Knoten gewählt ist; alles
  ist rückgängig zu machen und steht in der `.ptex` (Material Makers „Parameters“-Knoten, der im Graphen nicht als Knoten
  gezeichnet wird). Eigene Eingänge für Bilder von außen gibt es noch nicht (dafür dient der Texture-Input-Knoten).

## Beenden und volle Grafikkarte

- **Beenden**: Das Paket erzeugt ein eigenes lokales `RenderingDevice` auf seinem Render-Thread. Ein lokales
  Gerät ist ein `Object` ohne Referenzzählung, niemand außer dem Paket gibt es frei. Beim Beenden gibt das
  Paket es jetzt selbst frei, und zwar auf dem Thread, der es erzeugt hat (`TextureGraphs.shutdown()`).
  Ein Spiel, das einfach beendet, braucht nichts zu tun: der Autoload ruft es beim Verlassen des Baums auf
  (`_exit_tree` von `TextureGraphs` und `mm_renderer`). Wer warten will, ruft `await TextureGraphs.shutdown()`
  vor `get_tree().quit()` auf; ein zweiter Aufruf ist harmlos. Danach liefern `generate_now()` und
  `request()` still `null`; schon fertige `ImageTexture`-Ergebnisse bleiben gültig.
- Test: `shutdown` läuft am Ende jedes Testlaufs. Mit dem Schalter `noshutdown` (`-- nodes noshutdown`) lässt
  das Paket das Gerät wie früher liegen, zum Vergleich der Exit-Codes.
- Die Meldung „N RIDs ... were leaked“ beim Freigeben kommt von Generatoren, die beim Beenden noch leben; die
  Engine räumt sie dabei auf. Sie ist harmlos.
- **Volle Grafikkarte**: Kann das Paket eine Textur oder einen Puffer nicht anlegen, merkt es sich den ersten
  Fehler, bricht dieses Bild ab und gibt `null` zurück. Es gibt dann eine klare Fehlermeldung („the texture
  is skipped, the game keeps running ... out of memory“) und nicht eine pro Puffer. Das nächste Bild wird
  normal versucht (Test `oom`).

## Grenzen (ehrlich)

- **Renderer**: Erzeugen braucht ein RenderingDevice (Forward+ oder Mobile). Compatibility und Web: Backen.
  Dann kommt aus `generate()` eine Fehlermeldung, wenn keine gebackenen Dateien da sind.
- **Gleiche Bilder auf verschiedenen Grafikkarten**: Auf demselben Rechner und Treiber ist das Ergebnis
  Bit für Bit gleich (Test `determinism`, lavapipe). Zwischen Grafikkarten ist es nicht garantiert: Material Makers
  Zufallsfunktionen (`rand`, `rand2`, `rand3`) benutzen `fract(cos(...) * 43758.5)`, und `cos` ist auf GPUs nicht
  bitgenau festgelegt. Muster mit Zufall (Flecken, Risse) können von Grafikkarte zu Grafikkarte leicht anders
  aussehen; die Struktur bleibt gleich. Wer es bitgleich braucht, backt. Messung zwischen RTX 5090 und lavapipe
  steht aus (`tests/compare_folders.py`).
- **Knoten, die allein nichts rendern**: `fast_blur_shader` (Hilfsknoten, nur in `fast_blur`), `twist` und
  `sdf3d_bend` (brauchen Körper davor und Raymarcher dahinter; im Test `contexts` so geprüft). 7 Knoten
  rendern nur mit verbundenen Eingängen, 7 haben keine Bildausgabe (Material-Knoten). `bricks_nontileable`,
  `mesh_3d` und `brush_triplanar` sind entfernt (ihre Voraussetzungen fehlen im Paket).
- Graphen mit Text-, SDF-, Mesh-Map-, Webcam- oder Pinsel-Knoten laden nicht (nicht übernommen).
- **Noch nicht da**: Graphen lassen sich auch in
  Material Maker bauen und als `.ptex` ins Projekt legen. Die Inspector-Knöpfe „Preview“ und „Bake to files“ gibt es auch. GPU-Kompression beim Erzeugen (`Image.compress` rechnet auf der
  CPU und ist langsam, darum nicht Standard). Übersetzen eines Rezepts in fertige Shader (kleinster Export).
  Mehrere Rezepte in einem Durchgang (Atlas). `.ptex` über den Import-Dialog als eigene Ressource.
- Nur mit Godot 4.8 (Standard-Build) und lavapipe in der Cloud getestet, nicht mit dem Fork-Build, nicht auf einer
  echten GPU, nicht im exportierten Spiel (der Export-Filter ist ungeprüft, es gibt in der Cloud keine Export-Vorlagen).

## Tests

Kommandos (im Ordner des Repos):

    godot --path packages/procedural-textures -- nodes examples queue cache determinism tiling minified contexts normals oom

- `nodes`: rendert jeden Knoten einmal (64²) und meldet, was nicht übersetzt.
- `examples`: erzeugt alle Beispiele (256²).
- `queue`: Priorität (2, 1, 0) und Abbrechen.
- `cache`: zweiter Aufruf kommt aus dem Cache.
- `determinism`: zweimal erzeugen, Bild bitgleich.
- `tiling`: Naht-Messung über den Rand.
- `contexts`: Knoten, die Nachbarn brauchen (`twist`, `sdf3d_bend`), in einer Kette gerendert.
- `normals`: Texture Input (OpenGL, DirectX, zweikanalig), Stärke, Drehen, Blenden, Krümmung, Normal→Höhe, Eingangsbilder und Zwischenspeicher-Schlüssel.
- `oom`: Textur-Anlegen schlägt nach drei Texturen fehl (volle Karte): ein Fehler, `null`, danach geht es wieder.
- `minified`: verkleinerte Knoten- und Rezeptdateien geben dasselbe Bild.
- Vorschau: `godot --path packages/procedural-textures res://tests/preview.tscn -- <Ordner> <Größe als Zweierpotenz> [Namen]`
  rendert jedes Beispiel als beleuchtete Kugel und Wand (braucht ein Fenster, `xvfb-run` geht);
  `tests/montage.py <Ordner> <Bild.png>` setzt sie zu einem Blatt zusammen. Die Beispiele `rusted_metal` und `marble`
  entstehen aus `tools/build_examples.py`.
- Zeit der fünf Oberflächen (warmgelaufen, Mittelwert aus 5 Läufen, 1024² und 2048²): `godot --path packages/procedural-textures res://tests/time_surfaces.tscn` (Namen anhängen: `-- rock sand`).
- Messung: `godot --path packages/procedural-textures res://tests/measure.tscn -- <Ordner> <Größe als Zweierpotenz>`
  schreibt alle Beispiele als Dateien und gibt die Zeit aus; `tests/compare_folders.py` vergleicht zwei Ordner
  (zwei Grafikkarten).

## Natürliche Oberflächen und der Bewerter

`rock`, `dirt`, `cobble`, `bark` und `sand` sind für dieses Paket gebaut (`tools/build_surfaces.py`, nur Knoten der
Bibliothek) und gegen CC0-Scans von Poly Haven (cliff_side, dirt_floor, cobblestone_floor_01, bark_brown_02,
coast_sand_01) abgestimmt. Aus den Scans stammen nur die Farbstufen der Verläufe (Helligkeits-Perzentile) und die
Messzahlen; keine Pixel. Ehrlich gesagt: `dirt`, `cobble` und `bark` kommen den Scans nah; `rock` (geschichtete Platten mit Rissen) und `sand` (helle Kiesel) sind stilisiert, nicht scan-ähnlich. Alle fünf haben dieselben Schichten wie echte Oberflächen: Struktur in mehreren Größen
(ein Höhenfeld, dessen Neigungsenergie in jeder Oktave gleich ist), Farbe, die der Höhe folgt, Schutt oder Rindenstücke
obenauf, und eine Normalenstärke, die zur gemessenen Neigung passt.

`tools/texture_judge.py` vergleicht eine erzeugte Oberfläche mit einem Scan und sagt, in welcher Zeile sie abweicht:
Farbe, Neigung, Helligkeits- und Neigungsenergie je Oktave, Maserung, Schichtung (folgt die Helligkeit der Höhe?),
Schutt (Schiefe und Wölbung der Helligkeit). Aufruf:

    python3 packages/procedural-textures/tools/texture_judge.py --scan ORDNER/NAME --ours ORDNER/NAME --ours-orm --ours-depth

Test ohne Scans: `python3 packages/procedural-textures/tests/test_judge.py`. Die Idee, eine erzeugte Oberfläche mit
Zahlen gegen einen Scan zu messen, haben wir von Mapsynth (xirtus/mapsynth, MPL-2.0); der Bewerter und die Graphen
sind von Grund auf neu geschrieben, es steht kein Code und keine Zahlentabelle von dort im Repo.
