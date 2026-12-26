# Nebel-Zonen (`FogZone3D`)

Teil des Plans „Volumetrisches Licht und Nebel“ (Stufe 5: einfach benutzen, ausgewählt vor dem feineren Froxel-Nebel, weil
es in allen Renderern geht).

## Wofür

Nebel, der sich einfach hinstellen lässt: Morgendunst über einer Wiese, Staub in einem Raum, Dunst im Wald, Sumpfnebel.
Godots eigener Nebel (`FogVolume` plus `Environment.volumetric_fog_*`) gibt es nur in Forward+, und er verfärbt dazu die
ganze Szene, wenn man ihn einschaltet. Die Zone ist ein einzelner Knoten, der in Forward+, Mobile und Compatibility gleich
aussieht und kein Volumetric Fog im Environment braucht.

## Der Knoten

`FogZone3D` (Modul `fog_zones`): Box oder Ellipsoid der Größe `size`, an beliebiger Stelle, mit `preset` für einen guten
Anfang. Ein Preset zu wählen kopiert seine Werte in die Eigenschaften; gespeichert werden immer die Eigenschaften, die man
danach frei ändern kann.

| Preset | Look |
|---|---|
| Morning Mist | kühl, hell, dicht am Boden (starker `height_falloff`) |
| Dusty Room | dünn, warm, feiner Staub, leuchtet in der Sonne |
| Forest Haze | grünlich, mittlerer Falloff |
| Swamp | dick, dunkelgrün, am Boden, kaum Sonnenglanz |

Weitere Einstellungen: `density` (pro Meter), `color`, `height_falloff`, `edge_softness`, Rauschen (`noise_amount`,
`noise_scale`, `noise_speed`, `wind`), Licht (`ambient`, `sun_glow`, `anisotropy`), `max_opacity`, `steps`.

```gdscript
var zone := FogZone3D.new()
zone.size = Vector3(40, 6, 40)
zone.preset = FogZone3D.PRESET_MORNING_MIST
add_child(zone)
```

## Wie es gezeichnet wird

Wie bei `LightBeam3D`: die Rückseiten einer Einheitsform (Box von −0,5 bis 0,5 oder Kugel mit Radius 1) werden ohne Tiefentest
gezeichnet, jedes Pixel rechnet den Teil seines Sehstrahls, der in der Form liegt (geschlossene Lösung, auch von innen),
kürzt ihn am Szenen-Tiefenpuffer und marschiert `steps` Schritte. Pro Schritt zählen Dichte (Rand weich, Höhenabfall,
Rauschen in Weltkoordinaten, das mit dem Wind driftet). Die Deckkraft ist `1 − exp(−Dichte·Weg)`, begrenzt durch
`max_opacity`. Die Farbe ist `color · (ambient + Sonnenlicht · Phase)`: Beim Blick zur Sonne leuchtet der Nebel
(Henyey-Greenstein mit `anisotropy`). Die Sonne ist das hellste sichtbare `DirectionalLight3D` der Welt; die Suche wird
zwischengespeichert und wiederholt sich ohne Treffer nur alle 60 Bilder. Mit `sun_glow = 0` entfällt sie.

Die Kosten hängen von der Bildfläche ab, die die Zone bedeckt, nicht von der Zahl der Lichter.

## Grenzen

- Der Nebel bekommt die Schatten der Sonne nicht: keine Lichtstrahlen mit Schatten. Dafür bleibt der Volumetric Fog in
  Forward+ mit schattenwerfendem Licht (Stufe 4 verbessert ihn), oder die God Rays als Bildeffekt.
- Glas und Partikel stehen nicht im Tiefenpuffer: die Zone wird über sie gezeichnet.
- Mehrere Zonen werden nacheinander übereinander gelegt, die weiter entfernte zuerst (normale Sortierung transparenter
  Objekte nach der Mitte).
- Compatibility rechnet Farben etwas anders (siehe Bildvergleich): der Boden wirkt dort heller, der Nebel gleich.

## Test

`tests/fog_zones`: Säulen, tiefe Sonne, eine Zone. Aufrufe nach `--`: `--preset=0..4` (0 = keine Zone), `--shape=box|sphere`,
`--camera=front|inside|side`, `--sun=`, `--density=`, `--scale=`, `--time=<n>`, `--out=`. Im Cloud-Test (Software-Vulkan und
Software-GL, 960×540): alle vier Presets, Forward+, Mobile und Compatibility, Kamera davor, drin und seitlich, Ellipsoid.
Bildzeiten gibt es erst vom PC.
