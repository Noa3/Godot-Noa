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

## Licht und Schatten im Nebel

`receive_light` (Standard an): die Sonne und bis zu `max_lamps` (0 bis 4, Standard 3) Omni- und Spot-Lichter, die die Zone
erreichen, leuchten im Nebel, mit Farbe, Energie, Reichweite, Abfall und Spotkegel des Lichts (`light_glow` skaliert).
Die Lichter werden im Baum gesucht (die der Mitte der Zone nächsten) und alle 60 Bilder neu, ihre Werte jedes Bild.
Die Lichtfarben (Lampen und Sonne) werden von sRGB nach linear umgerechnet, wie es der Renderer bei Flächen tut: ein oranges
Licht bleibt orange. Die Nebelfarbe `color` wird weiter unverändert verwendet, damit bestehende Zonen gleich aussehen.

`receive_shadows` (Standard an): für jeden Nebelschritt und jedes Licht läuft ein Schattenstrahl vom Punkt zum Licht
(`shadow_steps` Schritte, bei der Sonne `shadow_distance` Meter lang, bei einer Lampe bis zur Lampe). Der Strahl wird in
den Bildschirm projiziert und gegen den Tiefenpuffer geprüft: liegt ein Punkt des Strahls bis zu `shadow_thickness` Meter
hinter einer sichtbaren Fläche, ist das Licht blockiert. Die Schritte liegen gleichmäßig, die Dicke ist mindestens 1,3 Schrittlängen, damit
dünne Säulen nicht durchrutschen. So schneiden Wände, Säulen und Fensterrahmen sichtbare Lichtschächte in den Nebel, auch für
farbige Lampen. Es braucht keine Änderung am Renderer und läuft in Forward+, Mobile und Compatibility gleich.

Mit `use_shadow_maps` (Standard an; Forward+ und Mobile) liest der Nebel stattdessen die **echten Schattenkarten** der Lichter
(Funktionen siehe `SHADOW_LOOKUP.md`): Schatten stimmen auch für Dinge außerhalb des Bildes, die Kamera kann sich drehen, und es
kostet eine Lesung je Licht und Nebelschritt statt `shadow_steps`. Compatibility hat die Funktionen nicht und benutzt immer
den Strahl durch das Bild (Beschreibung oben).

Kosten (Strahl durch das Bild): Nebelschritte × (1 + Lampen) × `shadow_steps` Tiefenlesungen je Pixel (Standard 24 × 4 × 12 am Maximum). Wenn es zu
teuer ist: `shadow_steps`, `steps` oder `max_lamps` senken, oder `receive_shadows` ausschalten (dann nur Licht ohne
Schatten). Beide Schalter aus = Nebel mit eigener Farbe wie vorher.

## Grenzen

- In Compatibility kommen die Schatten aus dem Bild der Kamera (siehe oben): was nicht im Bild ist, wirft keinen Schatten in
  den Nebel, und ein sehr nahes dünnes Objekt kann Nebel hinter sich fälschlich abdunkeln (`shadow_thickness`). In Forward+
  und Mobile werden die echten Schattenkarten gelesen (harte Schatten, Sonne nur innerhalb der Schattendistanz des Lichts).
- Glas und Partikel stehen nicht im Tiefenpuffer: die Zone wird über sie gezeichnet.
- Mehrere Zonen werden nacheinander übereinander gelegt, die weiter entfernte zuerst (normale Sortierung transparenter
  Objekte nach der Mitte).
- Compatibility rechnet Farben etwas anders (siehe Bildvergleich): der Boden wirkt dort heller, der Nebel gleich.

## Test

`tests/fog_zones` (zusätzlich `--scene=hall` = Halle mit drei Fenstern und tiefer Sonne draußen, `--light=0|1`, `--shadows=0|1`,
`--lamp=0|1|2` = farbige Omni-/Spot-Lampe, `--shadow_steps=`, `--thick=`, `--dist=`): Säulen, tiefe Sonne, eine Zone. Aufrufe nach `--`: `--preset=0..4` (0 = keine Zone), `--shape=box|sphere`,
`--camera=front|inside|side`, `--sun=`, `--density=`, `--scale=`, `--time=<n>`, `--out=`. Im Cloud-Test (Software-Vulkan und
Software-GL, 960×540): alle vier Presets, Forward+, Mobile und Compatibility, Kamera davor, drin und seitlich, Ellipsoid.
Bildzeiten gibt es erst vom PC.
