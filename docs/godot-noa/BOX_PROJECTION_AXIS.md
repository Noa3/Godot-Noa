# Box-Projektion: Reflexion genau entlang einer Achse

## Fehler

Die Box-Projektion der Reflexions-Probe (`reflection_process` in `scene_forward_lights_inc.glsl`, Forward+ und Mobile; `scene.glsl`, Compatibility) rechnet die Abstände zu den Boxflächen mit `(± box_extents - local_pos) / nrdir`. Hat die Richtung eine Komponente, die genau 0 ist, kommt `±inf` heraus. Die Auswahl der Seite (`mix(rbmin, rbmax, greaterThan(nrdir, 0))`) nimmt bei +0 die Seite `rbmin` und damit `-inf`; `fa = min(...)` wird `-inf`, und `local_pos + nrdir * fa` ist `0 * -inf = NaN`. Das Ergebnis hängt dann von der Hardware ab (Cloud-Software: gleichmäßig 0,19, RTX 3080: Deckenhelligkeit 0,093).

Genau eine solche Richtung entsteht bei Rauheit 1,0 (die Reflexionsrichtung wird ganz zur Normalen gemischt) auf einem ebenen Boden, bei Rauheit 0 mit senkrechtem Blick und überall dort, wo Normale oder Reflexion achsenparallel sind. Rauheit 1,0 ist der Standardwert, deshalb war es der häufigste Fall.

## Beleg

`tests/probe_roughness` (PR 398/400) fiel auf: PC bei Rauheit 0,9 bis 0,995 stimmte mit der Cloud überein, nur genau 1,0 wich ab (always und once; `--nobox` ist flach). Nach der Korrektur geben 0,9999 und 1,0 dasselbe Bild:

| Forward+ (Software-Vulkan) | Rauheit 0,9999 | Rauheit 1,0 |
|---|---|---|
| vorher | 0,495 / 0,218 / 0,097 / 0,144 | 0,191 überall |
| nachher | 0,495 / 0,218 / 0,097 / 0,144 | 0,495 / 0,218 / 0,097 / 0,144 |

Mobile (Software-Vulkan): vorher 0,190 überall bei 0,9999 und 1,0, nachher 0,496 / 0,216 / 0,095 / 0,141 bei beiden.

## Korrektur

Komponenten von `nrdir`, deren Betrag unter 1e-6 liegt, werden auf +1e-6 gesetzt. Dann ist `rbmax` sehr groß und positiv (die Boxfläche in dieser Richtung wird nie getroffen), und die kleinste Achse entscheidet. Das gilt in allen drei Renderern und für den Clearcoat-Zweig. Bilder ändern sich nur dort, wo vorher NaN oder ein zufälliger Wert herauskam; eine Einstellung ist dafür nicht nötig.

## Prüfen

```
godot --path tests/probe_roughness --rendering-method forward_plus -- --rough=0.9999,1.0 --raw
```
Die Zeile `PROBE axis_aligned max_diff=… ok` muss erscheinen (`FAIL` bei mehr als 0,02 Unterschied). Danach `--rough=0.3,0.6,1.0`: bei Rauheit 1,0 wird der Wert jetzt von der Position abhängig (Forward+ in der Cloud 0,495 / 0,218 / 0,097 / 0,144 statt 0,191 überall).
