# Wetter auf Oberflächen (SurfaceWeather)

Ein Knoten, der alle Meshes unter sich nass oder verschneit macht: dunklere, glänzende Flächen, spiegelnde Pfützen mit Regenringen und Schnee, der auf nach oben zeigenden Flächen liegt.

## Benutzen

1. Knoten `SurfaceWeather` als Kind des Knotens anlegen, der das Level enthält (oder `target` auf einen anderen Knoten setzen).
2. `wetness` und `snow` (0 bis 1) einstellen, oder im Spiel `transition_to(nass, schnee, sekunden)` aufrufen.
3. Meshes, die trocken bleiben sollen (Innenräume), in die Gruppe `weather_exempt` legen.

## Wie es funktioniert

Der Knoten setzt auf jedem Mesh das `material_overlay` (eine zweite, durchscheinende Lage). Die Materialien der Meshes bleiben unverändert und können beliebig sein. Hat ein Mesh schon ein eigenes Overlay (zum Beispiel ein `SurfaceLayerMaterial`), hängt der Knoten das Wetter als letzte Lage an dessen `next_pass`-Kette: Moos und Schnee zeigen sich dann zusammen, und am Ende des Wetters wird die Lage wieder entfernt. Das Wetter hat `render_priority` 1, damit es über den Schichten des Entwicklers liegt. Die Maske für Schnee und Pfützen entsteht aus der Weltposition und der Flächenrichtung, es werden keine Texturen oder UVs gebraucht.

- Läuft in Forward+, Mobile und Compatibility.
- Sind `wetness` und `snow` 0, wird das Overlay von den Meshes genommen: ein trockenes Level kostet nichts (Bild ist pixelgleich zu einem Level ohne den Knoten).
- Nur im Spiel, nicht im Editor, damit nichts in die Szene gespeichert wird.
- Kosten sonst: ein zusätzlicher Durchlauf pro Mesh. Auf schwachen Karten Overlay nur für wichtige Meshes verwenden (`target` auf einen kleineren Knoten).

## Modul entfernen

`modules/weather`. Mit `module_weather_enabled=no` ist es nicht im Build. Mit der Build-Profil-Erkennung (PR 67) lässt ein Slim-Export es von selbst weg, wenn das Projekt den Knoten nicht nutzt.

## Test

`tests/weather`, Argumente `--wet=`, `--snow=`, `--off`, `--fade`, `--out=`. Geprüft mit Software-Vulkan und Software-OpenGL (Forward+, Mobile, Compatibility): trocken, nass 0,3 und 0,8, Schnee 0,4 bis 1,0, nass mit Schnee, Übergang mit `transition_to`. Nicht geprüft: echte GPU, Bildzeit bei vielen Meshes, MultiMesh-Gras.

## Grenzen

- Kein Regen oder Schneefall (Partikel, Ton), das ist ein eigener Baustein.
- Das Overlay kennt die Normalmap des Materials nicht: Schnee und Wasser folgen der Mesh-Form, nicht der Oberflächenstruktur.
- Schnee hat keine Dicke (kein Verschieben der Geometrie).
- Das Overlay wirft keine Schatten.
