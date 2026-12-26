# 2D-GI (Rücklicht): Konzept und Prototyp

Stand: Prototyp, noch kein Node und keine Einstellungen. Prototyp: `tools/godot-noa/tests/gi_2d_proto`.

## Ziel
Helle, beleuchtete Flächen in 2D (Lampen, Lava, Neon, Sprites im Licht) strahlen Farbe und Licht auf ihre Umgebung zurück; Wände, die in `LightOccluder2D` stehen, werfen auch dieses Licht nicht durch. Abschaltbar, nur in Szenen, die den Node benutzen; ohne ihn ändert sich nichts.

## Gewählte Methode: Radiance Cascades als Fragment-Kette
Mehrere kleine Texturen (Kaskaden), je eine bei halber Auflösung des Bildes oder voller Auflösung. Kaskade 0 hat dichte Probes mit wenigen Richtungen und sieht nur nah; jede weitere Kaskade hat 2× weniger Probes je Achse, 4× mehr Richtungen und schaut 4× weiter. Von der obersten nach unten wird gemischt, die Texel-Zahl bleibt je Kaskade gleich. Ergebnis: Einfall von Licht aus allen Richtungen an jedem Pixel, mit Verdeckung durch die Occluder.

- **Eingabe** (eine Textur): RGB = das gerenderte, beleuchtete Bild als Strahlung, A = Verdeckung aus den `LightOccluder2D`-Polygonen.
- **Ausgabe**: Kaskade 0 = Einfallslicht je Pixel (HDR). Das Bild wird mit diesem Licht multipliziert/addiert (Stärke, Albedo-Näherung einstellbar).
- Nur Fragment-Shader und SubViewports, kein Compute: läuft in Forward+, Mobile und Compatibility.
- Das Bild von diesem Frame ist Eingabe, das GI-Ergebnis wird erst danach hinzugefügt, also keine Rückkopplung.

## Prototyp-Ergebnis (Cloud, Software-Vulkan und Software-OpenGL)
Drei farbige Lichtflecke und drei Wände: das Licht färbt die Umgebung, links der Wand überwiegt das rote, rechts das blaue Licht, hinter Wänden gibt es Schatten (Bild in der Projektablage unter `look-2d/gi2d-prototyp-vulkan.png`). Rayband-Streifen sind schwach sichtbar (bekannte Eigenheit der Methode, mildert sich mit mehr Kaskaden-Richtungen oder einer leichten Weichzeichnung des Ergebnisses).

- **Compatibility** liefert dasselbe Bild, aber nur mit 8 Bit je Kanal, weil HDR 2D dort nicht verfügbar ist: Helligkeit über 1 wird abgeschnitten, das Licht wirkt dunkler und kann Stufen zeigen. Plan: Strahlung für 8 Bit kodieren (Wurzelkurve) oder für Compatibility weniger Kaskaden und kleinere Reichweite.
- **Kosten**: je Texel und Frame etwa 126 Texturabrufe (Kaskaden 0 bis 5: 4 + 6 + 24·4 Marsch-Schritte, dazu 20 für das Mischen). Bei Halbauflösung von 1080p (960×540 = 0,52 Mio. Texel) sind das rund 65 Mio. Abrufe, bei voller Auflösung etwa 260 Mio. Eine heutige Grafikkarte schafft das theoretisch in unter 0,5 ms; mit Latenz und Pass-Wechseln rechne ich mit ein bis drei Millisekunden bei Halbauflösung. **Das ist eine Schätzung**: die Cloud hat keine GPU (Software-Vulkan 44 ms sagt nichts). Echte Zahl vom PC: `godot --path tools/godot-noa/tests/gi_2d_proto -- 2 6` (Halbauflösung, 6 Kaskaden) und `-- 1 7` (Volle Auflösung, 7 Kaskaden); der Prototyp gibt die GPU-Zeit der GI-Pässe aus.

## Noch offen
- Eingabe aus dem echten 2D-Renderer holen (Bild nach der 2D-Beleuchtung und Occluder-Maske aus `LightOccluder2D`), Node `GlobalIllumination2D` mit Einstellungen (Auflösung, Kaskaden, Stärke, Reichweite).
- Statt fester Schrittzahl ein Distanzfeld (Jump Flood) marschieren: dünne Wände würden nicht mehr verschluckt. Kostet etwa zehn zusätzliche Pässe bei Halbauflösung; erst messen, ob es nötig ist.
- Zeitliche Glättung gegen Flackern bei bewegten Lichtern.

## Für Licht-Strahlen und Nebel in 2D
Die gleichen Daten helfen dort: (1) die **Occluder-Maske** (Verdeckung aus `LightOccluder2D`) lässt Lichtstrahlen und Nebel an Wänden enden, (2) das **GI-Ergebnis** liefert die Streufarbe des Nebels an jedem Pixel, (3) ein **Distanzfeld** (falls wir es bauen) macht das Marschen billiger und genauer. Der Node wird die Occluder-Textur und die Einfallslicht-Textur nach außen geben.
