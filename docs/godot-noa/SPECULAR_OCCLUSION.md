# Spekular-Verdeckung relativ zur Umgebung

Teil der Prüfung von Materialien, Schatten und Reflexionen (Rangliste: `MATERIAL_CHECKS.md`, Punkt 3).

Projekteinstellung `rendering/reflections/specular_occlusion/relative_to_environment`. Standard **aus**, in neuen Projekten **an**. Wirkt in Forward+, Mobile und Compatibility, wenn keine Bent-Normal-Map benutzt wird.

## Befund

Ohne Bent-Normal-Map dimmt Godot die indirekten Reflexionen mit der **absoluten Helligkeit des Umgebungslichts** (`min(luminanz * 8, 1)`). Das Umgebungslicht ist aber auch ein Regler des Künstlers (`ambient_light_energy`, Farbe), nicht nur ein Maß dafür, wie viel Himmel ein Punkt sieht. Wird es kleiner als etwa 0,125, verschwinden die Reflexionen, obwohl nichts verdeckt ist: bei Energie 0,03 bleiben in Forward+ 23 % der Reflexion, bei 0,01 noch 8 %, in Mobile und Compatibility fast nichts. Mit Ambient-Occlusion-Textur wird die Verdeckung doppelt angewandt (AO verdunkelt das Umgebungslicht, und dessen Helligkeit verdunkelt dann noch die Reflexion).

## Korrektur

Mit der Einstellung wird die Helligkeit des Umgebungslichts durch die Helligkeit des **unverdeckten Umgebungslichts der Umgebung** (vor GI, Probes und AO) geteilt. Die Verdeckung ist damit der Anteil des Umgebungslichts, der ankommt: 1 ohne AO, AO-Wert mit AO, kleiner in GI-Bereichen, die dunkler sind als der Himmel. Das alte Ergebnis ist die Untergrenze (`max(alt, relativ)`), nichts wird dunkler als vorher. Bei Umgebungshelligkeit unter 0,001 (keine Umgebung) und mit Lightmaps bleibt es beim alten Verfahren. Kein Zusatz-Texturzugriff.

## Messung

`tests/specular_occlusion`: schwarze Dielektrikum-Kugeln (nur Spekular) unter konstantem Himmel 0,5, `ambient_light_energy` 1 / 0,3 / 0,1 / 0,03 / 0,01. Mittlere Kugelhelligkeit (linear), die Reflexion sollte nicht von der Energie abhängen:

| Renderer | Einstellung | 1,0 | 0,3 | 0,1 | 0,03 | 0,01 |
|---|---|---|---|---|---|---|
| Forward+ | aus | 0,0221 | 0,0205 | 0,0163 | 0,0050 | 0,0017 |
| Forward+ | an | 0,0221 | 0,0205 | 0,0200 | 0,0203 | 0,0217 |
| Mobile | aus | 0,0209 | 0,0193 | 0,0149 | 0,0042 | 0,0003 |
| Mobile | an | 0,0209 | 0,0193 | 0,0188 | 0,0192 | 0,0205 |
| Compat | aus | 0,0095 | 0,0088 | 0,0069 | 0,0020 | 0,0001 |
| Compat | an | 0,0095 | 0,0088 | 0,0085 | 0,0087 | 0,0093 |

Mit AO-Textur 0,05 (`--ao=0.05`) bleibt die Verdeckung erhalten und hängt nicht mehr von der Energie ab: Forward+ aus 0,0091 / 0,0025 / 0,0009 / 0,0003 / 0,0000, an 0,0091 / 0,0084 / 0,0082 / 0,0084 / 0,0089 (ohne AO 0,0221). Mobile und Compat verhalten sich gleich.

## Grenzen

- GI-Bereiche ohne AO (Innenräume mit SDFGI) werden wie vorher verdeckt, solange das GI dunkler als der Himmel ist; ist der Himmel selbst fast schwarz (Nacht), gibt es auch keine Reflexion, die lecken könnte.
- Nicht gemessen: Bildzeit (ein Skalar mehr, eine Division) und Innenräume mit SDFGI/VoxelGI.

## Prüfliste für den PC

`godot --path tests/specular_occlusion -- --out=bild.png` mit Einstellung `false` und `true` (Zeile in `project.godot`), je Forward+, Mobile und Compatibility. Erwartet: `SPECOCC relative=true` fast gleiche Zahlen in allen Energien, `relative=false` fallen ab. Mit `--ao=0.05` bleiben die Zahlen klein. Dazu eine Szene mit Innenraum und SDFGI ansehen: Reflexionen des Himmels dürfen nicht in den Raum lecken.
