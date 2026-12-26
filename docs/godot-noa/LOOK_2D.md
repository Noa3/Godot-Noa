# Modul `look_2d`: Licht und Aussehen in 2D

Ziel: 2D-Spiele sollen mit wenig Handarbeit gut aussehen und sich für Unity-Umsteiger vertraut anfühlen.
Alles ist ein eigenes, abschaltbares Modul (`module_look_2d_enabled=no`). Es ist reiner Editor-Code und fehlt deshalb in jedem Export.

## Stand der Lücken (Code-Stand 4.9-dev, 2026-12-26)

Schon vorhanden und nicht neu gebaut: Autoschnitt von Sprite-Sheets im SpriteFrames-Editor, Light2D mit PCF-Schatten und `shadow_smooth`, Normal-/Specular-Maps über `CanvasTexture`, HDR 2D mit Glow, TileSet-Terrains, Integer-Skalierung.

Fehlt noch (Reihenfolge der Umsetzung): Normal-Map-Einrichtung per Klick (erledigt), Spot-Kegel (erledigt), Export-Atlas, 2D-GI (Rücklicht), Sorting Layers, Sprite-Editor-Metadaten (Pivot, 9-Slice), Export-Atlas, Sprite Shape, Regel-Kacheln, Kamera-Schalter, Unity-2D-Import.

## Light Maps im Inspector (Stufe 1)

Ein `Sprite2D` zeigt unter der Textur den Block **Light Maps** mit Zeilen für Normal Map und Specular Map:

- **Find** sucht neben dem Bild nach `name_n`, `name_normal`, `name_normals`, `name_nrm`, `name_normalmap` (Normal) beziehungsweise `name_s`, `name_specular`, `name_spec`, `name_mask`, `name_m` (Specular), jeweils mit `-` statt `_` und in Groß-/Kleinschreibung, mit den Endungen png, webp, jpg, jpeg, tga, exr, bmp.
- **Choose...** wählt eine Datei von Hand.
- Das Entfernen-Symbol löscht die Map. Ist es die letzte, bekommt der Sprite wieder das einfache Bild zurück.

Beim ersten Setzen wird die Textur in eine `CanvasTexture` verpackt (Diffuse = bisheriges Bild). Das ist genau das, was man bisher von Hand anlegen musste; gespeichert wird eine normale `CanvasTexture`, die auch ohne das Modul funktioniert. Jede Änderung ist ein Undo-Schritt.

Nicht Teil dieser Stufe: AnimatedSprite2D, TileMap-Kacheln (TileSet kennt keine Normal-Maps), automatisches Umstellen der Import-Einstellung `compress/normal_map`.

## SpotLight2D (Stufe 2)

`SpotLight2D` ist ein `PointLight2D` mit Kegel: `cone_angle` (Öffnungswinkel), `inner_cone_angle` (heller Kern, dazwischen weicher Übergang), `inner_radius` (Anteil des Radius mit voller Helligkeit) und `falloff` (Exponent der Abnahme zum Rand). Der Kegel zeigt entlang der lokalen +X-Achse, gedreht wird mit dem Node. Die Größe stellt man wie bei jedem `PointLight2D` mit `texture_scale` ein.

Die Textur wird aus den Werten erzeugt (256×256, nicht gespeichert, beim Eintritt in den Baum neu gebaut). Deshalb ist kein Shader und kein Renderer-Code geändert: es läuft in Forward+, Mobile und Compatibility, Schatten, Energie, Farbe, Blend-Modus und Light-Masks gelten wie gewohnt. Ein Projekt ohne `SpotLight2D` merkt nichts. Testprojekt: `tools/godot-noa/tests/spot_light_2d` (schreibt `spot.png` in den Benutzerordner).
