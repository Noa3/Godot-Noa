# Triplanar-Normal-Maps

Teil der Prüfung von Materialien, Schatten und Reflexionen (Rangliste: `MATERIAL_CHECKS.md`, Punkt 4).

Projekteinstellung `rendering/textures/triplanar/whiteout_normal_blend`. Standard **aus**, in neuen Projekten **an**. Wirkt auf `StandardMaterial3D`/`ORMMaterial3D` mit `uv1_triplanar` und Normal-Map, nicht auf eigene Shader.

## Befund

`BaseMaterial3D` setzt für Triplanar im Vertex-Shader pro Eckpunkt einen Tangentenrahmen passend zur **dominanten Achse** der Normalen. Im Fragment-Shader werden dann die drei Projektionen der Normal-Map **im Tangentenraum dieses einen Rahmens** gemittelt (`triplanar_texture(texture_normal, ...)`). Das stimmt nur für die dominante Projektion. Die beiden anderen Projektionen liegen im falschen Rahmen, und wo benachbarte Eckpunkte verschiedene dominante Achsen haben, wird der Rahmen über das Dreieck interpoliert und wechselt blockweise. Sichtbar sind Blöcke und Kanten auf Kugeln, Hängen, Gelände und CSG (siehe Bild).

## Korrektur

Mit der Einstellung an werden die drei Projektionen nach dem Whiteout-Verfahren gemischt (Ben Golus, "Normal Mapping for a Triplanar Shader"): jede Projektion wird mit der Oberflächennormalen gekippt, in Welt- oder Objektraum zurückgedreht und nach den Triplanar-Gewichten gemittelt. Das Ergebnis geht an den Renderer als Normal-Map in einem Rahmen, der im Fragment-Shader aus der Normalen gebaut wird, das Ergebnis hängt nicht vom Rahmen ab. Kosten: ein paar Dutzend Rechenbefehle je Pixel, nur bei Triplanar-Materialien mit Normal-Map.

## Messung

- **Rechnung** (Python, 200 000 Punkte auf einer Kugel, Bump-Höhe als Funktion, richtige Normale über den Gradienten der Höhe): mittlerer Winkelfehler 7,9° bisher gegen 1,8° mit Whiteout (95 % der Punkte: 19,8° gegen 4,2°). Auch nahe den Achsen: 4,6° gegen 1,5°.
- **Bild** (`tests/triplanar_normal`, Software-Vulkan): eine Kugel mit Buckel-Normal-Map gegen eine Referenz, die dieselben Buckel direkt aus der Höhe rechnet. Mittlere Abweichung (Helligkeit 0 bis 1) von der Referenz:

| Überblendschärfe | bisher | neu |
|---|---|---|
| 0,5 (Standard) | 0,079 | 0,030 |
| 1,0 | 0,078 | 0,043 |
| 20 | 0,062 | 0,054 |

  Eine ebene Fläche (nur eine Projektion) liegt bei 0,019, das ist die Messgrenze durch die 8-Bit-Textur. Bild: `/mnt/project-files/materialien/triplanar-normal-map-vergleich.png`.
- Test starten: `godot --path tests/triplanar_normal --rendering-method forward_plus -- [--sharp=0.5] [--zoom] [--world] [--flat] [--out=bild.png]`, Zeile `TRIPLANAR ...`. Einstellung in dessen `project.godot` umschalten.

## Noch offen

Materialien mit eingeschalteter Detail-Ebene (`detail_enabled`) und Bent-Normal-Maps laufen weiter über den alten Weg, weil die Detail-Normal-Map im Tangentenrahmen des Netzes kombiniert wird.
