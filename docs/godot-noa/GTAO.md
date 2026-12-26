# GTAO: zweite Art der Umgebungsverdeckung (Ambient Occlusion)

Stand: Stufe 1 der AO-Arbeit. Forward+ hat bisher nur das adaptive SSAO (Intel ASSAO). Neu ist in `Environment` die Eigenschaft `ssao_method`:

| Wert | Art | Anmerkung |
|---|---|---|
| `SSAO_METHOD_ASSAO` (Standard) | das bisherige SSAO | bestehende Projekte sehen gleich aus |
| `SSAO_METHOD_GTAO` | Ground-Truth AO | eigener Compute-Shader `shaders/effects/gtao.glsl` |

Die Eigenschaft erscheint nur im Forward+-Renderer. Mobile und Compatibility haben ihre eigene, günstigere AO und sind unverändert.

## Was GTAO macht

Quelle ist allein das Paper "Practical Realtime Strategies for Accurate Indirect Occlusion" (Jimenez, Wu, Pesce, Jarabo, 2016). Es wird kein fremder Code übernommen, auch nicht der der Beispielimplementierungen. Deshalb ändert sich `COPYRIGHT.txt` nicht.

- Pro Pixel werden einige Schnittebenen durch die Halbkugel gelegt (Richtungen im Bild, je Pixel per 4x4-Bayer-Muster gedreht).
- In jeder Ebene wird in beide Richtungen der Horizont gesucht (Tiefenpuffer, Schrittverteilung quadratisch, je Pixel verschoben).
- Der sichtbare Teil der Halbkugel wird je Ebene analytisch als Kreisbogen berechnet, mit Kosinus-Gewichtung. Dadurch hängt die Verdunklung nicht von einer Abtastzahl ab wie beim Zufallsverfahren.
- Ein Abfall am Rand des Radius (Faktor 0,615) lässt weit entfernte dünne Verdecker weniger zählen.
- Danach ein Ebenen-bewusster Weichzeichner (zuerst X, dann Y, Radius 4). `ssao_sharpness` steuert die Kantentoleranz.
- Gleiche Einstellungen wie SSAO: `ssao_radius`, `ssao_intensity`, `ssao_power`, `ssao_sharpness`, `ssao_light_affect` (AO schwächt weiter nur indirektes Licht), und die Qualitätsstufen.

Qualitätsstufen (Ebenen / Schritte je Seite): sehr niedrig 2/4, niedrig 2/6, mittel 3/8, hoch 4/10, ultra 6/12. "Halbe Größe" gilt nur für ASSAO, GTAO läuft immer in voller Größe.

## Messung (Cloud, Software-Vulkan, nur Werte, keine Zeiten)

Test: `tests/gtao`, weißer Boden neben 10 m hoher weißer Mauer, nur Ambientlicht, Radius 2. Gemessen wird Bodenhelligkeit mit AO geteilt durch ohne AO, in Abstand d von der Mauer. Referenz: Monte-Carlo (200.000 kosinus-gewichtete Strahlen, Treffer nur im Radius).

| Abstand d | Referenz | SSAO | GTAO |
|---|---|---|---|
| 0,1 | 0,534 | 0,730 | 0,573 |
| 0,25 | 0,581 | 0,783 | 0,653 |
| 0,5 | 0,659 | 0,843 | 0,778 |
| 1,0 | 0,805 | 0,955 | 0,922 |
| 1,5 | 0,927 | 1,000 | 0,973 |
| 2,0 | 1,000 | 1,000 | 0,991 |

GTAO liegt überall näher an der Referenz als SSAO, schwächt aber im mittleren Bereich noch etwas zu wenig (Abfall am Radiusrand). Rauschen (Streuung entlang der Mauer, Abstand 0,5): GTAO mittel 0,0044, SSAO 0,0062. Sehr niedrig ist merklich rauschiger (0,0129).

Bild: `/mnt/project-files/ao/ao_vergleich.png` (aus / SSAO / GTAO, gleiche Szene).

## Noch offen

- Bildzeit (ms) am PC: SSAO gegen GTAO je Qualitätsstufe, 1080p und 4K.
- HBAO als zweite Art (eigene Umsetzung nach dem Paper; NVIDIA HBAO+ ist unter der NVIDIA-1-Way-Lizenz und wird nicht verwendet). Bleibt nur, wenn es bei ähnlicher Qualität schneller als GTAO oder bei gleicher Zeit besser als SSAO ist.
- Günstige Mobile-Variante, AO per Raytracing. Die Volume-Überschreibung (Art, Radius, Stärke, Potenz mit Überblendung) ist `PostProcessAmbientOcclusion` im Modul `post_process`, siehe `POSTPROCESSING.md`.

## Prüfen am PC

```
godot --path tests/gtao --rendering-method forward_plus -- --method=assao
godot --path tests/gtao --rendering-method forward_plus -- --method=gtao --quality=2
```

Ausgabezeile `GTAO method=... d=<Abstand>:<gemessen>/<Referenz>`. Optional `--out=bild.png`, `--view=top`.
