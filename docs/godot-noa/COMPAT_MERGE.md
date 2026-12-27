# Compatibility: gleiche Objekte mit einem Aufruf zeichnen

Der Compatibility-Renderer (OpenGL) zeichnet jedes Objekt mit einem eigenen Zeichenaufruf und schreibt vorher rund 40 Shader-Werte (Transform, Lichtindizes, ...). Bei vielen gleichen Objekten (Bäume, Kisten, Laternen) ist das die Hauptlast der CPU. Forward+ und Mobile fassen solche Objekte schon zusammen (Mobile seit PR 169).

Standard: **aus** (`rendering/limits/opengl/merge_identical_instances`, braucht Neustart). Bestehende Projekte sehen genauso aus wie vorher.

## Was zusammengefasst wird

Aufeinanderfolgende Elemente der sortierten Zeichenliste, die in allem gleich sind außer dem Transform: gleiches Mesh (Fläche, LOD), gleiches Material und Shader, gleiche Flags (z. B. ungleichmäßige Skalierung), gleiche Spiegelung, gleiche Layer-Maske, gleiche Lichtindizes (Omni, Spot, Fläche). Die Transforms landen in einem Puffer im Format eines MultiMesh (3 Zeilen je 4 Werte), der Shader nimmt die vorhandene Instanzierungs-Variante, `WORLD_TRANSFORM` ist die Einheitsmatrix. Das gilt für Farb-, Tiefen-, Transparenz- und Schattendurchgang.

Immer einzeln gezeichnet werden: Objekte mit Skelett oder Blendshapes, Lightmap-Captures (SH-Proben), Reflexionssonden, Decals, Schatten werfenden Punktlichtern (eigene Durchgänge), MultiMesh und Partikel, der Bewegungsvektor-Durchgang, und Materialien, deren Shader `MODEL_MATRIX`, `MODEL_NORMAL_MATRIX`, `NODE_POSITION_WORLD`, `NODE_POSITION_VIEW` oder `INSTANCE_ID` liest (das Fragment-Programm kennt die Instanzdaten nicht, `INSTANCE_ID` würde sich ändern). Höchstens 4096 Objekte pro Aufruf.

Code: `drivers/gles3/rasterizer_scene_gles3.cpp` (`_render_list_template`, `_can_merge_instance`, `_instances_can_merge`), Shader-Flag `uses_object_data` in `drivers/gles3/storage/material_storage.cpp`. Shader: `drivers/gles3/shaders/scene.glsl` (nur Varianten mit Lightmap, siehe unten).

## Objekte mit Lightmap

Objekte mit gebackener Lightmap werden im Farbdurchgang zusammengefasst, wenn sie dieselbe Lightmap (dieselbe LightmapGI-Instanz, also Textur und Einstellungen) benutzen. Slice und UV-Rechteck sind je Objekt verschieden und reisen als Instanzdaten mit: der Instanzpuffer hat dann 16 statt 12 Werte je Objekt, die vier Werte des Rechtecks tragen in den drei unteren Mantissenbits je 3 Bit des Slice (12 Bit, bis 4095). Der Vertex-Shader gibt Slice und Rechteck als flache Werte an das Fragment-Programm weiter (sie sind sonst Uniforms; Einzelobjekte setzen weiter die Uniforms). Passt ein Rechteck nicht verlustfrei (untere Bits nicht null, etwa bei Atlas-Größen, die keine Zweierpotenz sind) oder ist der Slice größer als 4095, wird das Objekt einzeln gezeichnet, das Bild bleibt also exakt. Szenen ohne Lightmap sind nicht betroffen (gleiche Puffergröße, Shader-Varyings gibt es nur in Lightmap-Varianten).

Weil der Sortierschlüssel die Lightmap nicht enthält, werden Elemente mit gleichem Schlüssel nach der Sortierung nach Lightmap gruppiert (stabil, nur wenn die Szene Lightmaps hat und das Zusammenfassen an ist), sonst würde die Cull-Reihenfolge die Läufe zerschneiden. Das ändert nur die Reihenfolge bei gleichem Schlüssel (wie beim Radix-Sort, PR 554).

Gemessen (`tests/lightmap_batching`, 1300 Objekte, Software-OpenGL, aus -> an, Bild pixelgleich, Lightmap-Schicht je Objekt in anderer Farbe): eine Lightmap 1300 -> 34, 5 Lightmap-Texturen 1300 -> 170, 20 (je Raum) 1300 -> 587, ohne Lightmap 1300 -> 34. Bei einer Lightmap-Textur je Objekt bleibt es bei 1300 (verschiedene Texturen). Ein Einzelpixel im Fall "eine Textur je Objekt" unterscheidet sich durch die geänderte Reihenfolge gleicher Schlüssel.

## Gemessen (Software-OpenGL, llvmpipe, 1280 x 720)

Zeichenaufrufe pro Bild (Haupt / Schatten), aus -> an:

| Szene | Haupt | Schatten |
|---|---|---|
| 2000 Objekte, 4 Meshes, 8 Materialien | 1356 -> 78 | 1603 -> 277 |
| 2000 gleiche Objekte | 1355 -> 3 | 1606 -> 10 |
| 500 Objekte + 50 Lichter | 498 -> 142 | 545 -> 213 |
| gemischte Szene (400 Objekte) | 506 -> 469 | 378 -> 337 |
| 1500 Kisten, Sonne 4 Stufen, ungleichmäßig skaliert | | 519 -> 10 |

Bilder mit "an" und "aus" sind in allen geprüften Szenen **pixelgleich** (größter Unterschied 0): many_meshes, same_mesh, lights, mixed, moving (alle bewegt), transparent, shadow_lights und die Sonnen-Szene aus `tests/far_shadow_reuse`.

CPU-Zeit: auf Software-OpenGL zählt die Rasterisierung mit, daher sind die Zeiten dort nicht aussagekräftig. Die Zeit pro Aufruf auf echter Hardware (Treiber) fehlt noch und ist der eigentliche Gewinn.

## Prüfen

```
godot --rendering-method gl_compatibility --path tests/renderer_budget -- --scenario=many_meshes --count=2000 --out=/tmp/off.png
# mit limits/opengl/merge_identical_instances=true in project.godot ([rendering]) wiederholen, Bilder vergleichen
```

## Offen

- Zeit auf echter GPU und auf Handy/Web (WebGL 2 nutzt denselben Weg).
- Objekte mit Lichtindizes, die sich gerade unterscheiden, bilden getrennte Läufe; ein Sortierschlüssel, der die Lichter mit einbezieht, würde mehr Läufe bringen.
- Reflexionssonden und Decals könnten mit Instanzdaten unterstützt werden.

## Kurze Läufe und Puffer (nach dem PC-Test mit 40 Lichtern)

Der erste PC-Test (RTX 5090, 40 farbige Lichter) war mit Zusammenfassen langsamer (CPU 3,70 gegen 2,56 ms): viele kurze Läufe, und jeder Lauf legte einen eigenen Puffer an (`glBufferData`) und wechselte auf die Instanzierungs-Variante des Shaders und zurück. Jetzt:

- Vor dem ersten Zeichenaufruf eines Durchgangs werden die Transforms aller zusammenfassbaren Objekte in **einen** Puffer geschrieben (in Elementreihenfolge, ein `glBufferData`), danach wird nur noch gezeichnet: ein Lauf ist ein Bereich dieses Puffers (Attribut-Zeiger mit Byte-Offset). Es wird also nie zwischen Zeichenaufrufen in einen Puffer geschrieben, den frühere Aufrufe noch lesen (Treiber-Wartezeit oder interne Kopie, besonders in WebGL).
- Läufe kürzer als `rendering/limits/opengl/merge_min_run_length` (Standard 4, 2 bis 64) werden einzeln gezeichnet. Der Wert 4 ist eine Schätzung; auf dem PC mit 2, 4 und 8 vergleichen (`override.cfg`).
- Test: `tests/renderer_budget --scenario=lights --count=40`. Cloud (nur Zählung): Aufrufe aus 536, an mit Länge 4: 536, mit Länge 2: 409; Bilder pixelgleich in allen Szenen.
