# Materialtypen: Stoff, Irisieren, Haut, Haar, Augen

Modul `material_types` (abschaltbar mit `module_material_types_enabled=no`, fällt in Slim-Builds weg, wenn das Projekt
keine der Klassen benutzt). Bestehende Projekte ändern sich nicht: es ändert sich nur etwas, wenn man eines der
Materialien zuweist.

## Was Godot schon hat und was fehlt (am Quellcode geprüft, 4.9-dev)

| Stoff | Godot-Standard (`BaseMaterial3D`) | Hier |
|---|---|---|
| Stoff, Samt, Satin | nur `rim` (ein Randlicht). Kein Sheen-Modell. | `SheenMaterial` (Charlie-Verteilung) |
| Irisieren (Autolack, Seifenblase) | nichts | `IridescentMaterial` (Dünnschicht-Interferenz, genähert) |
| Haut | Streuung unter der Haut (`subsurf_scatter`, Haut-Modus), Transmission, Rim. Kein Porenpaket, keine rötlichen Falten. | `SkinMaterial` (nutzt dieselbe Streuung, dazu Poren, Fuzz, Ambient-Occlusion mit Hautfarbe, Maske) |
| Haar | Anisotropie (`anisotropy`) | `HairMaterial` (Wurzel-zu-Spitze-Farbe, Fließrichtung, Karten mit Alpha-Schnitt, Durchscheinen) |
| Augen | nichts | `EyeMaterial` (Iris unter der Hornhaut mit Parallaxe, Pupille, Lederhaut, Äderchen) |

## Aufbau

Alle fünf sind `ShaderMaterial`s mit einem fest eingebauten Shader (Basisklasse `ShaderPresetMaterial`). Der Shader
gehört zur Klasse: er wird nicht angezeigt und nicht mit der Szene gespeichert (eine Szene enthält nur die Einstellungen,
im Test 92 Byte für ein Hautmaterial), eine spätere Verbesserung des Shaders wirkt also in allen Szenen. Weil es
`ShaderMaterial`s sind, gehen `set_shader_parameter()`, Animation und `next_pass` wie gewohnt. Wer den Shader ändern
will, kopiert den Code in ein eigenes ShaderMaterial (der Code steht in `modules/material_types/material_types.cpp`).

## Die Materialien

- **SheenMaterial**: Lambert-Diffus plus Sheen-Anteil aus der Charlie-Verteilung mit Neubelt-Sichtbarkeit (das
  Stoffmodell von Filament, öffentlich dokumentiert). Eigene `light()`-Funktion: der Sheen kommt von den Lichtern der
  Szene (Richtungs-, Omni-, Spotlicht), das Umgebungslicht beleuchtet den Stoff wie eine raue Fläche.
- **IridescentMaterial**: Weglängenunterschied im Film für Rot, Grün, Blau (650/532/450 nm) aus Dicke, Brechzahl und
  Blickwinkel; das Ergebnis färbt die Spiegelung (der Film verhält sich wie ein farbiges Metall). Eine Textur kann die
  Dicke ändern. Eine Näherung für den Look, keine Messung.
- **SkinMaterial**: Streuung im Haut-Modus mit Maske, Durchscheinen dünner Stellen (Forward+), ein zweites
  Normalenbild für Poren, AO mit roter Tönung, Fuzz am Rand. Streuung nur in Forward+.
- **HairMaterial**: für Haar aus Karten. Farbe Wurzel bis Spitze entlang V, Strähnen-Textur (Alpha schneidet die
  Strähnen), Fließ-Textur für die Richtung des Glanzes, Durchscheinen, beidseitig. Ein Glanzstreifen je Licht (die
  eingebaute Anisotropie), nicht zwei wie im vollen Haarmodell. Compatibility hat keine Anisotropie.
- **EyeMaterial**: Netzgitter mit der Iris als Scheibe um `iris_center` mit `iris_radius` in UV. Die Iris liegt
  `iris_depth` unter der Oberfläche und verschiebt sich mit dem Blickwinkel (Parallaxe); Tangentenraum aus den
  Bildschirm-Ableitungen, das Netz braucht keine Tangenten. Iris-Farben, Strahlenmuster, dunkler Rand, Pupille
  (animierbar), Lederhaut mit Äderchen, nasser Glanz. Texturen ersetzen die berechneten Teile.

## Test

`tests/material_types` (`--only=<name>`, `--plain`, `--rot`, `--param=name=wert`, `--save`). In der Cloud
(Software-Vulkan, 960×540):

- Alle fünf Shader übersetzen ohne Fehler in Forward+, Mobile und Compatibility.
- Speichern und Laden: die `.tres` enthält keinen Shader-Code (92 Byte), die Einstellung bleibt erhalten, zwei
  Instanzen teilen sich einen Shader.
- Augenparallaxe: bei 35° Drehung rückt die Pupille mit `iris_depth` 0,045 sichtbar gegenüber 0 (um rund 10 Pixel).
- Bild: `/mnt/project-files/materialtypen/materialtypen-forward.png` (Stoff, Irisieren, Haut, Haar, Auge, zum Vergleich
  Standardmaterial).

Beim ersten Mobile-Lauf übersetzte der Hautshader nicht (`light_compute`, Durchscheinen); das Durchscheinen ist deshalb
nur in Forward+ eingeschaltet (`#if CURRENT_RENDERER == RENDERER_FORWARD_PLUS` geht in Shader-Ressourcen).

## Grenzen (ehrlich)

- Nur Software-Vulkan geprüft. Bildzeit, Aussehen mit echten Texturen (Haut, Haar, Iris) und mit
  Umgebungslicht und Reflexionen sind am PC zu prüfen. Die Testbilder zeigen Kugeln und Karten ohne Kunstwerk-Texturen.
- Haut: kein Zwei-Keulen-Glanz (Öl), keine Krümmungs-abhängige Streuung. Die Streuung ist die der Engine
  (Bildschirmraum, braucht Forward+).
- Haar: kein Marschner-Modell, keine Schatten-Tiefenkarten für Strähnen, keine Simulation. Wer Haar als Linien
  (Strands) rendern will, braucht mehr als ein Material.
- Auge: keine Kaustik an der Iris, keine Verformung der Pupille; die UV-Anordnung muss zum Netz passen.
- Sheen und Irisieren wirken nur auf Lichter (Sheen) beziehungsweise auf Spiegelung (Irisieren) wie beschrieben,
  nicht auf Pfad-Verfolgung (nicht getestet).

## Licht durch dünne Teile in Zentimetern: `TranslucentMaterial` und die Dicke der Haut

(Nachtrag, auf diesem PR; braucht PR 322 `exact_thickness` für die Zentimeterwerte, in neuen Projekten an.)

Befund: Godots Transmittance-"Tiefe" ist die Dicke, bei der das Licht ganz weg ist, geteilt durch etwa 8 (Licht = `exp(-(8,25 * Dicke / Tiefe)^2)`). Wer "Tiefe 0,5" einstellt, bekommt schon nach 6 cm kein Licht mehr, und mit der alten Schattenverschiebung (5 cm) liest sich jedes dünne Teil als mindestens 5 cm dick. Darum wirkte das Durchscheinen oft "kaputt".

- `SkinMaterial`: der Parameter `transmittance_depth` heißt jetzt `light_distance_cm` (Standard 0,6): die Strecke in Zentimetern, nach der das durchscheinende Licht auf 37 % gefallen ist. Ohren (etwa 0,5 cm) leuchten, Wangen (mehrere cm) nicht.
- `TranslucentMaterial` (neu): Wachs, Blatt, Marmor, Schnee. Die Eigenschaft `preset` füllt Farbe, Rauheit, Streuung und Licht-Entfernung; sie wird nicht gespeichert, die Werte schon. Entfernungen: Haut 0,6 cm, Wachs 1,5, Blatt 1,0 (geht schon mit einem doppelseitigen Quad), Marmor 0,85, Schnee 4,0. Haut und Marmor folgen den Diffusionslängen aus Jensen et al. 2001 (rund 0,4 cm und 0,85 cm für Rot), die anderen sind geschätzt (künstlerisch).
- Licht: braucht ein Licht mit Schatten (die Dicke kommt aus der Schattenkarte), nur Forward+. `sss_strength` skaliert Streuung und Durchscheinen zugleich (so rechnet die Engine).
- Hinweis im Inspector (Editor): bei Materialien mit Transmittance (SkinMaterial, TranslucentMaterial, StandardMaterial3D mit Transmittance) erscheint eine gelbe Zeile, wenn in der bearbeiteten Szene kein sichtbares Licht Schatten wirft, und eine zweite, wenn `exact_thickness` aus ist.
- **Wenn `exact_thickness` aus ist** (Projekte, die vor PR 322 angelegt wurden): die Schattenverschiebung des Lichts (5 cm) zählt als Dicke. Teile dünner als etwa 5 cm wirken dann etwa 5 cm dick, Voreinstellungen mit Licht-Entfernung unter etwa 2 cm (Blatt, Marmor, Haut) zeigen wenig oder nichts, nur Schnee (4 cm) scheint noch durch. Abhilfe: die Einstellung einschalten (Projekteinstellungen, Rendering, Environment, Subsurface Scattering, Exact Thickness; ändert das Aussehen anderer Materialien mit Transmittance) oder beim Licht die Transmittance-Verschiebung verkleinern. Der Inspector-Hinweis sagt das.
- **Blatt = Backlight, nicht Schattenkarte** (Nachtrag): die Dicke eines Blatts ist fest, also misst die Voreinstellung sie nicht aus der Schattenkarte, sondern setzt `BACKLIGHT` (Licht von hinten, Parameter `backlight_color` und `backlight_strength`, Streuung `sss_strength` = 0). Das sieht in jeder Entfernung gleich aus, geht auch in Mobile und Compatibility, und andere Objekte beschatten das Blatt weiter. Messung (Karte wächst mit der Entfernung, Standard-Kaskaden, durchgelassenes Licht): Schattenkarte 0,3612 bei 2 m und 8 m, 0,0000 bei 30 m und 80 m; Backlight 0,2142 bei 2, 8, 30 und 80 m (Mobile 0,2162, Compatibility 0,3731, überall konstant). Bild: `/mnt/project-files/sss/blatt_entfernung.png`. Nachtrag zu Compatibility: der Wert 0,3731 war zu hoch, weil Compatibility Farb-Uniforms (`source_color`) nicht nach linear umrechnet und nur `ALBEDO` und `EMISSION` selbst umrechnet; `BACKLIGHT` bekam also sRGB-Werte. Der Shader rechnet `backlight_color` in Compatibility jetzt selbst um: ohne Schatten Forward+ 0,2142, Mobile 0,2162, Compatibility 0,2180; mit grauer Farbe 0,5 jeweils 0,0675, 0,0685 und 0,0688. Mit einem schattenwerfenden Richtungslicht ist Compatibility auch bei einem einfachen `StandardMaterial3D` heller als Forward+ (Mitte der Fläche, Grünkanal 0,81 gegen 0,71), das liegt an der Engine und nicht am Material (Schattenlichter werden in Compatibility als zusätzlicher Durchgang addiert; die Zahlen passen zu einer Addition im sRGB-Raum, geprüft ist das nicht). Test: `--noshadow=1` schaltet den Schatten aus, `--setcolor=1` setzt `backlight_color` auf Grau 0,5, `--std=1` nimmt ein `StandardMaterial3D`, `--front=1` beleuchtet von vorn.
Wer Transmittance für ein Blatt will, setzt `sss_strength` > 0 und `backlight_strength` = 0 (dann gilt die Einschränkung darunter). Test: `--scene=distance --mode=backlight|transmittance --dist=<m>`.
- **Scharfe Schattenkarte nötig (für Transmittance):** die Dicke kommt aus der Schattenkarte. Bei Zentimeter-Teilen und weit entfernten Kaskaden (grobe Karte, größere Schattenverschiebung) bleibt ein Blatt dunkel; Test: Blatt mit Kaskaden (Standard) 0,0007 durchgelassen, mit einer scharfen Karte (kleine Schattendistanz) 0,36 (Karte siehe Galerie). Nah an der Kamera oder mit kleiner "Max Distance" am Licht arbeiten.
- Messung (PR 322 plus diese Klasse, Platte, Licht dahinter, relativ zur dünnen Platte, Formel in Klammern): Marmor 0,5/1/2 cm: 0,72/0,27/0,005 (0,71/0,25/0,004); Blatt 0,78/0,39/0,016 (0,78/0,37/0,018); Wachs 0,97/0,77/0,20 (0,89/0,64/0,17); Schnee 0,99/0,96/0,87 (0,98/0,94/0,78). Wachs und Schnee liegen etwas über der Formel, weil Bildwerte bei 1,0 abschneiden.
- Bild: `/mnt/project-files/sss/voreinstellungen_galerie.png` (Wachsstab, Blatt, Marmorplatte, Schneeball, Licht von hinten).
- Test: `tests/translucent_presets` (`--scene=slab --preset=wax --thick_cm=1.5`, `--scene=gallery --out=x.png`).
