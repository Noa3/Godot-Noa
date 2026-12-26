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
