# EyeMaterial: Lidschatten, Eckenfärbung, feuchte Kante, Hornhaut-Brechung

Ergänzung zu `EyeMaterial` (Modul `material_types`). Alles ist aus (Stärke 0, Brechungsindex 1), bestehende Materialien sehen
pixelgleich aus wie vorher (mit dem alten Binary verglichen). Anlass: im Alter-Mann-Benchmark wirkt der Augapfel flach, weil
nichts den Lidrand auf ihm abdunkelt und die Iris zu stark mitwandert, wenn man schräg schaut.

## Was es tut

| Gruppe | Parameter | Wirkung |
|---|---|---|
| `iris` | `cornea_refraction_index` (1,0 aus, Hornhaut etwa 1,336) | Der Blickstrahl wird an der Hornhaut nach Snell gebrochen, die Iris verschiebt sich bei schrägem Blick weniger als mit der einfachen Parallaxe. |
| `eyelids` | `lid_shadow_strength`, `lid_upper_degrees`, `lid_lower_degrees`, `lid_softness_degrees`, `lid_light_affect` | Abdunklung des Augapfels zum Ober- und (schwächer) Unterlid hin (über `AO` und `AO_LIGHT_AFFECT`, also Umgebungs- und Direktlicht). |
| `eyelids` | `corner_tint_amount`, `corner_tint` | Die Augenwinkel (Azimut über 30 Grad) werden getönt, wie das rosa Bindehautgewebe. |
| `eyelids` | `wet_edge` | Am Lidrand sinkt die Rauheit der Lederhaut auf die der Hornhaut (Tränenfilm). |

Die Lider sind im Bezugssystem des **Kopfes** in Grad Höhenwinkel vom Augenmittelpunkt aus beschrieben. Dreht sich der Augapfel,
bleibt der Schatten am Lid, wenn `gaze_degrees` (Gier, Nick des Auges im Kopf) gesetzt wird; ein Blinzeln ist ein animiertes
`lid_upper_degrees`. `eye_center` (Augenmittelpunkt im Modellraum) und `eye_forward` (Blickrichtung des Augapfels im Modellraum,
geradeaus) müssen zum Mesh passen; Standard ist Ursprung und +Z. Gier dreht um die Hochachse (positiv nach +X des Augensystems),
Nick um die Seitenachse (positiv nach oben).

## Test

`tests/eye_lids` (Kugel mit `EyeMaterial`, Lederhaut ohne sichtbare Iris, Profil der Helligkeit von unten nach oben, einmal ohne
und einmal mit `lid_shadow_strength` 1; die Zahl ist das Verhältnis = der Lidschatten). Cloud (Software-Grafik), Forward+, Mobile
und Compatibility geben dieselben Werte (Compat im unteren Lid 0,416 statt 0,425):

| Höhe (Grad) | -50 | -35 | -25 | -10 | 0 | 10 | 25 | 35 | 50 |
|---|---|---|---|---|---|---|---|---|---|
| Verhältnis | 0,425 | 0,464 | 0,503 | 1,000 | 1,000 | 1,000 | 0,896 | 0,181 | 0,165 |
| Auge 20 Grad nach oben, `gaze_degrees` 20 | gleich wie oben | | | | | | | | |
| Auge 20 Grad nach oben, `gaze_degrees` 0 | 0,372 | 0,464 | 0,476 | 0,489 | 0,666 | 1,000 | 1,000 | 1,000 | 0,296 |

Brechung (Auge 40 Grad zur Seite gedreht): die Pupille liegt mit Index 1,336 etwa 1 Pixel weniger weit verschoben als mit 1,0 bei
`iris_depth` 0,06.

## Grenzen

Kein echter Schatten des Lids (der Schatten kommt aus dem Höhenwinkel, nicht aus der Lidform) und keine Lichtbrechung der Hornhaut
als Wölbung; das Lid selbst, das Auge im Lid und seine Form bleiben Sache des Inhalts. Der Pfadverfolger sieht diese Schichten nicht.
