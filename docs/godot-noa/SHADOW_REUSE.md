# Ferne Sonnen-Schatten wiederverwenden

Eine Sonne (`DirectionalLight3D`) mit 4 Schattenstufen zeichnet jedes Bild alle Stufen neu. Die ferne Stufen enthalten die meisten Objekte, ändern sich aber fast nie: Häuser, Bäume und Gelände stehen still, und die Kamera bewegt sich im Verhältnis zur Größe der Stufe kaum. Diese Einstellung zeichnet solche Stufen nicht jedes Bild, sondern legt eine Kopie ab und kopiert sie zurück.

Standard: **aus**. Bestehende Projekte sehen genauso aus wie vorher.

## Einstellungen

Projekteinstellungen unter `rendering/lights_and_shadows/directional_shadow/reuse_far_splits/`:

| Einstellung | Standard | Bedeutung |
|---|---|---|
| `enabled` | aus | Schalter. Nur Forward+ und Mobile, Compatibility ignoriert es. |
| `first_split` | 2 | Erste Stufe, die wiederverwendet werden darf (0 ist die nächste). Standard: die dritte und vierte Stufe. |
| `max_camera_shift` | 0,04 | Wie weit die Kamera wandern darf (Anteil der Stufenbreite), bis die Kopie ersetzt wird. |
| `max_age_frames` | 16 | Spätestens nach so vielen Bildern wird die Stufe neu gezeichnet, auch wenn sich nichts geändert hat. |

Kosten: eine zusätzliche Schattenkarte pro wiederverwendeter Stufe (bei 4096 Pixel Atlas und 4 Stufen je 2048 x 2048, also 16 MB bei 32 Bit oder 8 MB bei 16 Bit).

## So funktioniert es

1. **Kopie und Gültigkeit.** Wird eine ferne Stufe gezeichnet, merkt sich der Culling-Teil (`renderer_scene_cull.cpp`) ihre Kamera (Projektion und Transform) und einen Schlüssel aus allen Schattenwerfern darin: Summe aus Hash(Instanz, `shadow_revision`). `shadow_revision` zählt hoch, sobald eine Instanz aktualisiert wird (bewegt, anderes Mesh, anderes Material, ein-/ausgeblendet). Danach kopiert der Renderer die Stufe aus dem Atlas in eine eigene Textur am Licht (`LightStorage::directional_shadow_copy_*`).
2. **Wiederverwendung.** In den nächsten Bildern bleibt die Stufe bei der alten Kamera, solange die neue Kamera nicht weiter als `max_camera_shift` davon weg ist und Lichtrichtung, Größe und Entfernungen gleich sind. Der Schlüssel der Schattenwerfer wird neu berechnet. Ist er gleich und die Kopie jünger als `max_age_frames`, wird die Kopie vor dem Hauptpass zurück in den Atlas kopiert statt gezeichnet. Das Licht benutzt dafür die gespeicherte Matrix der Stufe, nicht die der aktuellen Kamera (der Shader rechnet die aktuelle Kamera selbst hinein).
3. **Bewegte Objekte.** Ändert sich ein Schattenwerfer in der Stufe, ist der Schlüssel anders, die Stufe wird neu gezeichnet (mit der alten Kamera, damit der Rand nicht springt) und die Kopie ersetzt. Dadurch gibt es kein Ruckeln der Schatten und keine Geisterschatten. Der Light-Culler wählt Schattenwerfer nach dem Bereich, in dem die Kopie gültig sein muss (die Stufe plus `max_camera_shift`). Ein Objekt nahe an der Kamera zwingt die ferne Stufe also nicht zum Neuzeichnen, wenn sein Schatten sie nicht erreicht.
4. **Immer neu gezeichnet** wird eine Stufe, wenn darin etwas ist, dessen Schatten sich ohne Instanz-Update ändern kann: Skelette und Blendshapes, animierte Materialien (Zeit im Vertex-Shader), Sichtbarkeitsbereiche, Instanz-Shader-Parameter, MultiMesh und Partikel. `max_age_frames` fängt den Rest ab (z. B. ein globaler Shader-Parameter, der Vertices biegt, oder LOD-Wechsel mit der Entfernung).

## Gemessen (Software-Vulkan, 960 x 540, 1500 Kisten, Sonne 4 Stufen, 300 m)

| Fall | Schatten-Zeichenaufrufe pro Bild Forward+ | Bildunterschied zu "aus" |
|---|---|---|
| Kamera fährt langsam, nichts bewegt sich | 16 -> 8,5 | höchstens 1 Stufe (von 255) in 1 bis 2 Pixeln |
| Bewegtes Objekt nahe der Kamera | 16 -> 8,5 | höchstens 1 Stufe in 4 Pixeln |
| Bewegtes Objekt im Bereich der dritten Stufe | 16 -> 12,3 | höchstens 1 Stufe in 4 Pixeln |
| Schnelle Kamera (36 m/s, 40 Grad Schwenk), Objekt fern | 16 -> 9,6 | einzelne Pixel (1 bis 4) am Rand der Stufe, einmal bis 93 Stufen |

Mobile: Zeichenaufrufe für Schatten 515 -> 94 pro Bild im selben Test, Bild gleich (höchstens 1 Stufe in 2 Pixeln). Compatibility: Einstellung ohne Wirkung, Bild gleich.

Die Zeichenaufrufe sind die Zahl, die der Renderer meldet. Echte GPU-Zeit ist auf Software-Vulkan nicht messbar und fehlt noch (Test auf Noas PC offen).

## Prüfen

```
godot --rendering-method forward_plus --path tests/far_shadow_reuse -- --reuse=0 --frames=260 --shots=100,180,259 --out=/tmp/off --speed=0.3 --turn=8
godot --rendering-method forward_plus --path tests/far_shadow_reuse -- --reuse=1 --frames=260 --shots=100,180,259 --out=/tmp/on  --speed=0.3 --turn=8
```

Die Zeile `FARSHADOW` zeigt die Schatten-Zeichenaufrufe, die Bilder `/tmp/off_*.png` und `/tmp/on_*.png` werden verglichen. `--mover=near|far` lässt eine Kiste in der Nähe oder in der dritten Stufe laufen.

## Offen

- GPU-Zeit auf echter Hardware, auch Mobile auf einem Handy.
- Mehrere Viewports mit demselben Licht und anderer Kamera ersetzen sich gegenseitig die Kopie (richtig, aber ohne Gewinn).
- Compatibility hat einen eigenen Schatten-Atlas; dafür müsste der Kopierschritt mit `glBlitFramebuffer` nachgebaut werden.
- Eine Stufe, in der auch nur ein Skelett-Mesh steht, wird immer gezeichnet. Besser wäre, bewegte und unbewegte Objekte in zwei Karten zu trennen.

## Zusammen mit dem Static Shadow Cache (Stand nach dem Abgleich mit master)

Beide Verfahren laufen nebeneinander: der Static Shadow Cache (`docs/godot-noa/STATIC_SHADOW_CACHE.md`) gilt für Omni- und Spot-Lichter, die Fernstufen-Wiederverwendung nur für Sonnen-Stufen. Sie teilen sich `Instance::shadow_revision` (ändert sich bei jeder Aktualisierung eines Objekts) und die Übergabe `RenderShadowData`; die Felder der Fernstufen heißen dort `far_split_id` und `far_split_reuse` (der Cache nutzt `cache_id`/`cache_mode`). Geprüft (Cloud, Software-Vulkan, Forward+ und Mobile): Sonne mit 4 Stufen plus 3 Spot-Lichter mit Bewegern, jede Kombination von Wiederverwendung und Cache an/aus ergibt dasselbe Bild (größter Unterschied 0); `tests/far_shadow_reuse` spart weiter Schattenaufrufe (16 → 8,5 ohne Beweger, 12,2 mit fernem Beweger) bei pixelgleichem Bild.
