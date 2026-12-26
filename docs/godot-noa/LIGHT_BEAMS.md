# Lichtkegel für Spot- und Omni-Lichter (`LightBeam3D`)

Teil des Plans „Volumetrisches Licht und Nebel“ (siehe GOD_RAYS.md, Stufe 3). Ziel: ein sichtbarer Lichtkegel für
Scheinwerfer, Taschenlampen und Bühnenlicht, ein weicher Schein um Lampen, in allen drei Renderern, mit einem Klick
benutzbar.

## Was Godot heute hat

Der Froxel-Nebel (`Environment.volumetric_fog_*`) zeigt Kegel von Spot-Lichtern mit Schatten, aber nur in Forward+ und
nur, wenn der Nebel an ist (er verfärbt dann die ganze Szene). Mobile und Compatibility haben nichts dergleichen.

## Der Knoten

`LightBeam3D` (Modul `light_beams`) wird als Kind eines `SpotLight3D` (Kegel) oder `OmniLight3D` (Leuchtkugel)
eingefügt. Standardmäßig folgt er dem Licht: Farbe, Energie, Reichweite und Winkel kommen vom Licht, und der Strahl
verschwindet, wenn das Licht ausgeblendet oder auf Energie 0 gestellt wird. Die Lichtfarbe wird dabei von sRGB nach linear umgerechnet (wie bei Flächen), damit der Kegel dieselbe Farbe hat wie der Lichtfleck auf dem Boden; die eigene `color` bleibt unverändert. Ohne Licht als Elternknoten gelten die
eigenen Werte (`range`, `angle`, `color`, `strength`).

```gdscript
var spot := SpotLight3D.new()
spot.spot_range = 14.0
spot.spot_angle = 24.0
add_child(spot)
spot.add_child(LightBeam3D.new())
```

Einstellungen: `strength`, `color`, `range`, `angle` (0 = vom Licht), `edge_softness`, `falloff`, `core_size`
(Kugel), `dust`, `dust_scale`, `dust_speed`, `anisotropy` (heller beim Blick ins Licht), `near_fade` (kein Blenden,
wenn die Kamera im Strahl steht), `steps` (Qualität).

## Wie es gezeichnet wird

Eine Einheitsform (Kegel mit Spitze im Ursprung, Länge 1, Radius 1 am Ende, oder Kugel mit Radius 1) wird auf die echte
Größe gestreckt. Gezeichnet werden die Rückseiten, ohne Tiefentest, additiv. Jedes Pixel rechnet im Shader den Teil
seines Sehstrahls, der in der Form liegt (geschlossene Lösung für Kegel und Kugel, also auch von innen richtig), kürzt ihn
beim Szenen-Tiefenpuffer (ein Boden oder eine Wand beendet den Strahl, was dahinter liegt, wird nicht gezeichnet) und
marschiert `steps` Schritte hindurch. Pro Schritt zählen Dichte (Rand weich, Länge fällt ab), Streuung (Henyey-Greenstein
mit `anisotropy`) und Staub (Rauschen in Weltkoordinaten, steigt langsam). Das Ergebnis wird zum Bild addiert.

Die Kosten hängen von der Bildfläche ab, die die Form bedeckt (nicht von der Zahl der Lichter): ein Kegel, der das
halbe Bild füllt, kostet `steps` Textur-Lesezugriffe pro bedecktem Pixel.

## Renderer

Forward+, Mobile und Compatibility (im Cloud-Test sieht es in allen dreien gleich aus). Der Tiefenpuffer wird mit
`hint_depth_texture` gelesen; die Umrechnung unterscheidet Compatibility über `CURRENT_RENDERER`.

## Grenzen

- Schatten im Strahl (`receive_shadows`, Standard an) gibt es nur in Forward+ und Mobile: dort liest der Strahl die
  Schattenkarte des Lichts (Funktionen siehe `SHADOW_LOOKUP.md`), ein Gegenstand im Kegel schneidet einen dunklen Schacht
  hinein. Das Licht braucht `shadow_enabled`. Compatibility kann die Schattenkarte nicht lesen und zeichnet den Strahl ohne
  Schatten; harte Schatten ohne Weichzeichnung.
- Durchsichtige Gegenstände (Glas, Partikel) stehen nicht im Tiefenpuffer: der Strahl wird über sie gezeichnet.
- Mehrere Strahlen addieren sich (keine Sortierung nötig).

## Test

`tests/light_beams`: dunkle Halle mit Spot (Kegel), Lampe (Kugel) und Säule. Aufrufe nach `--`: `--nobeam`,
`--camera=front|side|inside|under`, `--dust=`, `--strength=`, `--steps=`, `--shadows=0|1`, `--plate` (Platte im Kegel), `--off`, `--scale=`, `--time=<n>`, `--out=`.
Im Cloud-Test (Software-Vulkan, 960×540): Forward+, Mobile und Compatibility zeigen den Kegel gleich; Außenansicht,
Innenansicht und Blick von unten stimmen; ein ausgeblendetes Licht nimmt den Strahl mit. Bildzeiten gibt es erst vom PC.
