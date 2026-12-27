# Gelände (BBTerrain)

Stufe 1 des Geländes: ein Höhenfeld mit Detailstufen (LOD), vier Texturen pro Punkt, Steigungsregel und Kollision. Stufe 2 ergänzt das Malwerkzeug im Editor, Stufe 3 (dieser Stand) die Vegetation (`BBTerrainFoliage`). Das Konzept steht in `TERRAIN_KONZEPT.md` im Projektordner.

Das Gelände ist ein eigenes, abschaltbares Modul (`modules/terrain`). Bestehende Projekte ändern sich nicht, solange kein `BBTerrain`-Knoten in einer Szene steht.

## Die Klassen

- **`BBTerrainData`** (Resource): die Höhen (ein Float pro Punkt) und vier Texturgewichte (RGBA, je ein Byte pro Punkt). Punkt `(x, z)` liegt bei `(x * cell_size, Höhe, z * cell_size)`. Mit `resolution = 513` und `cell_size = 2` ist das Gelände 1024 m breit. Speichern am besten als `.res` (die Textform `.tres` schreibt jede Höhe als Text).
- **`BBTerrain`** (Node3D): zeichnet die Daten, bringt die Textur-Ebenen mit und legt zur Laufzeit die Kollision an.
- **`BBTerrainFoliage`** (Node3D, Kind eines `BBTerrain`): lässt Gras, Büsche oder Bäume auf dem Gelände wachsen (siehe unten).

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

## Vegetation (Stufe 3)

`BBTerrainFoliage` als Kind von `BBTerrain` einfügen (oder per `terrain_path` auf eines zeigen) und ein `mesh` zuweisen. Pro Pflanzenart ein Knoten, zum Beispiel einer für Gras auf Ebene 0 und einer für Bäume auf Ebene 1.

- **Wo es wächst:** `layer` (0 bis 3, -1 überall): nur dort, wo diese Textur-Ebene gemalt ist; das gemalte Gewicht skaliert die Dichte, unter `min_layer_weight` wächst nichts. Dazu `max_slope` (Grad), `min_height`/`max_height`. Wer mit dem Pinsel eine Ebene malt, sieht die Pflanzen danach wachsen (kurz verzögert).
- **Wie viele:** `density` (Pflanzen pro m²), zufällige Größe (`scale_min`/`scale_max`), Drehung (`random_yaw`), Neigung mit dem Boden (`align_to_normal`, 0 für Bäume, 1 für Gras), `seed`. Dieselben Einstellungen ergeben immer dieselben Pflanzen. Es wird nichts in der Szene gespeichert.
- **Entfernung:** Die Pflanzen entstehen in Quadraten (`chunk_size`, 32 m) um die Kamera, je ein MultiMesh. Weiter als `draw_distance` gibt es nichts (die Quadrate werden gar nicht erst erzeugt, und beim Entfernen verworfen), am Rand blendet es gerastert aus (`fade_margin`). Ab `near_distance` kann ein einfacheres `far_mesh` (z. B. ein Billboard) mit `far_density_factor` der Pflanzen benutzt werden; es sind dieselben Pflanzen wie nah, nur weniger davon, nichts springt. Pro Bild entstehen höchstens `max_chunks_per_frame` Quadrate, damit schnelle Kamerafahrten nicht ruckeln.
- **Wind:** `wind_enabled` schaltet ein eingebautes Material an (`albedo_texture`, `albedo_color`, `alpha_scissor`), das die Pflanze mit der Höhe über der Wurzel zunehmend schwingen lässt (`wind_strength`, `wind_speed`, `wind_scale`, `wind_height`). Wer ein eigenes Material will, setzt `material_override` (zum Beispiel einen eigenen ShaderMaterial mit Wind). Ohne beides behält das Mesh seine eigenen Materialien.
- **Schatten:** `shadow_mode` (Standard aus). Gras wirft sinnvollerweise keine Schatten, Bäume schon.
- **Kosten:** eine Zeichenanweisung pro sichtbarem Quadrat; die Zahl der Quadrate steigt mit dem Quadrat der `draw_distance`. Gras mit 1,5 Pflanzen pro m² und 160 m Sichtweite sind mehrere zehntausend Instanzen. Das Erzeugen eines Quadrats geschieht auf der CPU (für 32 m und 1,5 pro m² etwa 1500 Pflanzen). Bildzeit auf echter Grafikkarte ist nicht gemessen.

Aus der Pflanzenart ein eigenes Billboard als `far_mesh` bauen, Bäume mit mehreren Detailstufen (BBMesh) und Kollision der Bäume sind noch nicht dabei.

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
- Keine Löcher (Höhlen), kein Wasser. Das ist Stufe 4 (und das Wasser ein eigenes Modul).
- Vegetation: keine Kollision für Bäume, kein automatischer Fern-Ersatz (das `far_mesh` bringt man selbst mit), kein Malen einzelner Pflanzen (nur über die Textur-Ebenen und die Regeln), Wind nur im eingebauten oder eigenen Material, nicht in der Mesh-Datei.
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
| `--foliage` | lässt Gras (mit Wind) und Bäume wachsen und prüft Anzahl, gleiche Pflanzen nach `refresh`, Steigungsregel, Ebenenregel, Malen ändert die Pflanzen, Dichte 0 |
| `--wire` | Drahtgitter (nur Forward+ und Mobile) |

In der Cloud (Software-Vulkan, lavapipe) getestet: Forward+, Mobile und Compatibility zeigen dasselbe Bild. Strahlentest: 12 von 12 Treffern, größte Abweichung 0,58 m (die Physik nutzt die Dreiecke des Höhenfelds, `get_height_at` die bilineare Höhe). Echte Grafikkarte, Bildzeit und große Geländedaten sind nicht getestet.

**Stufe 2:** Der Pinsel (`--brush`) läuft in der Cloud durch (alle Prüfungen ok, Bild: `/mnt/project-files/gelaende/pinsel-vorher-nachher.png`). Das Editor-Plugin ist kompiliert; ob Bedienung, Ring-Anzeige und Rückgängig im echten Editor so funktionieren wie geplant, ist hier nicht getestet (kein Bildschirm, keine Mausbedienung) und muss auf Noas PC angesehen werden.

**Stufe 3:** `--foliage` läuft in der Cloud in Forward+, Mobile und Compatibility durch (alle Prüfungen ok); die Pflanzen sehen in allen drei gleich aus. Bild: `/mnt/project-files/gelaende/vegetation-forward.png`. Nicht geprüft: echte Grafikkarte, Bildzeit, große Dichten, Verhalten im Editor mit Malen (Neuaufbau beim Malen ist auf 0,3 s nach der letzten Änderung gedrosselt).
