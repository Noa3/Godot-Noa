# DFG-Tabelle mit höhenkorrelierter Verdeckung

Teil der Prüfung von Materialien, Schatten und Reflexionen (Rangliste: `MATERIAL_CHECKS.md`, Punkt 6).

Projekteinstellung `rendering/reflections/specular_dfg/height_correlated`. Standard **aus**, in neuen Projekten **an**. Die Tabelle gibt es nur in Forward+. Mobile und Compatibility haben keine Tabelle: dort ändert die Einstellung nur die Energie-Kompensation der Mehrfachstreuung des **direkten** Lichts (PR 155), und nur bei eingeschalteter Einstellung `multiscatter_specular/enabled`. Indirekte Reflexionen (Lazarov-Näherung) bleiben gleich, ohne `multiscatter_specular` ändert sich dort nichts. Das ist so gewollt; der Test `tests/specular_dfg` zeigt darum in Mobile und Compatibility keinen Unterschied, `tests/multiscatter_specular -- --light` mit `multiscatter_specular/enabled=true` schon (Mobile 0,971 gegen 0,961).

## Befund

`integrate_dfg.glsl` berechnet die Tabelle (DFG-LUT) für indirekte Reflexionen und für die Mehrfachstreuungs-Kompensation mit der **unkorrelierten** Schlick-GGX-Verdeckung (`k = Rauheit² / 2`, Karis). Das **direkte** Licht nutzt dagegen `V_GGX()` (Hammon), eine Näherung der **höhenkorrelierten** Smith-Funktion. Beide Teile des Bildes rechnen also mit verschiedenen BRDFs. Die unkorrelierte Verdeckung verliert bei streifendem Blick und hoher Rauheit zu viel Energie: die Richtungsalbedo E ist bis zu 31 % kleiner als mit der höhenkorrelierten Funktion (Rauheit 1,0 bei NdotV 0,1: 0,56 gegen 0,76). Folge: Fresnel-Ränder auf rauen Flächen sind in den indirekten Reflexionen zu schwach, und die Kompensation `1 + f0 * (1/E - 1)` ist dort zu stark.

## Korrektur

Mit der Einstellung benutzt `integrate_dfg.glsl` `G = 1 / (1 + Λ(NdotV) + Λ(NdotL))` (Heitz 2014) mit dem gleichen Importance Sampling und der gleichen Tabellengröße. Kosten: keine zur Laufzeit, die Tabelle wird einmal beim Start berechnet. Das Polynom für die Kompensation in Mobile und Compatibility (`multiscatter_directional_albedo`) hat dafür einen zweiten Koeffizientensatz (Fit an die neue Tabelle, mittlerer Fehler des Kompensationsfaktors 1,1 %, schlimmster Fall 5 %).

Hinweis zum Shader: `integrate_dfg.glsl` hatte keine Zeile `#VERSION_DEFINES`, daher wirkte kein Define aus C++. Die Zeile ist ergänzt.

## Messung

`tests/specular_dfg`: schwarze Dielektrikum-Flächen (f0 = 0,04) unter konstantem Himmel 0,5, geneigt auf NdotV 1,0 / 0,5 / 0,2 / 0,1, Rauheit 0,3 bis 1,0, Forward+ (lavapipe). Mittlere Helligkeit (linear), Kamera weit weg, weil der Shader den Blickvektor auch in Orthogonalprojektion aus der Position bildet:

| Rauheit | Einstellung | 1,0 | 0,5 | 0,2 | 0,1 |
|---|---|---|---|---|---|
| 0,3 | aus | 0,0194 | 0,0307 | 0,0953 | 0,1221 |
| 0,3 | an | 0,0194 | 0,0343 | 0,1195 | 0,1651 |
| 0,5 | aus | 0,0176 | 0,0235 | 0,0482 | 0,0595 |
| 0,5 | an | 0,0185 | 0,0273 | 0,0630 | 0,0823 |
| 0,8 | aus | 0,0110 | 0,0137 | 0,0222 | 0,0273 |
| 0,8 | an | 0,0110 | 0,0160 | 0,0284 | 0,0382 |
| 1,0 | aus | 0,0065 | 0,0097 | 0,0152 | 0,0185 |
| 1,0 | an | 0,0065 | 0,0110 | 0,0203 | 0,0273 |

Die Werte stimmen mit einer Rechnung aus der Tabelle (Python, gleiches Sampling, bilineare Abtastung) auf etwa 3 % überein, mit und ohne Einstellung. Bei senkrechtem Blick ändert sich fast nichts, bei streifendem Blick steigt die Reflexion um bis zu 48 %.

Direktes Licht (`tests/multiscatter_specular --light`, Sonne, mittlere Helligkeit der Kugeln bei Rauheit 0,1 bis 1,0): mit Einstellung Forward+ 0,051 … 0,959 (bei 1,0), Mobile 0,050 … 0,961, Compat 0,030 … 0,961. Ohne: Forward+ 0,973, Mobile 0,971, Compat 0,972 bei Rauheit 1,0. Mobile und Compat folgen Forward+ in beiden Fällen innerhalb etwa 1 %.

## Grenzen

- Das Bild ändert sich: Fresnel-Ränder auf rauen Flächen werden heller. Deshalb Einstellung, in alten Projekten aus.
- Die indirekte Reflexion in Mobile und Compatibility nutzt weiter die Lazarov-Näherung, nicht die Tabelle.
- Die Compat-Kugel bei Rauheit 0,1 ist im Direktlicht-Test dunkler (0,030 gegen 0,051); das ist unabhängig von dieser Einstellung.

## Prüfliste für den PC

`godot --path tests/specular_dfg -- --out=bild.png` mit `height_correlated` `false` und `true` (Zeile in `project.godot`): Zahlen wie in der Tabelle. Dazu eine raue Metall- oder Plastikfläche bei streifendem Blick ansehen, die Ränder sollen heller, aber nicht ausgebrannt sein.
