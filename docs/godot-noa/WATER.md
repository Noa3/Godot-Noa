# Wasser (BBWater)

Ein Wasserkörper als eigenes, abschaltbares Modul (`modules/water`): Wellen, Tiefenfarbe, Brechung, Spiegelung des Himmels, Schaum und Nebel unter Wasser. Bestehende Projekte ändern sich nicht, solange kein `BBWater`-Knoten in einer Szene steht.

## Benutzen

Einen `BBWater`-Knoten in die Szene stellen. Die Position des Knotens ist die Wasserhöhe (nur die Position zählt, der Knoten sollte aufrecht bleiben). `size` und `subdivisions` bestimmen die Fläche und die Feinheit des Gitters: Die Wellen entstehen durch Verschieben der Gitterpunkte, die Zellen sollten deshalb kleiner als die halbe `wave_length` sein (sonst zeigt der Inspektor eine Warnung).

- **Meer:** `follow_camera` an. Das Gitter folgt der Kamera in ganzen Zellen, die Punkte bleiben in der Welt an ihrem Platz, die Wellen schwimmen nicht. Mit `size` 400 m und 256 Unterteilungen sieht ein Stück wie ein endloses Meer aus.
- **Wellen:** bis zu vier Lagen (`wave_count`), jede kürzer, kleiner und in leicht anderer Richtung als die vorige. `wave_amplitude`, `wave_length`, `wave_speed` (1 = echte Tiefwassergeschwindigkeit), `wave_steepness` (0 = Sinus, nahe 1 = spitze Kämme), `wave_direction`, `wave_spread`. Dazu kleine Kräuselungen (`detail_strength`, `detail_scale`), die nur das Licht ändern.
- **Farbe:** `shallow_color`, `deep_color`, `depth_fade` (Tiefe, bei der es von flach nach tief wechselt), `clarity` (wie weit man durchsehen kann; Rot wird zuerst verschluckt, tiefer Meeresboden wirkt blau), `refraction_strength`, `roughness`.
- **Schaum:** an der Küste und an Objekten im Wasser (aus der Tiefe berechnet, `foam_distance`) und auf den Wellenkämmen (`foam_crest`).
- **Unter Wasser:** Ist die Kamera unter der Oberfläche, bekommt der Bildschirm Nebel in der Wasserfarbe (`underwater_effect`, `underwater_density`), die Oberfläche von unten ist eine dunkle, getönte Fläche.
- **Schwimmen:** `get_height_at(welt_position)` gibt die gezeichnete Höhe zurück (die Wellen laufen mit denselben Zahlen auch auf der CPU, inklusive der seitlichen Verschiebung der Kämme), `NAN` außerhalb. `is_point_underwater(punkt)`, `is_camera_underwater()`.

## Technik

- Gerstner-Wellen im Vertex-Shader, die Wellenzahlen kommen als Uniform-Felder aus C++ (dieselben Zahlen für `get_height_at`).
- Die Zeit der Wellen (`wave_time`) läuft im Knoten selbst, nicht mit `TIME`, damit CPU und GPU gleich sind. Man kann sie setzen.
- Tiefe und Brechung: `hint_depth_texture` und `hint_screen_texture`. Die Brechung zeigt nie etwas, das vor dem Wasser liegt. Die Wasserfläche wird in der Transparenz-Stufe gezeichnet.
- Unter Wasser: ein bildschirmfüllendes Dreieckspaar mit Tiefen-Nebel, nur sichtbar, wenn die Kamera unter der Oberfläche ist.
- Kein Schattenwurf der Wasserfläche. Der Shader unterscheidet Compatibility und die anderen Renderer nur bei der Tiefenrekonstruktion.

## Grenzen

- Nur ein rechteckiger Wasserkörper, kein Fluss mit Strömung, keine Wasserfälle, kein Kaustik-Licht auf dem Boden, keine Wechselwirkung (Wellen von Objekten).
- Kein Wasser im Wasser: zwei `BBWater` übereinander lesen sich gegenseitig nicht als Boden.
- Die Reflexion kommt aus dem Himmel und den Reflexionssonden, nicht aus dem Bildschirm (keine Spiegelung von Objekten, solange keine ReflectionProbe da ist).
- Pfadverfolgung (Path Tracing): nicht getestet. Die Fläche liest Bildschirm- und Tiefentextur und gehört zu den Dingen, die dort vermutlich fehlen oder anders aussehen.
- Compatibility-Renderer: der Test zeigt dort das ganze Bild heller (auch ohne Wasser, bekannter Unterschied des Test-Aufbaus), das Wasser selbst läuft.
- Am Rand des Gitters (ohne `follow_camera`) hört das Wasser hart auf.
- Kosten: ein Gitter (zum Beispiel 256 × 256 Zellen, etwa 130 000 Dreiecke) mit vier Wellenlagen im Vertex-Shader und einmal Lesen von Bildschirm- und Tiefentextur im Pixel-Shader. Bildzeit auf echter Grafikkarte ist nicht gemessen.

## Abschalten

Im Editor-Build: `scons module_water_enabled=no`. Exportierte Spiele: das Modul hat `can_disable_if_unused()` und wird mit PR 67 (Build-Profil aus dem Projekt) weggelassen, wenn kein `BBWater` im Projekt vorkommt.

## Test

`tests/water` baut eine Bucht (schräger Strand, Fels, Pfahl) mit Wasser. Argumente nach `--`: `--out=`, `--cam=x,y,z`, `--look=x,y,z`, `--time=` (Wellenzeit), `--calm` (keine Wellen), `--under` (Kamera unter Wasser), `--follow` (Meer), `--nowater` (Vergleich), `--check` (Zahlen).

`--check` (alle ok): eine Welle ohne Steilheit ist ein Sinus, größter Fehler gegen die Formel 4e-7 m; mit vier Lagen bleibt die Höhe innerhalb der Summe der Amplituden und die Fläche ist stetig (größter Sprung 0,14 m auf 0,1 m Weg); die Zeit bewegt die Wellen; außerhalb `NAN`; unter/über Wasser stimmt.

In der Cloud (Software-Vulkan und Software-OpenGL) gerendert: Forward+, Mobile und Compatibility, über und unter Wasser, mit Wellen und ohne. Forward+ und Mobile zeigen dasselbe Bild. Bilder: `/mnt/project-files/gelaende/wasser-wellen.png`, `wasser-unter-wasser.png`. Nicht geprüft: echte Grafikkarte, Bildzeit, SDFGI/VoxelGI mit Wasser, Zusammenspiel mit Nebel und Volumetric Fog, Pfadverfolgung, Editor-Ansicht (Wellen laufen im Editor mit).
