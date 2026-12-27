# Wetter auf Oberflächen (SurfaceWeather)

Ein Knoten, der alle Meshes unter sich nass oder verschneit macht: dunklere, glänzende Flächen, spiegelnde Pfützen mit Regenringen und Schnee, der auf nach oben zeigenden Flächen liegt.

## Benutzen

1. Knoten `SurfaceWeather` als Kind des Knotens anlegen, der das Level enthält (oder `target` auf einen anderen Knoten setzen).
2. `wetness` und `snow` (0 bis 1) einstellen, oder im Spiel `transition_to(nass, schnee, sekunden)` aufrufen.
3. Optional: `clouds` auf die `CloudLayer` des Himmels setzen (siehe `CLOUDS.md`): `wetness` und `snow` heben dann deren `weather_boost` an, der Himmel zieht zu.
4. Meshes, die trocken bleiben sollen (Innenräume), in die Gruppe `weather_exempt` legen.

## Wie es funktioniert

Der Knoten setzt auf jedem Mesh das `material_overlay` (eine zweite, durchscheinende Lage). Die Materialien der Meshes bleiben unverändert und können beliebig sein. Hat ein Mesh schon ein eigenes Overlay (zum Beispiel ein `SurfaceLayerMaterial`), bekommt dieses Mesh eine private Kopie der `next_pass`-Kette des Entwicklers, mit dem Wetter als letzter Lage: Moos und Schnee zeigen sich dann zusammen. Das Material des Entwicklers selbst wird nie verändert. Teilen sich Meshes außerhalb des `target` dasselbe Overlay-Material, bleiben sie trocken. Endet das Wetter (oder verlässt das Mesh das `target`), bekommt das Mesh sein ursprüngliches Overlay zurück. Ändert der Entwickler das Original während das Wetter läuft (Farbe, Parameter, Shader), wird die Kopie nachgeführt (Abgleich einmal pro Frame, nur solange Kopien existieren; Ändert sich der Aufbau der Kette, wird die Kopie neu gebaut). Das Wetter hat `render_priority` 1, damit es über den Schichten des Entwicklers liegt. Die Maske für Schnee und Pfützen entsteht aus der Weltposition und der Flächenrichtung, es werden keine Texturen oder UVs gebraucht.

- Läuft in Forward+, Mobile und Compatibility.
- Sind `wetness` und `snow` 0, wird das Overlay von den Meshes genommen: ein trockenes Level kostet nichts (Bild ist pixelgleich zu einem Level ohne den Knoten).
- Nur im Spiel, nicht im Editor, damit nichts in die Szene gespeichert wird.
- Kosten sonst: ein zusätzlicher Durchlauf pro Mesh. Auf schwachen Karten Overlay nur für wichtige Meshes verwenden (`target` auf einen kleineren Knoten).

## Modul entfernen

`modules/weather`. Mit `module_weather_enabled=no` ist es nicht im Build. Mit der Build-Profil-Erkennung (PR 67) lässt ein Slim-Export es von selbst weg, wenn das Projekt den Knoten nicht nutzt.

## Test

`tests/weather`, Argumente `--wet=`, `--snow=`, `--off`, `--fade`, `--reparent`, `--shared`, `--out=`. Geprüft mit Software-Vulkan und Software-OpenGL (Forward+, Mobile, Compatibility): trocken, nass 0,3 und 0,8, Schnee 0,4 bis 1,0, nass mit Schnee, Übergang mit `transition_to`. `--reparent` entfernt den Knoten mit `remove_child` und fügt ihn wieder ein: danach tragen wieder alle 8 Meshes das Overlay (vorher 0 von 8, Fehler im PC-Test). `--shared` prüft zwei Meshes mit demselben Overlay-Material, nur eines im `target`: das andere und das gemeinsame Material bleiben unverändert (`next_pass` leer), die Kopie folgt einer Farbänderung des Originals, und nach dem Wetter hat das Mesh das Original zurück. Nicht geprüft: MultiMesh-Gras.

## Kosten

Gemessen auf Noas PC (RTX 3080, 3 Renderer, Szene mit 1500 Meshes): etwa +0,3 bis +0,5 ms, solange nass oder Schnee größer als 0 ist. Bei trockenem Wetter ist das Overlay abgenommen und das Bild pixelgleich wie ohne den Knoten, es kostet nichts.

## Grenzen

- Kein Regen oder Schneefall (Partikel, Ton), das ist ein eigener Baustein.
- Das Overlay kennt die Normalmap des Materials nicht: Schnee und Wasser folgen der Mesh-Form, nicht der Oberflächenstruktur.
- Schnee hat keine Dicke (kein Verschieben der Geometrie).
- Das Overlay wirft keine Schatten.
- **Pfadverfolgung (Path Tracing):** Mit dem Standard `rendering/pathtracing/max_transparency_layers = 4` fehlen Nässe und Schnee ganz, weil die Pfadverfolgung nur das erste Material eines Meshes kennt und die Raster-Überlagerung auslässt (`material_overlay` und `next_pass` sind davon betroffen). Behelf: `max_transparency_layers = 0`; dann erscheinen sie wie im Raster (auf der RTX 3080 gemessen: Unterschied zum trockenen Bild 30,6 bei Nässe und 63,7 bei Schnee, mit Budget 4 kein Unterschied). Der Pfadverfolgungs-Thread baut zuerst eine Warnung und dann die eigentliche Lösung (Flächen ohne `rt_base_pass` rastern und über das pfadverfolgte Bild legen); dieser Punkt wird dann zu „behoben“.
