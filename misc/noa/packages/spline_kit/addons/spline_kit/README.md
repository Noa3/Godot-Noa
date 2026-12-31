# Spline Kit

Werkzeuge rund um Kurven, aufgesetzt auf Godots eigene `Path3D` und `Curve3D` (kein zweites Kurvenformat). Optionales Paket für Godot-Noa, nur GDScript und Shader, läuft in jedem Build des Forks.

Teil 1 (Version 1.0):

- **RibbonLine3D**: eine Linie durch Punkte, das Gegenstück zu Unitys *Line Renderer*.
- **RibbonTrail3D**: eine Spur, die dem Elternknoten folgt, das Gegenstück zu Unitys *Trail Renderer*. Auch Reifenspuren auf dem Boden.
- **SplineMesh3D** mit **SplineProfile**: ein Querschnitt, der an einer `Path3D` entlang gezogen wird: Straße mit Bordstein, Zaunlatte, Rohr oder Kabel, Mauer, Flussbett.

Teil 2 (Version 1.1):

- **SplineScatter3D** mit **SplinePiece**: Objekte entlang der Kurve (Zaunpfosten, Laternen, Bäume, Schwellen), mit eigenen Start-, End- und Eckstücken.
- **Anpassung ans Gelände** (`SplineGround`): Straße, Zaun und Objekte folgen dem Boden, die Straßenkante geht weich in den Hang über.
- **Wasser-Shader** `spline_water.gdshader` für Flüsse und Kanäle.
- Neue Demo mit Hügeln, Himmel, Straße, Zaun, Laternen, Bäumen und Fluss, alles per Code erzeugt (keine fremden Texturen).
- `SplineMesh3D` wählt Abschnittslänge und Detailstufen jetzt selbst nach der Länge der Straße.

Teil 3 (Version 1.2):

- **SplinePath3D**: eine `Path3D` mit Tangenten-Modus und Breite je Punkt, Einfügen, Unterteilen, Umkehren und Einrasten (Raster, Boden).
- **SplineJunction3D**: Kreuzungen und Einmündungen mit gerundeten Ecken.
- **Editor-Werkzeuge** (Plugin): Breiten-Griffe an jedem Punkt, Menü *Spline* in der 3D-Leiste, alles mit Rückgängig.
- Kleinigkeiten: Objekte sinken in Hänge ein (`slope_sink`), dünnerer unregelmäßiger Schaum am Ufer, Linienfarben stimmen jetzt in Forward+ mit Compatibility überein.

Teil 4 (Version 1.3):

- **SplineFollower3D**: Folgen der Kurve im Spiel (Tempo in m/s, Rampe, Tempo-Kurve, Endverhalten, nächster Punkt, wachsende Kurve, auf einer Straße fahren).
- Bordsteine und Schultern einer **SplineJunction3D** laufen um die runden Ecken (Maße und Materialien kommen von der angeschlossenen Straße).
- `SplinePath3D.append_point()` und `trim_start()` für Kurven, die im Spiel wachsen (Schlange, Spur, Straße im Bau).
- Demo mit fahrendem Auto. Die Bremsspuren waren zu hell (ein neuer `Gradient` hat als zweiten Punkt Weiß): behoben, plus Messprogramm `tests/measure_skid.gd`.

Folgt in weiteren Teilen: 2D, Import von Unitys Splines.

## Installieren

1. Paketmanager (Projekt > Werkzeuge > Paketmanager) > **Extensions...** > **Spline Kit**. Das Paket landet in `res://addons/spline_kit`. Der Pfad ist fest, weil die Shader sich unter diesem Namen einbinden.
2. Optional **Projekt > Projekteinstellungen > Plugins > Spline Kit** einschalten (das Plugin tut nichts weiter, die Knoten sind auch ohne es da).
3. Die Knoten stehen im Dialog *Knoten erstellen*. Demo: `res://addons/spline_kit/demo/spline_demo.tscn`.

## RibbonLine3D (Unity: Line Renderer)

Eine flache Linie mit Breite, Farbe und Textur. Die Namen entsprechen Unitys Einstellungen, in snake_case.

| Unity (Line Renderer) | Spline Kit (RibbonLine3D) |
| --- | --- |
| Positions / Position Count | `positions`, `get_position_count()`, `set_position_at()`, `add_position()` |
| Loop | `loop` |
| Use World Space | `use_world_space` (Standard hier: aus, die Linie bewegt sich mit dem Knoten) |
| Width (Kurve) + Multiplier | `width_curve` (Kurve, 0 bis 1 über die Länge) mal `width_multiplier` (Meter) |
| Color (Gradient) | `color_gradient`, dazu `color` als Tönung |
| Corner Vertices | `corner_vertices` (0 = scharfe Gehrung, mehr = runde Außenecke) |
| End Cap Vertices | `end_cap_vertices` (0 = gerades Ende, mehr = runde Enden) |
| Alignment: View | `alignment = VIEW` (zur Kamera gedreht, Standard) |
| Alignment: Transform Z | `alignment = TRANSFORM_Z` (liegt in der XY-Ebene des Knotens) |
| (kein Gegenstück) | `alignment = LOCAL_Y` (liegt in der XZ-Ebene, für Spuren und Markierungen am Boden) |
| Texture Mode: Stretch | `texture_mode = STRETCH` |
| Texture Mode: Tile | `TILE`, `texture_scale.x` = Wiederholungen je Meter |
| Texture Mode: Distribute Per Segment | `DISTRIBUTE_PER_SEGMENT` |
| Texture Mode: Repeat Per Segment | `REPEAT_PER_SEGMENT`, `texture_scale.x` = Wiederholungen je Abschnitt |
| Cast Shadows | `cast_shadow` (Godots GeometryInstance3D) |
| Material | `texture`, `blend_mode` (Mix oder Add) für das mitgelieferte Material, oder eigenes `material_override` |
| Simplify() | `simplify(tolerance)` |

Dazu `set_positions_from_curve(curve, step)`: übernimmt die Punkte einer `Curve3D` (zum Beispiel von einer Path3D), eine Linie je `step` Meter.

Eigenes Material: Bei `VIEW` drehen die Eckpunkte im Vertex-Shader zur Kamera. Ein eigener Shader bindet dazu `res://addons/spline_kit/ribbon_billboard.gdshaderinc` ein und ruft `ribbon_vertex(VERTEX, NORMAL, CUSTOM0, CUSTOM1, UV2.x, MODELVIEW_MATRIX, 3.0)` in `vertex()` auf. Bei `TRANSFORM_Z` und `LOCAL_Y` geht jedes Material.

## RibbonTrail3D (Unity: Trail Renderer)

Unter den Knoten setzen, der sich bewegt. Die Spur merkt sich die Weltpositionen des Elternknotens und ignoriert ihre eigene Transformation.

| Unity (Trail Renderer) | Spline Kit (RibbonTrail3D) |
| --- | --- |
| Time | `time` (Sekunden, die ein Punkt lebt; der Schwanz schrumpft gleichmäßig) |
| Min Vertex Distance | `min_vertex_distance` |
| Autodestruct | `autodestruct` (der Knoten wird frei, wenn nichts mehr zu sehen ist), dazu das Signal `finished` |
| Emitting | `emitting` |
| Width, Color, Corner/End Cap Vertices, Alignment, Texture Mode | wie bei RibbonLine3D. Kurve und Gradient laufen vom Kopf (0) zum Schwanz (1) |
| Clear() | `clear()` |

Zusätzlich für **Spuren auf dem Boden**: `ground_normal = Vector3.UP` legt die Spur flach mit dieser Normalen hin (sie dreht sich nicht mit dem Fahrzeug), `ground_offset` hebt sie ein paar Millimeter an, damit sie nicht mit dem Boden flackert. Für Reifenspuren: je eine `RibbonTrail3D` unter einem Knoten an jedem Reifen, `time` groß (zum Beispiel 30 s), `corner_vertices` 3, `end_cap_vertices` 4, Breitenkurve nach hinten leicht abnehmend. Das ergibt ein durchgehendes Band statt vieler Rechtecke.

Godot bringt seit 4.9 selbst `Trail3D` mit (Kamera-gedreht, schnell auf der GPU). Das ist die bessere Wahl für einfache Schwänze. `RibbonTrail3D` kann zusätzlich runde Ecken und Enden, alle vier Texturmodi, Spuren flach am Boden und `autodestruct`, und `RibbonLine3D` hat in Godot kein Gegenstück.

Kosten: die Spur baut ihr Netz in GDScript neu, jedes Bild. Für ein paar Dutzend Spuren mit jeweils unter 200 Punkten ist das unauffällig; für sehr viele Schweife (Hunderte Geschosse) `Trail3D` oder Partikel nehmen.

## SplineMesh3D und SplineProfile

`SplineMesh3D` unter eine `Path3D` stellen (oder mit `path` auf eine zeigen) und ein `SplineProfile` setzen. Das Netz folgt Punkten, Griffen und Neigung (`tilt`) der Kurve, die man mit Godots normalen Path3D-Werkzeugen bearbeitet, und es wird neu gebaut, während man Punkte zieht. Alles andere, das dieselbe Path3D liest (`PathFollow3D`, `SplineIK3D`, ...), sieht dieselbe Kurve.

Ein Profil ist eine Punktliste: x nach rechts von der Kurve, y nach oben. Die Fläche zeigt nach **links** der Laufrichtung. Offene Profile, die von links nach rechts laufen, zeigen nach oben (Straße, Flussbett). Geschlossene Profile (Rohr, Mauer, Latte) sind im Uhrzeigersinn aufgelistet und zeigen nach außen. Jede Kante hat eine Flächennummer (`edge_surfaces`), und `SplineMesh3D.materials[nummer]` ist ihr Material.

Fertige Profile: `SplineProfile.road(breite, bordhöhe, bordbreite)` (Fläche 0 = Fahrbahn, 1 = Bordsteine), `box(breite, höhe, sitzt_auf_kurve)`, `wall(dicke, höhe)`, `pipe(radius, seiten)`, `flat(breite)`, `trench(breite, tiefe)`. Eigene Profile: `points` selbst setzen, auch im Inspektor.

| Einstellung | Bedeutung |
| --- | --- |
| `segment_length` | Abstand der Ringe. Kleiner = runder in Kurven, mehr Dreiecke |
| `range_start`, `range_end` | nur ein Teil der Kurve (Anteile 0 bis 1) |
| `width_curve`, `height_curve` | Breite und Höhe des Profils entlang der Kurve (Fluss wird breiter, Straße läuft aus) |
| `offset` | Profil verschieben (x rechts, y hoch), zum Beispiel zwei Zaunlatten übereinander |
| `uv_length`, `uv_across` | Meter je Texturwiederholung entlang, Wiederholungen quer. Die V-Koordinate läuft je Flächennummer von 0 bis 1 über das Profil |
| `auto_detail` | (an) wählt Abschnittslänge, Detailabstand und Chunk-Größe selbst nach der Länge der Strecke. Unter 200 m bleibt es ein Netz, darüber 50-m-Stücke nah und grobe 400-m-Stücke weit weg. Eigene Werte unten gewinnen. Aus: 0 heißt "aus" |
| `section_length` | Schneidet das Netz in Stücke dieser Länge, jedes wird einzeln abgeschnitten (0 = automatisch) |
| `lod_distance`, `lod_segment_factor` | hinter dieser Entfernung zeichnet ein einziges grobes Netz mehrere Stücke auf einmal (0 = automatisch) |
| `lod_chunk_length` | Länge eines groben Netzes (0 = acht Abschnitte) |
| `lod_cast_shadow` | ob die groben Netze Schatten werfen (aus, weil jede Schattenkaskade alles erneut zeichnet) |
| `view_distance` | weiter entfernte Stücke werden nicht gezeichnet |
| `generate_collision`, `collision_layer`, `collision_mask` | ein StaticBody3D je Stück mit Dreiecksnetz-Form. Im Editor nur mit `collision_in_editor` |

`bake_mesh()` baut die ganze Strecke als ein `ArrayMesh` (zum Speichern als Ressource oder zum Export).

Der Detailwechsel hängt an der aktuellen 3D-Kamera und läuft jedes Bild (ein paar Vergleiche je Chunk). Im Editor ohne Kamera bleibt alles fein. Für einen anderen Betrachter `update_lod(weltposition)` selbst aufrufen. Gemessen an einer 2 km langen Straße mit drei Materialien (Draws im Bild, Compatibility, Kamera am Anfang): ein Netz 2, 50-m-Stücke ohne Stufen 82, mit Automatik 26. Mit Sonnenschatten 8, 90 und 34.

Grenzen: Kreuzungen baut `SplineJunction3D` (siehe unten), und die Kollision ist ein Dreiecksnetz (genau, aber nicht so schnell wie Primitive).

### Gelände

Unter **Ground** kann `SplineMesh3D` dem Boden folgen: `ground_mode` = `RAYCAST` (Physik-Strahl, `ground_mask`) oder `METHOD` (ein Knoten mit `get_height_at(Vector3) -> float`, zum Beispiel BBTerrain, per `ground_node`). Die Höhen werden bei jedem Neubau einmal gemessen und geglättet (`ground_smoothing`). `ground_offset` hebt die Straße minimal an, `ground_cut` begrenzt, wie tief sie in einen Hang schneiden darf, `ground_bank` neigt sie quer zum Hang (0 = nie, 1 = voll). Profilpunkte mit `conform` (bei `SplineProfile.road(..., schulter)` die weiche Schulter) legen sich auf den Boden, statt starr mitzugehen, und ihre Normalen werden neu berechnet.

## SplineScatter3D und SplinePiece

`SplineScatter3D` unter eine `Path3D` stellen und ein `SplinePiece` (Mesh oder Szene, Versatz, Drehung, Größe) als `body` setzen. Die Stücke stehen im Abstand `spacing` entlang der Kurve, auf `side` (Mitte, links, rechts, beide) mit `lateral_offset`. Zusätzlich `start_piece`, `end_piece` und `corner_piece` (an Knicken ab `corner_angle`).

| Einstellung | Bedeutung |
| --- | --- |
| `spacing`, `even_spacing`, `spacing_jitter` | Abstand; gleichmäßig auf die Länge verteilt oder fest, mit Streuung |
| `start_distance`, `end_distance` | Abstand zu Anfang und Ende freilassen |
| `lateral_offset`, `lateral_jitter`, `height_offset` | seitlich und in der Höhe versetzen |
| `align_to_curve`, `face_curve`, `yaw_degrees`, `random_yaw_degrees` | Ausrichtung (Laterne zur Straße gedreht, Bäume zufällig) |
| `scale_min`, `scale_max`, `seed` | Größenstreuung, reproduzierbar |
| `ground_mode`, `ground_mask`, `ground_node`, `align_to_ground` | Stücke auf den Boden setzen und optional zur Bodenneigung kippen |
| `section_length`, `view_distance`, `cast_shadow` | Meshes laufen als MultiMesh je Abschnitt (wenige Draws), Szenen als einzelne Instanzen |

`compute_plan()` / `get_plan()` liefern die Plätze, `get_object_count()` die Anzahl.

## SplinePath3D (Editor-Werkzeuge)

`SplinePath3D` ist eine normale `Path3D`: Godots eigene Werkzeuge (Punkte setzen und ziehen, Griffe, Neigung, Schließen) funktionieren wie gewohnt, und alles, was eine `Path3D` liest, liest auch sie. Dazu kommt Zusatzwissen je Punkt, das beim Einfügen und Löschen von Punkten mitwandert:

| Einstellung | Bedeutung |
| --- | --- |
| `point_modes` | Tangenten-Modus je Punkt: **Free** (Griffe frei), **Aligned** (beide Griffe auf einer Linie, der andere dreht mit), **Mirrored** (zusätzlich gleich lang), **Smooth** (Griffe kommen automatisch aus den Nachbarpunkten, nichts zu ziehen), **Linear** (Ecke ohne Griffe) |
| `point_widths` | Breitenfaktor je Punkt (1 = Breite des Profils). Eine `SplineMesh3D` darunter wird dort breiter oder schmaler, weich dazwischen |
| `default_mode` | Modus neuer Punkte (Standard Smooth: Punkte setzen reicht für eine glatte Straße) |
| `snap_grid`, `snap_to_ground`, `ground_*` | bewegte Punkte rasten im Raster ein und/oder setzen sich auf den Boden (Physik oder `get_height_at`) |

Methoden: `set_point_mode`, `set_all_modes`, `set_point_width`, `insert_point_at_offset(meter)` (ändert die Form nicht), `subdivide()`, `reverse()`, `snap_all_to_ground()`, `snap_all_to_grid()`, `snapshot()` / `restore()` (für Rückgängig). Griffe der Modi Mirrored und Aligned werden nach jeder Änderung nachgeführt, auch beim Rückgängig von Godots eigenen Schritten.

Mit eingeschaltetem Plugin zeigt der Editor an jedem Punkt eine gelbe Querlinie mit zwei Griffen, die man zieht, um die Breite zu ändern (Strg rastet in 0,1-Schritten ein). Das Menü **Spline** in der 3D-Leiste (sichtbar, wenn eine `SplinePath3D` gewählt ist) schaltet alle Punkte auf einen Modus, unterteilt, kehrt um, rastet ein und setzt die Breiten zurück. Jeder Schritt ist ein Undo-Schritt. Den Modus eines einzelnen Punkts stellt man im Inspektor unter `point_modes` ein.

## SplineFollower3D (Folgen im Spiel)

`SplineFollower3D` bewegt sich selbst (oder den Knoten in `target`) mit einer Geschwindigkeit in Metern pro Sekunde an einer `Path3D` entlang. Die Strecke wird nach Bogenlänge gemessen, also ist das Tempo auf jeder Kurve gleichmäßig. Gegenüber `PathFollow3D` kommt dazu:

| Einstellung | Bedeutung |
| --- | --- |
| `speed`, `acceleration` | Zieltempo (negativ = rückwärts) und wie schnell es erreicht wird (0 = sofort) |
| `speed_curve` | Tempo-Faktor entlang der Strecke (x = Anteil 0 bis 1): langsamer in Kurven, schneller auf Geraden |
| `loop_mode` | `STOP` (Signal `reached_end`), `LOOP` (Signal `looped`), `PING_PONG` |
| `wait_for_growth` | bleibt am Ende stehen und fährt weiter, sobald die Kurve länger wird (Straße im Bau, wachsende Schlange) |
| `look_ahead`, `rotation_smoothing`, `rotation_mode` | glatteres Drehen: Richtung von weiter vorn, weiche Drehung, ohne Drehung, nur Gieren |
| `lateral_offset`, `height_offset` | Spur rechts der Fahrtrichtung, Höhe über der Kurve |
| `surface` | eine `SplineMesh3D`: Position und Neigung kommen von der Straßenfläche samt Gelände statt von der bloßen Kurve |

Abfragen: `get_nearest_distance(weltposition)` und `snap_to_nearest(weltposition)` (nächster Punkt der Kurve), `get_progress()`, `get_remaining()`, `get_current_speed()`, `get_frame_at(meter)`. `advance(delta)` bewegt von Hand (zum Testen oder für eigene Zeitsteuerung).

Kurven, die wachsen: `SplinePath3D.append_point(position, min_abstand)` hängt einen Punkt an (gut jedes Bild aufrufbar), `trim_start(meter)` entfernt hinten Punkte.

## SplineJunction3D (Kreuzungen)

`SplineJunction3D` dorthin stellen, wo sich Straßen treffen, und die Straßen (`Path3D` oder `SplinePath3D`) in `connections` eintragen. Von jeder Straße gilt das Ende, das dem Knoten am nächsten liegt. Die Fläche dazwischen wird gefüllt, die Ecken zwischen zwei Nachbarstraßen werden gerundet (`corner_rounding`, `corner_segments`). Das geht für Einmündungen, Kreuzungen mit vier oder mehr Armen und Knicke mit zwei. `width` ist die Fahrbahnbreite am Ende (mal Breitenfaktor des Endpunkts), `material` und `uv_scale` bestimmen das Aussehen, `ground_*` legt die Fläche auf den Boden.

`snap_paths()` (Menü *Spline > Snap Roads to Junction*, mit Rückgängig für `SplinePath3D`) setzt die Enden der Straßen `mouth_distance` vor den Knoten und dreht sie, sodass sie gerade darauf zulaufen. `match_road` (an) übernimmt Bordstein, Schulter und Materialien von der ersten angeschlossenen Straße mit `SplineProfile.road(...)`, sodass beides um die Ecken weiterläuft (sonst `curb_*`, `shoulder`, `curb_material`, `shoulder_material` selbst setzen). Grenze: die Fahrbahnmarkierung läuft in der Kreuzung nicht weiter.

## 2D: SplinePath2D, SplineLine2D, SplineFollower2D, SplineScatter2D

Dieselben Werkzeuge gibt es für `Path2D`, von oben gesehen (Wege, Flüsse, Zäune, Seile, Rennstrecken) oder von der Seite (Hügel, Brücken). Sie nutzen Godots eigene `Curve2D`, es gibt kein zweites Kurvenformat.

| Klasse | Aufgabe |
| --- | --- |
| `SplinePath2D` | `Path2D` mit Tangenten-Modi je Punkt (Free, Aligned, Mirrored, Smooth, Linear), Breite je Punkt, Einrasten am Raster, `insert_point_at_offset`, `subdivide`, `reverse`, `append_point`, `trim_start`, `snapshot`/`restore` für Rückgängig. Neues Signal `curve_changed` |
| `SplineLine2D` | eine `Line2D`, die der Kurve folgt: Punkte in gleichem Abstand (`segment_length`), alle Einstellungen von `Line2D` (Textur gekachelt, Farbverlauf, Gelenke, Kappen) und die Breite je Punkt der `SplinePath2D` wird zur `width_curve` |
| `SplineFollower2D` | wie `SplineFollower3D`: Tempo in Pixel pro Sekunde nach Bogenlänge, `acceleration`, `speed_curve`, `loop_mode`, `wait_for_growth`, `look_ahead`, `lateral_offset`, `rotation_offset_degrees` (für Bilder, die nach oben zeigen: 90) |
| `SplineScatter2D` + `SplinePiece2D` | Objekte entlang der Kurve: Zaunpfosten, Bäume, Steine, Straßennägel. Bilder werden mit einem `MultiMesh` je Art gezeichnet (hunderte Objekte = ein Zeichenaufruf), Szenen werden instanziert. `spacing`, `even_spacing`, `side`, `lateral_offset`/`jitter`, zufällige Drehung und Größe, `start_piece`/`end_piece` |

`SplineLine2D` und `SplineScatter2D` als Kind unter die `Path2D` setzen (oder `path` auf eine zeigen lassen), sie bauen neu, sobald sich die Kurve ändert. Bei einer einfachen `Path2D` (ohne `SplinePath2D`) `rebuild()` selbst aufrufen, wenn die Kurve ausgetauscht wird.

Nicht enthalten: eine gefüllte Fläche mit Randbildern (wie Unitys Sprite Shape) – die gehört in das 2D-Modul des Forks.

## Demo

`demo/spline_demo.tscn` baut eine kleine Landschaft nur aus Code: Hügel mit Gras, Erde und Fels, Fluss mit Wasser-Shader (Tiefe, Brechung, Schaum am Ufer), Straße mit abgenutzten Markierungen, Rissen, Bordstein und weicher Schulter auf dem Boden, Holzzaun, Laternen, Bäume, Felsen und zwei Bremsspuren (`RibbonLine3D`). Texturen und Modelle werden zur Laufzeit erzeugt, es gibt keine fremden Dateien. Der Wasser-Shader nutzt Bildschirm- und Tiefentextur und fällt in Compatibility auf eine einfachere Brechung zurück.

`demo/spline_demo_2d.tscn` ist die 2D-Demo von oben: Erdweg mit abgenutztem Rand und gestrichelter Mittellinie, Fluss mit Steinen, Zaun, Bäume, Bremsspuren und ein Auto, das den Weg entlangfährt. Alle Bilder werden im Code gezeichnet.

## Änderungen

- 1.4.3: `SplineWater` in Compatibility: die Wasserfarbe (Bildschirmtextur, Flach-/Tiefenfarbe, Schaum) wird jetzt in linearem Licht gerechnet und danach kodiert, wie in Forward+. Vorher wirkten der Aufhellfaktor 1,6 und das Mischen der Farben im sRGB-Raum; je nach Hintergrund war das Wasser in Compatibility zu hell oder zu dunkel (Hintergrund 0,8: Grün 0,188 statt 0,168; 0,15: Rot 0,0075 statt 0,0152). Forward+ und Mobile unverändert.

## Ursprung

Eigener Code, geschrieben nach den dokumentierten Einstellungen von Unitys Line Renderer und Trail Renderer. Kein Unity-Code, kein Code Dritter, keine fremden Dateien.

## Big worlds (FloatingOrigin)

`RibbonTrail3D` works with the `FloatingOrigin` of the Godot-Noa module large_world: when the world is shifted, the points of the trail are moved with it, so the trail does not jump. Lines in world space (`RibbonLine3D.use_world_space`) move with the world by themselves. Without a FloatingOrigin nothing changes.
