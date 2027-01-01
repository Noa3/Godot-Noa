# LOD Kit

Entfernungsstufen für Wälder und andere Mengen gleicher Objekte. Ein Modell wird einmal zu einem **Oktaeder-Impostor** gebacken (bis zu 64 Ansichten, von der oberen Halbkugel oder von allen Seiten, in einem gemeinsamen Seiten-Array). Nah am Betrachter zeichnet das Paket das echte Modell, weit weg nur noch ein Viereck mit dem passenden Bild. Dazwischen blenden beide Stufen mit einem Punktraster ineinander über, jedes Pixel gehört genau einer Stufe: keine doppelten Bäume, keine Löcher, kein Springen.

Nur GDScript und Shader, läuft in jedem Build von Godot-Noa. Nichts davon ist C#.

## Installieren

1. Im Paketmanager **LOD Kit** wählen (Ordner `res://addons/lod_kit`).
2. Einmal unter Projekt > Projekteinstellungen > Plugins **LOD Kit** einschalten. Das Plugin trägt den Shader-Parameter `lod_camera` in die Projekteinstellungen ein, damit er vor dem ersten Shader existiert.

## Benutzen

```gdscript
# 1. Die Modelle als Szenenwurzeln (MeshInstance3D und Unterknoten). Pro Variante ein Impostor.
var atlas: ImpostorAtlas = await ImpostorBaker.bake(self, [tree_a, tree_b, tree_c])
atlas.save_to("res://trees_atlas.res")        # optional: einmal backen, später laden

# 2. Der Wald: das nahe Modell mit Überblend-Material, dazu die Transformationen.
var forest := LodForest.new()
forest.atlas = atlas
forest.near_meshes = [
    LodForest.convert_mesh(mesh_a, 12.0),      # zweiter Wert: Höhe des Modells in Metern
    LodForest.convert_mesh(mesh_b, 9.0),
    LodForest.convert_mesh(mesh_c, 15.0),
]
add_child(forest)
forest.build(transforms, variants)             # Array[Transform3D], PackedInt32Array (Variante je Baum)
```

`LodForest` sortiert die Bäume in Würfel von 128 m (pro Variante und Stufe ein MultiMesh mit Sichtbarkeitsbereich) und schreibt jeden Frame die Kameraposition in `lod_camera`. Wer ohne `LodForest` zeichnet, ruft `LodGlobals.set_camera(position)` selbst auf.

| Einstellung | Bedeutung |
| --- | --- |
| `switch_start` / `switch_end` | Bereich der Überblendung für einen 25 m hohen Baum (Standard 130 / 150). Höhere Bäume wechseln später, niedrigere früher (Faktor 0,35 bis 1,6). |
| `far_start` / `far_end` | Ab hier blenden die Impostoren aus (0 = nie). |
| `chunk_size` | Seitenlänge eines Würfels. |
| `shared_impostor_batches` | Alle Modelle eines Würfels teilen sich ein Impostor-MultiMesh (ein Draw-Call je Würfel statt je Modell und Würfel). Fällt auf den Aufbau je Modell zurück, wenn der Atlas nicht passt (mehr als 64 Varianten oder mehr Seiten als `max_shared_pages`, Standard 256, das Limit von Handys und Compatibility). Gleiches Bild, gemessen. |
| `near_casts_shadows` | Das nahe Modell wirft Schatten, Impostoren nie. |
| `debug_tint` | Färbt die Impostoren rot, um zu sehen, wo sie gezeichnet werden (Taste `I` in der Demo). |

Die Beispielszene `addons/lod_kit/demo/lod_demo.tscn` backt beim Start drei Bäume (Karten mit gemaltem Blatt, keine fremden Dateien) und setzt 4000 davon über 1,6 km. Aufruf mit `--shot=bild.png` speichert ein Bild und beendet, `--tint` färbt die Impostoren, `--switch=20` verlegt den Wechsel nach vorn.

## Format (seit 1.1)

* **Vollkugel oder Halbkugel**, pro Modell: `ImpostorBaker.bake(..., {"sphere": true})` backt auch die Ansichten von unten (schwebende Inseln, alles, was man von unten sieht). Ohne die Option bleibt es bei der oberen Halbkugel (Bäume am Boden).
* **Nur nötige Ansichten**: `{"views": [maske]}` backt nur die Ansichten, aus denen die Kamera das Modell sehen kann (`ImpostorMath.views_from_positions(positionen, grid, sphere)` macht die Maske aus Kamerapositionen im Modellraum; `margin` legt einen Sicherheitsrand darum). Der Shader nimmt für eine fehlende Ansicht die nächste gebackene. Im Test (Insel, Kamera auf einem 80-Grad-Bogen) bleiben 47 % der Bilder.
* **Gemeinsames Seiten-Array**: alle Varianten teilen sich Seiten mit `page_frames` x `page_frames` Bildern; eine Nachschlagetabelle sagt, wo das Bild einer Ansicht liegt. Ein Draw-Call und ein Material für alle Modelle bleibt möglich.
* **Blockkompression**: `{"compress": Image.COMPRESS_BPTC}` (oder ETC2/ASTC für Handys) macht die Seiten etwa 4-mal kleiner, das Bild bleibt gleich.
* **Tiefe und Parallaxe**: der Alpha-Kanal der Normalen-Seiten trägt die Tiefe; der Shader verschiebt jedes Bild pro Pixel zur echten Blickrichtung (zwei Schritte). Das verdeckt den Sprung zwischen zwei Ansichten. `{"depth": false}` schaltet es aus.
* Atlanten aus Version 1.0 (eine Ebene je Variante, volle Halbkugel) laden weiter und werden gelesen wie vorher. Ebenso Atlanten aus 1.1 (ohne Streifen).

## Tight strips (since 1.2)

An impostor used to be one full quad, and every pixel of it ran the fragment shader (four pictures, parallax, relighting) before the coverage test threw most of them away. Since 1.2 the quad is drawn as eight horizontal strips, each only as wide as the object is there.

* **Baker**: `ImpostorBaker.bake` renders the silhouette of the object the way the impostor quad sees it (camera facing the object, up = world up) from the corners, edge middles and middle of every patch of four neighbouring views, and stores per patch and band the columns it covers (`strips` in the atlas: 8 bands, 2 bytes each; `{"strips": false}` leaves it out). Atlases from before 1.2 have no records and are drawn with the full quad.
* **Shader**: the vertex shader looks up the patch it blends, moves the corners of its strip to those columns and adds a margin for the filtering of the mip level (from the size on the screen) and a small slack (`strip_slack`). The picture is the same; only pixels that the coverage test would have thrown away are not rasterized. The strip keeps the full width where the silhouette is not known to match: looking straight down or up, a tilted instance (only yaw is followed), a hemisphere impostor seen from below the horizon. The silhouette is rendered at twice the frame size and every pixel with any alpha counts, so thin features (trunks, single roots, card edges) cannot fall between the samples.
* **Only for large impostors**: a strip mesh has 32 vertices instead of 4, and a small impostor has few pixels to save. `LodForest.tight_min_pixels` (default 64, the side of the quad on the screen) draws impostors below that size with the plain quad: every chunk then has two MultiMeshes, and the vertex shader collapses each instance in the one that is not its own (`strip_min_px`). So that the collapsed instances do not cost vertex work either, `LodForest` sets the visibility ranges of the two nodes from the camera's focal length (`_process`): far chunks draw only the plain quads, near chunks only the strips, and only the band around the limit draws both. 0 = strips at every size.
* **Switches**: `LodForest.tight_impostors` (default on, needs an atlas with strips), `LodForest.tight_min_pixels`, and `ImpostorAtlas.make_material(band, tight, parallax_min_pixels, strip_min_pixels)` with `ImpostorAtlas.make_strip_mesh(bands)` when you draw without a forest.
* **Parallax for small impostors**: `LodForest.parallax_min_pixels` (default -1 = automatic: 24 for an atlas baked with strips, so new forests, and 0 = always on for older atlases, whose scenes keep their picture; 0 forces it on) fades the parallax step out for impostors smaller than this on the screen: full from this size, none below half of it. It changes the picture of impostors below the threshold a little; with 24 px, impostors of 24 px and more are untouched, 16 px quads differ in 6 % of their pixels (mean 0.026). On the test PC (20000 trees, 1080p) strips from 64 px plus this fade take the iGPU from 68 to 57 ms and the RTX 5090 from 0.65 to 0.59 ms. `tests/parallax_cutoff.gd` measures the difference (quad of 16 to 128 px, 24 random directions each, pine and sparse canopy, plain quad): with a threshold of 40 px, impostors of 40 px and more are untouched, at 32 px 2.9 % of the drawn pixels differ by more than 0.1 (mean difference 0.015), at 24 px 5.6 % (0.027); 16 px and smaller about 5 % (0.017).
* **Debug**: `LodForest.debug_full_width_strips` draws strips of the full width (same triangles, no cut): a pixel that differs from that picture is a real cut, one that differs only from the plain quad is rounding of the mip level along a triangle edge. The material parameter `show_area = 1` colours every rasterized pixel of the impostors white, before any discard; count them to see what the strips save.
* **Level switch**: the fade between the model and the impostor is a function of the distance alone (no state), so a camera that shakes at the threshold only moves the dither by a fraction of the fade range; there is nothing to flicker, and a hysteresis buffer would only add state.
* **Mip levels and thin foliage**: `{"alpha_mips": true}` raises the alpha of the smaller mip levels so that foliage keeps its coverage (off by default; the test canopy of solid leaf blobs keeps 94 % of its area at level 3 without it).

Tests: `tests/strip_test.gd` (strips against strips of the full width and against the plain quad from 30 directions per instance, straight above and below included, 3.6 to 120 radii away, rotated and scaled instances, pine, sparse alpha-tested canopy, floating island; also the split build with `tight_min_pixels`; counts the rasterized pixels; passes in Forward+, Mobile and Compatibility in the cloud), `tests/parallax_cutoff.gd` (picture difference of the parallax fade), `tests/run_strip_bench.sh` (GPU time of six modes on a machine with a GPU).

## Grenzen

* Gebacken werden StandardMaterial3D-Oberflächen (Albedo, Farbe, Alpha-Scissor, Normal-Map). Eigene Shader müssen über den Parameter `material_converter` von `ImpostorBaker.bake` in ein Aufnahme-Material übersetzt werden.
* Ohne `compress` ist der Atlas unkomprimiert: etwa 10 MB pro Variante bei 8 x 8 Ansichten mit 128 Pixeln. Er gehört nicht ins Repository, sondern wird gebacken oder als `.res` gespeichert.
* Höchstens 64 Varianten pro Atlas.
* Die Impostoren schwingen nicht im Wind und werfen keinen Schatten.
* Das nahe Material (`lod_near.gdshader`) kann Albedo-Textur, Normal-Map, Roughness, Metallic, Vertexfarbe und Alpha-Scissor. Mehr nicht.

## Herkunft

Die Mathematik und die Shader stammen aus einem eigenen Spiel des Autors und sind hier allgemein neu geschrieben, ohne Abhängigkeit von dessen Beleuchtung, Wind oder Daten. Kein Code und keine Dateien von Dritten.

## Prüfen

```
godot --headless --path misc/noa/packages/lod_kit -s tests/run.gd
```

Die schwebende Insel (Ansicht von oben, von der Seite, von unten; dünne Ansichten; Kompression) braucht einen Renderer, Software-Vulkan reicht:

```
godot --rendering-driver vulkan --path misc/noa/packages/lod_kit -s tests/island_test.gd -- --out=/tmp/island
```

`tests/forest_test.gd` prüft, dass der gemeinsame Aufbau von `LodForest` pixelgleich zum Aufbau je Modell zeichnet. `tests/run_gpu_bench.sh` misst Draw-Calls, CPU-/GPU-Zeit und Überzeichnung für 10 und 50 Modelle in Forward+, Mobile und Compatibility (auf einem Rechner mit GPU).

Gibt `RESULT: PASS` aus. Das prüft die Rechenseite (Ansichtsrichtungen und ihre Umkehrung, Bänder und Raster, Kameraausrichtung). Was die Grafikkarte zeichnet, prüft man mit der Demo-Szene.
