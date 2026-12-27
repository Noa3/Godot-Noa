# Reflexions-Proben: Box-Projektion und Rauheit (Punkt 9)

Befund aus [MATERIAL_CHECKS.md](MATERIAL_CHECKS.md), Punkt 9: Eine Reflexions-Probe mit Box-Projektion wendet die Projektion auf jede Rauheit gleich an, raue Flächen bekämen deshalb eine scharfe Parallaxe-Korrektur, und verwaschene Reflexionen würden „wandern“. Vorgeschlagen war, die Projektion mit steigender Rauheit zur unprojizierten Richtung zu mischen.

**Ergebnis: nicht bestätigt, es gibt dafür keine Änderung am Shader.** Die Messung zeigt, dass die Box-Projektion bei jeder Rauheit gebraucht wird und die vorgeschlagene Änderung das Bild verschlechtern würde.

## Messaufbau

`tests/probe_roughness`: ein Raum 9,8 × 5,8 × 9,8 m mit einer Box-Probe, links eine helle Wand (1,0), Decke und Rückwand dunkel (0,1), rechts und vorn offen (Himmel 0,2). Ein Metallstreifen liegt als Boden im Raum, die Kamera schaut aus dem Raum darauf. Für sieben Positionen entlang des Bodens und mehrere Rauheiten wird das Bild mit einer Monte-Carlo-Referenz verglichen: Der GGX-Lappen des Punktes wird abgetastet (gewichtet mit N·L), jeder Strahl gegen den Raum verfolgt und die Strahldichte der getroffenen Wand summiert. Beide Seiten werden durch denselben Raum mit lauter weißen Wänden geteilt, so kürzt sich der Faktor des Spekularterms heraus. Ausgegeben wird der mittlere absolute Unterschied `err` (0 = gleich).

```
RM=forward_plus RD=vulkan  godot --path tests/probe_roughness --rendering-method forward_plus -- --frames=10
                                                                   (--nobox schaltet die Box-Projektion aus, --rough=0.1,0.3,... wählt die Rauheiten)
```

## Messwerte (Software-Vulkan, lavapipe, Rauheiten 0,1 / 0,3 / 0,6 / 0,8 / 1,0)

| Variante | Forward+ `err` gesamt | Mobile `err` gesamt |
|---|---|---|
| Box-Projektion, wie jetzt | **0,094** | **0,115** |
| ohne Box-Projektion (= vollständig zur unprojizierten Richtung gemischt) | 0,335 | 0,316 |

Einzelwerte Forward+ mit Projektion: Rauheit 0,1 → 0,063, 0,3 → 0,040, 0,6 → 0,075, 0,8 → 0,090, 1,0 → 0,199. Ohne Projektion liegt der Fehler bei jeder Rauheit zwischen 0,27 und 0,45. Ein Mischen mit der Rauheit liegt zwischen diesen beiden Spalten, also nie besser als die Projektion.

Zwei weitere Varianten, in Forward+ probiert und wieder verworfen:

- **Weichzeichnung nach Abstand:** die Rauheit, mit der die Probe gelesen wird, mit `sqrt(Abstand Fläche→Wand / Abstand Probenmitte→Wand)` skalieren (die Breite des Lappens auf der Wand ist proportional zum Abstand von der Fläche, die der Würfelkarte zum Abstand von der Mitte). Gesamtfehler 0,149 statt 0,105 (Standard-Rauheiten 0,3 / 0,6 / 1,0). Der GGX-Lappen hat lange Ausläufer, die auch andere Wände treffen, und die verschwinden bei einer scharfen Wandabtastung.
- **Pauschal unschärfer lesen** (Rauheit × 1,3): 0,108 statt 0,105, also kein Gewinn. Der Rest-Fehler hängt nicht an der Unschärfe.

## Was bleibt

Bei Rauheit nahe 1,0 liefert die Probe keinen Unterschied zwischen Positionen mehr (der Wert ist überall 0,19, die Referenz geht von 0,65 an der hellen Wand bis 0,26 weit davon). Die gröbste Stufe der Würfelkarte ist von der Probenmitte aus gefiltert und enthält die Nähe zur Wand nicht. Das ist eine Grenze von Würfelkarten, kein Fehler der Projektion, und mit einer Anpassung der Suche nicht zu beheben (dafür bräuchte es Daten pro Position, etwa Lichtkarten oder SDFGI).

Mobile liegt bei kleinen Rauheiten im dunklen Bereich über Forward+ (Rauheit 0,3, x = −2: 0,40 gegen 0,24, Referenz 0,21). Die Ursache wurde nicht gesucht, die Box-Projektion ist es nicht (sie ist in beiden Renderern dieselbe Rechnung).

## Rauheit 1,0: die gröbste Stufe ist fast reine Decke

Bei Rauheit 1,0 gibt die Engine auf dem ganzen Boden denselben Wert (Software-Vulkan Forward+ 0,191, Mobile 0,190; PC mit RTX 3080: 0,105), die Referenz geht von 0,26 bis 0,65. Mit `--dim=<Wert>` (Helligkeit von Decke und Rückwand im zweiten Bild, die linke Wand bleibt 1,0, der Himmel 0,2) lässt sich zeigen, woraus der Wert besteht. Roh gemessen (Software-Vulkan, Forward+, weißes Bild 0,815):

| `--dim` | Wert zweites Bild | Verhältnis |
|---|---|---|
| 0,1 | 0,156 | 0,191 |
| 0,5 | 0,451 | 0,553 |
| 1,0 | 0,815 | 1,000 |

Der Wert ist linear in `dim`: in der Software (Software-Vulkan) kommen etwa 90 % des Ergebnisses von Decke und Rückwand, rund 10 % von der linken Wand und dem Himmel. Auf der echten GPU (RTX 3080, Messung des Koordinators, `dim` 0,1 / 0,5 / 1,0 gibt 0,105 / 0,501 / 1,000, roh 0,0931 / 0,4452 / 0,8879) kommt praktisch nichts von den hellen Seitenwänden an: der Wert ist genau die Helligkeit der Decke.

**Korrektur einer früheren Fassung dieses Abschnitts:** Dort stand, ein Cosinus-Lappen am Bodenpunkt ergäbe nur 41 bis 59 % Decke und Rückwand, die gröbste Stufe sei also „enger als ein Cosinus-Lappen“. Das war falsch gerechnet: Die Probe filtert von der *Probenmitte* aus, nicht am Bodenpunkt. Der Lappen mit Rauheit 1,0 liegt um die Box-projizierte Richtung nach oben, und von der Mitte aus gesehen ist die Decke 2,9 m entfernt. Monte Carlo (Raum 9,8 × 5,8 × 9,8 m, Probe in der Mitte) gibt für Decke plus Rückwand zusammen 55 % (x = −4,5), 83 % (x = 0) und 57 % (x = 4). Die Software mit etwa 90 % liegt also nahe an dem, was der Filter meinen soll; nur die GPU mit fast 100 % liegt klar darüber. Die Frage ist deshalb nicht „enger als Cosinus“, sondern „warum filtert die GPU weniger als die Software“. Das wird in [REFLECTION_PROBE_FILTER.md](REFLECTION_PROBE_FILTER.md) mit einem eigenen Test (`tests/probe_filter`) untersucht.

Das ist unabhängig von der Box-Projektion (mit und ohne gleich konstant). Die Einstellungen `sky_reflections/ggx_samples`, `texture_array_reflections` und `roughness_layers` ändern den Wert in der Cloud nicht. Mit `--once` (Probe `UPDATE_ONCE`, also Importance Sampling statt schnellem Filter) wird die Stufe in der Software breiter: Rauheit 1,0 gibt 0,421 statt 0,191, Gesamtfehler 0,132 statt 0,199.

## Fallen beim Bau der Messung

- Die Probe blendet innerhalb von `blend_distance` (Standard 1 m) zu den Boxflächen hin aus (`pow(…, 2)`); ein Boden, der auf der Boxfläche liegt, bekommt nur ca. 1 % der Probe. Im Test steht `blend_distance` auf 0.
- Die Wände müssen innerhalb der Aufnahmereichweite liegen: die Ferne-Ebene der Probe endet an der Boxfläche, eine Wand genau darauf wird abgeschnitten.
- Mit rein schwarzem Hintergrund zeigte eine Metallkugel in Forward+ keine Reflexion der Probe, mit dunkelgrauem Hintergrund schon (einmal beobachtet, Ursache nicht gesucht). Deshalb ist der Himmel im Test 0,2.
- `ReflectionProbe.cull_mask` (was die Probe sieht) und `reflection_mask` (was sie beleuchtet) sind getrennt.
- Farben im Material und im Hintergrund sind sRGB, die Rechnung ist linear. Der Test wandelt mit `linear_to_srgb()`.
- Compatibility: die Probe wirkt in dieser Szene nicht auf den Boden (Wert 0), daher dort nicht gemessen.
