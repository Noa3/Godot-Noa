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

1. **Zweifarbiges Bild: Farbaufteilung ungenau.** Die Textur wird im LTC-Verfahren mit einem einzigen gefilterten Zugriff an der Schnittstelle der mittleren Richtung gelesen (`fetch_ltc_filtered_texture_with_form_factor`), nicht als Integral über die Fläche. Einfarbige Bilder sind exakt, ein rot/blaues Bild nicht: Wand bei x=-1,5, Abstand 3 m, Energie 2, Wert (R, B) gegen Integral: Forward+ (0,03, 0,04) gegen (0,040, 0,093), Mobile (0,01, 0,07). Bei 1 m: Forward+ (0,11, 0,17), Mobile (0,07, 0,26) gegen (0,131, 0,392). Forward+ mischt die Farben stärker als Mobile und beide verlieren Summenhelligkeit, obwohl beide denselben Shader-Code nutzen (Mobile mit `half`). Ursache offen, vermutlich Mip-Auswahl (`lod`) und die Randbehandlung im Atlas.
2. **Spiegelung auf glattem Boden (weißes Metall, Licht 2 m über dem Boden, Energie 2, am Spiegelpunkt).** Rauheit 0,05: scharfes Bild, richtige Seite (rot bei +X), Forward+ (1,00, 0,02, 0,05), Mobile (1,00, 0,02, 0,02). Rauheit 0,15: Forward+ (0,57, 0,02, 0,29), Mobile (0,99, 0,02, 0,12). Forward+ verwischt die Bildhälften bei steigender Rauheit viel früher als Mobile und wird dunkler. Rauheit 0,7: Forward+ (0,08, 0,00, 0,06), Mobile (0,12, 0,00, 0,05).
3. **Nahfeld.** Die Kalibrierung per Wandanschluss liefert dieselbe Helligkeit wie das Integral im Fernfeld nur mit dem Faktor π (nicht π/2): die Fläche nutzt π. Im Bereich unter 0,2 m Abstand ist der Bodenwert stark unter dem Integral (Totzone, nicht untersucht).
4. **Bild zur Laufzeit tauschen.** Kosten der Atlas-Neuberechnung nicht in der Cloud messbar (kein GPU). Das Tauschen funktioniert (`follow`), die Fläche zieht im selben Bild nach.

## SDFGI und BBLight

Die Fläche selbst ist aus GI ausgenommen, so wird ihr Licht nicht doppelt gezählt (SDFGI wertet das Licht mit Textur selbst aus). Gemessen ist das nur im Aufbau (Modus auf `GI_MODE_DISABLED`), eine Messung mit laufendem SDFGI steht am PC aus. Prüfung: Szene mit SDFGI und sichtbarer Fläche in einem Raum, dann `area_show_surface` an und aus schalten: die indirekte Helligkeit der Wände muss gleich bleiben.
