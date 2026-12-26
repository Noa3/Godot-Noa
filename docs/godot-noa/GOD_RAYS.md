# Volumetrisches Licht und Nebel: God Rays und Plan

Ziel: Lichtstrahlen und Nebel, die man hinzufügen kann, in 3D und später auch in 2D, mit einfacher Bedienung. Alles
ist abschaltbar, ein Spiel ohne diese Effekte enthält ihren Code nicht, bestehende Projekte sehen unverändert aus.

Quellen: öffentliche Veröffentlichungen und Doku zu Lichtstrahlen im Bildraum (radiales Verwischen zur Sonne,
Mitarbeiter-Beiträge in GPU Gems 3, Kap. 13) und zu Froxel-Nebel (Wronski 2014, Hillaire 2015). Kein Unity- oder
Unreal-Code.

## Was Godot heute hat (am Code geprüft, 4.9-dev)

| Baustein | Stand |
|---|---|
| `Environment.volumetric_fog_*` | Froxel-Nebel (Voxel im Sichtkegel), nur Forward+. Schattenwerfende Lichter erzeugen Lichtstrahlen im Nebel. Grob (Auflösung steckt in der Froxel-Zahl), kann bei Bewegung flimmern, `temporal_reproject` ist ein Kompromiss gegen Flimmern und Geisterbilder. |
| `FogVolume` | Lokale Nebel-Bereiche (Box, Ellipsoid, Kegel, Zylinder, global) mit eigenem Material, nur Forward+. |
| Mobile, Compatibility | Kein Volumetric Fog, keine FogVolumes. Nur der einfache Tiefennebel (`fog_*`). |
| 2D | Nichts Vergleichbares. `Light2D` mit `PointLight2D`/`DirectionalLight2D` und `LightOccluder2D` für Schatten. |

## Stufenplan

1. **God Rays von der Sonne im Bildraum** (dieser PR, `PostProcessGodRays`, Modul `post_process`): läuft in Forward+ und
   Mobile, braucht weder Volumetric Fog noch Schattenkarten.
2. Compatibility-Renderer (Web, schwache Hardware): gleiche Strahlen als Raster-Variante, weil es dort keine
   Compositor-Effekte gibt.
3. Lichtkegel einzelner Spot- und Omni-Lichter (Scheinwerfer, Laterne) mit Schatten, soweit es ohne Froxel geht.
4. Besseres Volumetric Fog in Forward+: schärfere Strahlen, weniger Flimmern, sinnvolle Voreinstellungen je
   Qualitätsstufe.
5. Einfach benutzen: fertige Voreinstellungen (Morgennebel, staubiger Raum, Wald) und leicht platzierbare lokale
   Nebel-Bereiche.
6. 2D: Lichtstrahlen und Nebel, die auf `Light2D` und Occluder reagieren (mit dem Thread „2D auf Unity-Niveau“
   abstimmen).

Abstimmung mit anderen Bereichen: Effekte als Bildnachbearbeitung gehören in `post_process` (hier); Atmosphäre, Wolken,
Wolkenschatten und Wetter sind im Modul `atmosphere`/`weather` (Strahlen sollen später zu Wolkenschatten passen);
Qualitätsstufen und Vorlagen macht der Grafik-Thread.

## Stufe 1: `PostProcessGodRays`

Ein Effekt im `PostProcessProfile` wie Vignette oder Filmkorn, also über ein `PostProcessVolume3D` (global oder
Bereich mit Überblendung, Priorität, Gewicht).

Ablauf (zwei Compute-Durchläufe, vor dem Tonemapping):

1. **Strahlen** (halbe Bildgröße): Für jedes Pixel wird auf dem Bildschirm zur Sonne hin marschiert (`samples` Schritte,
   `reach` Anteil des Weges, jedes Pixel startet leicht versetzt, ohne zeitliches Flimmern). An jedem Schritt zählt, wie viel
   Himmel zu sehen ist (Tiefenpuffer: nichts gezeichnet = Himmel), gewichtet damit, wie nah die Richtung der Sonne liegt
   (`spread` in Grad). Was zwischen Pixel und Sonne steht, nimmt dem Pixel das Licht und wirft damit einen Strahl.
   Außerhalb des Bildes wird Himmel angenommen.
2. **Anwenden** (volle Größe): Das Ergebnis wird mit Bilinear-Filter hochgerechnet, mit `tint` und der Farbe der Sonne
   eingefärbt, mit der Entfernung zum Pixel ausgeblendet (`fade_distance`: ein Pixel direkt vor der Kamera hat kaum Luft
   davor) und zum Bild addiert.

Die Sonne ist standardmäßig das hellste sichtbare `DirectionalLight3D` in der Welt der Kamera (wird zwischengespeichert,
eine Suche ohne Treffer wiederholt sich nur alle 60 Bilder). Seine Farbe färbt die Strahlen ein, seine Energie bis 1
blendet sie ab (Abend, Nacht). Alternativ `use_directional_light = false` und `sun_direction` selbst setzen.
Dreht sich die Kamera zur Seite, blenden die Strahlen aus (bei 90° zur Sonne sind sie weg).

Aus, solange kein Volume mit dem Effekt die Kamera erreicht oder `intensity`/`strength` 0 ist (dann läuft kein
Durchlauf). Mit `module_post_process_enabled=no` ist alles aus dem Build.

```gdscript
var rays := PostProcessGodRays.new()
rays.strength = 0.5
var profile := PostProcessProfile.new()
profile.add_override(rays)
var volume := PostProcessVolume3D.new()
volume.profile = profile
add_child(volume)
```

Test: `tests/god_rays` (Sonne tief vor der Kamera, Säulen, Boden). Aufrufe nach `--`: `--rays=<Stärke>`, `--elevation=`,
`--azimuth=`, `--yaw=`, `--spread=`, `--reach=`, `--samples=`, `--fade=`, `--manual`, `--night`, `--scale=`, `--time=<n>`
(gibt die Bildzeit aus), `--out=`.

### Grenzen

- Es ist ein Bildeffekt: Er beleuchtet keinen Nebel in der Luft und kennt keine Wolkenformen. Für Strahlen durchs
  Fenster in einen staubigen Raum ist `volumetric_fog` mit schattenwerfendem Licht (Forward+) der richtige Weg.
- Die Sonne muss vor der Kamera stehen. Wer wegschaut, sieht keine Strahlen.
- Gegenstände im Bild, die nur im Farbbild vorkommen (Glas, Partikel), blockieren nichts: nur der Tiefenpuffer zählt.
- Nur ein Strahlenursprung (eine Sonne). Mehrere Lichter kommen mit Stufe 3.
- Orthogonale Kameras: der Effekt geht von einer perspektivischen Kamera aus.
- Compatibility-Renderer: noch nicht (Stufe 2).
- Wolken: die Strahlen sehen nur, ob Himmel da ist, nicht wie hell er ist. Strahlen durch Wolkenlücken folgen mit dem
  Wolken-Thema.

### Messungen (Cloud, Software-Vulkan lavapipe, 960×540)

Forward+ und Mobile liefern fast dasselbe Bild (mittlere Abweichung 2 von 255); der manuelle Sonnenvektor zeigt dasselbe wie
das Licht (Abweichung 1). Mit Energie 0 verschwinden die Strahlen. Bildzeiten sind auf Software-Vulkan nicht
aussagekräftig; sie sind am PC zu messen (`--time=300`, mit und ohne `--rays`, auch mit `--samples=24` und `--scale=0.5`).
