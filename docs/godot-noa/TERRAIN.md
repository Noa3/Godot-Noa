# Gelände (BBTerrain)

Stufe 1 des Geländes: ein Höhenfeld mit Detailstufen (LOD), vier Texturen pro Punkt, Steigungsregel und Kollision. Stufe 2 (dieser Stand) ergänzt das Malwerkzeug im Editor. Es gibt noch keine Vegetation (Stufe 3). Das Konzept steht in `TERRAIN_KONZEPT.md` im Projektordner.

Das Gelände ist ein eigenes, abschaltbares Modul (`modules/terrain`). Bestehende Projekte ändern sich nicht, solange kein `BBTerrain`-Knoten in einer Szene steht.

## Die zwei Klassen

- **`BBTerrainData`** (Resource): die Höhen (ein Float pro Punkt) und vier Texturgewichte (RGBA, je ein Byte pro Punkt). Punkt `(x, z)` liegt bei `(x * cell_size, Höhe, z * cell_size)`. Mit `resolution = 513` und `cell_size = 2` ist das Gelände 1024 m breit. Speichern am besten als `.res` (die Textform `.tres` schreibt jede Höhe als Text).
- **`BBTerrain`** (Node3D): zeichnet die Daten, bringt die Textur-Ebenen mit und legt zur Laufzeit die Kollision an.

## Benutzen

Im Editor: einen `BBTerrain`-Knoten anlegen, bei `Data` eine neue `BBTerrainData` wählen und dort `Resolution` setzen (z. B. 513). Das ergibt ein flaches Gelände. Texturen und Regeln stehen im Inspektor unter `Layer 0` bis `Layer 3` und `Shading`. Höhen malen kommt in Stufe 2; bis dahin kommen die Höhen aus einem Skript oder aus einem Bild.

Aus einem Graustufenbild (schwarz = tief, weiß = hoch):

```gdscript
var data := BBTerrainData.new()
data.cell_size = 2.0
data.import_heightmap(load("res://hoehen.png").get_image(), 0.0, 120.0)

var terrain := BBTerrain.new()
terrain.data = data
terrain.set_layer_albedo(0, load("res://gras.png"))
terrain.set_layer_albedo(1, load("res://fels.png"))
terrain.slope_layer = 1          # Fels auf steilen Hängen
add_child(terrain)
```

Höhen und Gewichte per Skript ändern (danach einmal `notify_changed()`):

```gdscript
for z in 20:
    for x in 20:
        data.set_height(100 + x, 100 + z, 5.0)
        data.set_splat(100 + x, 100 + z, Color(0, 1, 0, 0))   # Ebene 1
data.notify_changed()
```

Abfragen: `terrain.get_height_at(welt_position)`, `get_normal_at(...)`, `intersect_ray(von, richtung)` (liest das Höhenfeld direkt, braucht keine Physik).

## Malen im Editor (Stufe 2)

Knoten `BBTerrain` im Szenenbaum auswählen. In der Werkzeugleiste der 3D-Ansicht erscheint der Schalter **Edit Terrain** (standardmäßig aus, damit ein Klick im Viewport weiter nur auswählt). Wenn er an ist, malt die linke Maustaste auf dem Gelände. Alt gedrückt halten bedient die Kamera wie gewohnt.

- **Modus:** Raise (anheben), Lower (absenken), Smooth (glätten), Flatten (auf die Höhe ziehen, bei der der Strich begann), Paint (Textur-Ebene 0 bis 3 malen; die Ebene wird neben dem Modus gewählt).
- **Radius** in Metern, **Strength** (Stärke pro Mausbewegung; Raise und Lower ändern die Höhe um einen Teil des Radius) und **Softness** (0 harte Kante, 1 weicher Verlauf ab der Mitte).
- Der Pinsel wird als Ring auf dem Gelände gezeigt (außen der Radius, innen der harte Kern).
- **Rückgängig/Wiederholen** (Strg+Z) geht pro Strich. Es wird nur der geänderte Bereich gespeichert, nicht das ganze Gelände.
- Die Daten werden mit der Szene oder (besser) als eigene `.res`-Datei der `BBTerrainData` gespeichert.

Derselbe Pinsel steht in Skripten bereit: `data.apply_brush(BBTerrainData.BRUSH_RAISE, Vector2(x, z), radius, stärke, weichheit)`, dazu `get_height_region`/`set_height_region` und `get_splat_region`/`set_splat_region`. So lässt sich Gelände auch zur Laufzeit verformen (Krater, Spuren) oder aus Code erzeugen.

Das Werkzeug gibt es nur im Editor-Build. Exportierte Spiele enthalten es nicht. `module_terrain_enabled=no` entfernt Gelände und Werkzeug.

## Wie es gezeichnet wird

- **Clipmap.** Um die Kamera liegen Ringe aus Dreiecken. Jeder Ring hat die halbe Auflösung des inneren. Die Dreieckszahl hängt nur von `lod_grid` und `lod_levels` ab, nicht von der Geländegröße. Standard: 64 Zellen pro Ring, 8 Ringe, etwa 200 000 Dreiecke und bei 1 m Zellgröße 4 km Sichtweite.
- **Höhen im Shader.** Der Vertex-Shader liest die Höhe aus einer Float-Textur. Wenn sich Daten ändern, wird nur die Textur neu hochgeladen, kein Mesh gebaut.
- **Keine Risse.** Am Außenrand eines Rings rutschen die Punkte auf das Raster des nächstgröberen Rings. Das Fragment-Programm schneidet vom gröberen Ring den Teil ab, den der feinere schon zeichnet. Der Test `--crack` zählt Hintergrundpixel, die durchscheinen (siehe unten): in allen geprüften Ansichten null.
- **Texturen.** Vier Ebenen mit Albedo und optionaler Normal-Map, jede mit eigener Kachelgröße. Die Gewichte kommen aus dem Splat-Bild. Mit `slope_layer` wird eine Ebene (meist Fels) ab `slope_start` bis `slope_end` Grad über die Gewichte gelegt. `macro_variation` bricht die Wiederholung der Texturen mit großen hellen und dunklen Flecken auf.
- **Kollision.** Zur Laufzeit ein statischer Körper mit `HeightMapShape3D` (Zellgröße als Skalierung). Änderungen der Daten werden höchstens alle 0,1 s an die Physik weitergegeben. Im Editor gibt es keine Kollision.

## Grenzen

- Nur die Position des Knotens zählt, Drehung und Skalierung werden ignoriert.
- Quadratisches Gelände, ein Stück (keine Regionen, kein Nachladen). 8193 × 8193 ist die Obergrenze, praktisch sind 1025 bis 2049 sinnvoll (Hochladen bei jeder Änderung: 4 bis 16 MB).
- Der Detailmittelpunkt folgt der aktiven Kamera, im Editor der Kamera von 3D-Ansicht 1. Mit `target` lässt er sich an einen Knoten (z. B. den Spieler) binden.
- Keine Löcher (Höhlen), kein Wasser, keine Vegetation. Das sind die Stufen 3 und 4.
- Werkzeug: kein Pinsel-Bild (Alpha-Textur), kein Importieren/Exportieren von Höhenkarten per Menü (per Skript `import_heightmap`), kein Anlegen neuer Daten per Knopf (Auflösung der `BBTerrainData` im Inspektor setzen). Die Kollision wird beim Malen im Editor nicht angelegt.
- GI: ob SDFGI und VoxelGI die im Shader verschobenen Höhen sauber erfassen, ist nicht geprüft.

## Abschalten

- Im Editor-Build: `scons module_terrain_enabled=no`.
- Exportierte Spiele: Das Modul hat `can_disable_if_unused()`. Mit PR 67 (Module schalten sich selbst ab) und einem Build-Profil, das aus dem Projekt erkannt wurde (siehe `SLIM_EXPORT.md`), wird es weggelassen, wenn weder `BBTerrain` noch `BBTerrainData` im Projekt vorkommen. 2D-Spiele tragen es also nicht mit.

## Test

`tests/terrain` baut ein Gelände aus Skript-Rauschen und speichert ein Bild. Aufruf (Argumente nach `--`):

| Argument | Wirkung |
| --- | --- |
| `--out=datei.png` | Ausgabe |
| `--cam=x,y,z`, `--look=x,y,z` | Kamera |
| `--res=`, `--cell=` | Auflösung und Zellgröße |
| `--grid=`, `--levels=` | `lod_grid` und `lod_levels` |
| `--crack` | magentafarbener Hintergrund, zählt durchscheinende Pixel (Risse) |
| `--move=m` | Kamera um `m` Meter weiterbewegen und ein zweites Bild machen |
| `--ray` | prüft Physik-Strahl, `get_height_at` und `intersect_ray` gegeneinander |
| `--lifecycle` | Knoten entfernen und wieder einfügen, Daten tauschen, LOD ändern |
| `--brush` | prüft den Pinsel (Anheben, Absenken, Glätten, Flatten, Malen, Rückgängig per Region, Pinsel außerhalb) und malt einen Hügel und einen Fleck auf das Gelände |
| `--wire` | Drahtgitter (nur Forward+ und Mobile) |

In der Cloud (Software-Vulkan, lavapipe) getestet: Forward+, Mobile und Compatibility zeigen dasselbe Bild. Strahlentest: 12 von 12 Treffern, größte Abweichung 0,58 m (die Physik nutzt die Dreiecke des Höhenfelds, `get_height_at` die bilineare Höhe). Echte Grafikkarte, Bildzeit und große Geländedaten sind nicht getestet.

**Stufe 2:** Der Pinsel (`--brush`) läuft in der Cloud durch (alle Prüfungen ok, Bild: `/mnt/project-files/gelaende/pinsel-vorher-nachher.png`). Das Editor-Plugin ist kompiliert; ob Bedienung, Ring-Anzeige und Rückgängig im echten Editor so funktionieren wie geplant, ist hier nicht getestet (kein Bildschirm, keine Mausbedienung) und muss auf Noas PC angesehen werden.
