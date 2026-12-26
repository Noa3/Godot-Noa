# AreaLight3D: sichtbare Leuchtfläche (`area_show_surface`)

Ein `AreaLight3D` beleuchtet die Szene, ist selbst aber unsichtbar. Mit `area_show_surface = true` zeichnet das Licht zusätzlich seine eigene Fläche: ein Rechteck der Größe `area_size`, das `area_texture`, Lichtfarbe und Energie zeigt, in Lichtrichtung (-Z) blickt und bei jeder Änderung nachzieht (Farbe, Energie, Größe, Textur, `area_normalize_energy`, negatives Licht). Der Schalter ist **aus** als Standard, bestehende Szenen ändern sich nicht. Es gibt keinen eigenen Knoten, die Fläche ist ein interner, nicht gespeicherter Kindknoten des Lichts.

## Was die Fläche tut und lässt

- Sie leuchtet nicht selbst: das Licht kommt weiter vom `AreaLight3D`. Die Fläche ist nur das Bild davon.
- Sie wirft keinen Schatten (`SHADOW_CASTING_SETTING_OFF`) und verdeckt das eigene Licht nicht (gemessen, siehe unten).
- Sie ist aus SDFGI, VoxelGI und LightmapGI ausgenommen (`GI_MODE_DISABLED`). SDFGI wertet Flächenlichter samt Textur selbst aus; ohne den Ausschluss würde die helle Fläche als Emissionsfläche ein zweites Mal Licht in die Probes tragen. BBLight baut auf SDFGI auf und erbt das.
- Sie ist unverschattet und rechnet die Strahldichte `L = Farbe * Energie * π / Fläche` (Energie geteilt durch die Fläche, wenn `area_normalize_energy` an ist). Das ist die Strahldichte, die eine weiße Lambert-Wand braucht, um im Abstand mit `area_attenuation = 2.0` so viel Licht zu zeigen, wie das Licht auf sie wirft (Fernfeld).
- Compatibility: dieselbe Fläche, mit eigener sRGB-Umrechnung im Shader. Die Textur beleuchtet dort die Szene nicht (kein Textur-LTC), die Fläche zeigt sie trotzdem.

## Messungen (Cloud, Software-Vulkan/llvmpipe, `tests/area_light`)

Aufruf: `godot --path tests/area_light --rendering-method forward_plus -- --scene=<name> [Optionen]`, Szenen `calibrate`, `picture`, `reflect`, `follow`.

| Messung | Forward+ | Mobile | Compat |
|---|---|---|---|
| Fläche zeigt Strahldichte des Lichts (`calibrate`, Abstand 0,3 bis 2 m, Verhältnis) | 0,98 bis 0,996 | gleich | gleich |
| Weiße Wand, ohne Textur, Messwert gegen Integral (`picture --no-texture --le=0.5`) | 0,03 gegen 0,033 | gleich | 0,03 |
| Einfarbige Textur (weiß, grau 0,5, rot), Wandhelligkeit gegen Integral | stimmt (0,13/0,03/0,13 gegen 0,132/0,028/0,132) | gleich | Textur ohne Wirkung (gewollt) |
| Fläche, Bildhälften rot/blau, von vorn | rot links vom Betrachter, 0,78/0,01/0,01 | gleich | gleich |
| Schatten an: Wand genauso hell wie ohne (`follow --shadow`) | ja | ja | keine Schatten in Compat |
| Folgt zur Laufzeit: Farbe, Energie ×2 (Wand ×2), Textur tauschen, Größe, Normalisieren, negativ, Schalter aus (Kind verschwindet) | ja | ja | ja |

## Befunde zur Qualität (nicht in diesem PR behoben)

1. **Zweifarbiges Bild: Farbaufteilung ungenau (behoben mit Einstellung, siehe unten).** Die Textur wird im LTC-Verfahren mit einem einzigen gefilterten Zugriff an der Schnittstelle der mittleren Richtung gelesen (`fetch_ltc_filtered_texture_with_form_factor`), nicht als Integral über die Fläche. Einfarbige Bilder sind exakt, ein rot/blaues Bild nicht: Wand bei x=-1,5, Abstand 3 m, Energie 2, Wert (R, B) gegen Integral: Forward+ (0,03, 0,04) gegen (0,040, 0,093), Mobile (0,01, 0,07). Bei 1 m: Forward+ (0,11, 0,17), Mobile (0,07, 0,26) gegen (0,131, 0,392).
2. **Forward+ verwischt stärker als Mobile: Ursache der Mip-Kette.** Die kleineren Stufen des Bildatlas werden in `TextureStorage::update_area_light_atlas` mit einem Gauß-Weichzeichner erzeugt, und der ist je nach Renderer ein anderer: Forward+ nimmt den Compute-Weichzeichner (7 Abgriffe, Sigma etwa 2 Texel je Stufe), Mobile den Raster-Weichzeichner (13 Abgriffe, etwa 1 Texel). Mit festem Mip-Level gemessen (Abstand 3 m, Wert Blau): Stufe 0 und 1 in beiden gleich 0,13; Stufe 2 Forward+ 0,09, Mobile 0,13; Stufe 3 Forward+ 0,06, Mobile 0,10. Dieselbe Abweichung zeigt sich in Spiegelungen (weißes Metall, Rauheit 0,15: Forward+ (0,57, 0,02, 0,29), Mobile (0,99, 0,02, 0,12)).
3. **Nahfeld.** Die Kalibrierung per Wandanschluss liefert dieselbe Helligkeit wie das Integral im Fernfeld nur mit dem Faktor π (nicht π/2): die Fläche nutzt π. Im Bereich unter 0,2 m Abstand ist der Bodenwert stark unter dem Integral (Totzone, nicht untersucht).
4. **Bild zur Laufzeit tauschen.** Kosten der Atlas-Neuberechnung nicht in der Cloud messbar (kein GPU). Das Tauschen funktioniert (`follow`), die Fläche zieht im selben Bild nach.

## SDFGI und BBLight

Die Fläche selbst ist aus GI ausgenommen, so wird ihr Licht nicht doppelt gezählt (SDFGI wertet das Licht mit Textur selbst aus). Gemessen ist das nur im Aufbau (Modus auf `GI_MODE_DISABLED`), eine Messung mit laufendem SDFGI steht am PC aus. Prüfung: Szene mit SDFGI und sichtbarer Fläche in einem Raum, dann `area_show_surface` an und aus schalten: die indirekte Helligkeit der Wände muss gleich bleiben.

## Einstellung `rendering/lights_and_shadows/area_light/accurate_texture`

Aus als Standard (bestehende Projekte sehen gleich aus), an für neue Projekte, Neustart nötig. Wirkt in Forward+ und Mobile. Zwei Teile:

- **Box-Mip-Kette:** die Stufen des Bildatlas entstehen durch bilineares Halbieren der vorherigen Stufe (genau das 2x2-Mittel), in beiden Renderern gleich, statt durch den je nach Renderer verschiedenen Gauß.
- **4 x 4 gewichtete Abfragen:** das Licht liest das Bild an 16 Punkten, verteilt über die sichtbare Fläche, jeden mit dem Gewicht cos / Abstand² seiner Lage (das Gewicht, das das Diffusintegral ihm gibt), gemittelt. Kosten: 16 statt 1 Bildabfrage je Pixel und Flächenlicht mit Bild.

Messung `--scene=picture --le=2` (R, B; Wand bei x=-1,5), Integral gegen Aus gegen An:

| Abstand | Integral | Forward+ aus | Mobile aus | Forward+ an | Mobile an |
|---|---|---|---|---|---|
| 1 m | (0,131, 0,392) | (0,11, 0,17) | (0,07, 0,26) | (0,14, 0,38) | (0,14, 0,38) |
| 3 m | (0,040, 0,093) | (0,03, 0,04) | (0,01, 0,07) | (0,05, 0,09) | (0,05, 0,09) |

Spiegelung (`--scene=reflect --metal`, Rauheit 0,15 und 0,3): mit der Einstellung in beiden Renderern gleich (Spiegelpunkt (1,00, 0,02, 0,04) bei 0,15), einfarbige Bilder bleiben exakt (grau 0,5: 0,03 gegen 0,028). Die Abfragen sind mit 4 x 4 fest gewählt; weniger (2 x 2) sind billiger, aber ungenauer (Wand 3 m, Forward+ (0,03, 0,04)). Compatibility beleuchtet nicht mit dem Bild und ändert sich nicht.
