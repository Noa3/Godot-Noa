# Spline Kit

Werkzeuge rund um Kurven, aufgesetzt auf Godots eigene `Path3D` und `Curve3D` (kein zweites Kurvenformat). Optionales Paket für Godot-Noa, nur GDScript und Shader, läuft in jedem Build des Forks.

Teil 1 (diese Version):

- **RibbonLine3D**: eine Linie durch Punkte, das Gegenstück zu Unitys *Line Renderer*.
- **RibbonTrail3D**: eine Spur, die dem Elternknoten folgt, das Gegenstück zu Unitys *Trail Renderer*. Auch Reifenspuren auf dem Boden.
- **SplineMesh3D** mit **SplineProfile**: ein Querschnitt, der an einer `Path3D` entlang gezogen wird: Straße mit Bordstein, Zaunlatte, Rohr oder Kabel, Mauer, Flussbett.

Folgt in weiteren Teilen: Objekte entlang der Kurve (Zaunpfosten, Laternen, Gleisschwellen), Anpassung ans Gelände, Editor-Werkzeuge (Tangenten-Modi, Breite je Punkt), Folgen der Kurve im Spiel, Import von Unitys Splines.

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
| `section_length` | Schneidet das Netz in Stücke dieser Länge, jedes wird einzeln abgeschnitten |
| `lod_distance`, `lod_segment_factor` | hinter dieser Entfernung benutzt ein Stück eine gröbere Kopie seiner selbst |
| `view_distance` | weiter entfernte Stücke werden nicht gezeichnet |
| `generate_collision`, `collision_layer`, `collision_mask` | ein StaticBody3D je Stück mit Dreiecksnetz-Form. Im Editor nur mit `collision_in_editor` |

`bake_mesh()` baut die ganze Strecke als ein `ArrayMesh` (zum Speichern als Ressource oder zum Export).

Grenzen in Teil 1: Gabelungen und Kreuzungen gibt es noch nicht (eine Kurve = ein Strang), die Kurve folgt nicht automatisch dem Gelände, und die Kollision ist ein Dreiecksnetz (genau, aber nicht so schnell wie Primitive).

## Ursprung

Eigener Code, geschrieben nach den dokumentierten Einstellungen von Unitys Line Renderer und Trail Renderer. Kein Unity-Code, kein Code Dritter, keine fremden Dateien.
