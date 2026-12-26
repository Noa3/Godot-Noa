# Multi-Bounce-AO in Mobile und Compatibility

Teil der Prüfung von Materialien, Schatten und Reflexionen (Rangliste: `MATERIAL_CHECKS.md`, Punkt 8).

Keine neue Einstellung: die vorhandene `rendering/lights_and_shadows/multi_bounce_occlusion/enabled` (Standard aus, in neuen Projekten an) gilt jetzt auch in Mobile und Compatibility.

## Befund

Ambient Occlusion macht helle Flächen in Ecken zu dunkel, weil das Licht, das zwischen den Wänden mehrfach abprallt, fehlt. Forward+ gleicht das mit der Näherung von Jimenez et al. (GTAO, Albedo-abhängige Kurve) aus. Mobile und Compatibility multiplizierten das Umgebungslicht nur mit `ao`, die Einstellung wirkte dort nicht (die Dokumentation sagte „nur Forward+“). Helle Materialien mit AO-Textur sahen deshalb in Mobile und Compatibility in Ecken zu dunkel aus und anders als in Forward+.

## Korrektur

Gleiche Formel wie in Forward+, im Fragment-Shader beider Renderer, wenn die Einstellung an ist: `ambient_light *= max(ao, ((ao * a + b) * ao + c) * ao)` mit `a`, `b`, `c` linear in der Albedo. Ein paar ALU-Befehle, keine Texturzugriffe. Wirkt auf AO aus Material-Texturen (`ao_enabled`); die AO-Effekte der Umgebung (SSAO) gibt es nur in Forward+.

Folge für bestehende Projekte: wer die Einstellung in einem Mobile- oder Compat-Projekt eingeschaltet hatte, sieht jetzt hellere Ecken. Die Dokumentation sagt das.

## Messung

`tests/multi_bounce_ao`: matte Flächen mit AO-Textur 0,3 unter konstantem Himmel 0,5, Albedo (sRGB) 0,1 bis 0,9. Mittlere Helligkeit (linear):

| Renderer | Einstellung | 0,1 | 0,3 | 0,5 | 0,7 | 0,9 |
|---|---|---|---|---|---|---|
| Forward+ | aus | 0,0015 | 0,0110 | 0,0319 | 0,0666 | 0,1195 |
| Forward+ | an | 0,0015 | 0,0110 | 0,0382 | 0,1022 | 0,2423 |
| Mobile | aus | 0,0000 | 0,0097 | 0,0307 | 0,0666 | 0,1170 |
| Mobile | an | 0,0000 | 0,0097 | 0,0369 | 0,1022 | 0,2423 |
| Compat | aus | 0,0006 | 0,0110 | 0,0319 | 0,0685 | 0,1170 |
| Compat | an | 0,0006 | 0,0110 | 0,0382 | 0,1022 | 0,2423 |

Mit der Einstellung stimmen Mobile und Compatibility bei hellen Albedos mit Forward+ überein (0,2423 bei 0,9). Dunkle Albedos ändern sich kaum, wie in Forward+.

## Prüfliste für den PC

`godot --path tests/multi_bounce_ao --rendering-method mobile` (und `gl_compatibility`) mit der Einstellung `false` und `true` in `project.godot`: Zahlen wie in der Tabelle. Eine Szene mit heller Wand und AO-Textur in einer Ecke ansehen.
