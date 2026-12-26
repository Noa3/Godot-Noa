# Detail-Normal-Maps

Teil der Prüfung von Materialien, Schatten und Reflexionen (Rangliste: `MATERIAL_CHECKS.md`, Punkt 5).

Projekteinstellung `rendering/textures/detail_normal/whiteout_blend`. Standard **aus**, in neuen Projekten **an**. Wirkt auf `StandardMaterial3D`/`ORMMaterial3D` mit aktivierter Detail-Ebene und Normal-Map.

## Befund

Die Detail-Ebene von `BaseMaterial3D` rechnet `mix(NORMAL_MAP, detail_normal, detail_albedo.a)`. Wo die Detail-Albedo deckt (Alpha 1, auch ohne Maske), **ersetzt** die Detail-Normal-Map die Basis-Normal-Map. Die grobe Form der Basis geht dort verloren, und eine flache Detail-Normal-Map löscht die Basis ganz. Unity (Detail Normal Map) und gängige PBR-Pipelines legen das Detail dagegen auf die Basis.

## Korrektur

Mit der Einstellung wird die Detail-Normale per Whiteout-Blend (öffentliche Technik, Ben Golus 2017) auf die Basis gelegt: `normalize(vec3(n_basis.xy + n_detail.xy, n_basis.z * n_detail.z))`. Alpha der Detail-Albedo und die Detail-Maske steuern weiter, wie stark die kombinierte Normale gegenüber der Basis gilt. Kein Zusatz-Texturzugriff, ein paar ALU-Befehle.

## Messung

`tests/detail_normal`: Quadrat mit grober Basis-Bump-Map (2 Wellen) und feiner Detail-Bump-Map (12 Wellen) gegen eine Referenz, die beide Höhenfelder addiert. Effektivwert der Pixeldifferenz (linear, Forward+, lavapipe):

| Fall | Aus (alt) | An (neu) |
|---|---|---|
| Basis + Detail | 0,156 | 0,031 |
| Nur Detail (Basis flach) | 0,031 | 0,032 |
| Nur Basis (Detail flach) | 0,161 | 0,020 |

Nur Basis ohne Detail-Normale als Vergleich: 0,034. Die Kombination liegt damit so nah an der Referenz wie jede der beiden Ebenen allein.

## Prüfliste für den PC

`godot --path tests/detail_normal -- --out=bild.png` mit der Einstellung `false` und `true` (Zeile in `project.godot`). Erwartet: `DETAIL whiteout=true rms=` etwa 0,03 und deutlich kleiner als `base_only=`. Mit `--detail-only` und `--base-only` die Zeilen der Tabelle. Mobile und Compatibility nutzen denselben generierten Material-Shader.
