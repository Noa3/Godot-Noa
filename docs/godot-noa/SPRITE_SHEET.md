# Modul `sprite_sheet`: Sprite-Daten an der Textur (Stufe 1)

Unitys Sprite Editor gibt einer Textur benannte Ausschnitte mit **Pivot**, **9-Slice-Rand** und **Umriss**. Godot hat davon nur Teile (Autoschnitt im SpriteFrames-Editor, Umriss-Umwandlung im Sprite2D-Menü), aber nichts, was an der Textur hängt. Dieses Modul schließt das mit zwei Ressourcen. Abschaltbar mit `module_sprite_sheet_enabled=no`.

## Klassen
- **`SpriteSlice`**: `slice_name`, `rect` (Pixel), `pivot` (Bruchteil von links oben, `(0.5, 0.5)` = Mitte, `(0.5, 1)` = Mitte unten), `border` (links, oben, rechts, unten in Pixeln), `outline` (Pixel, relativ zur linken oberen Ecke des Ausschnitts).
- **`SpriteSheet`**: `texture` und `slices`. Als `.tres` speicherbar, im Inspector bearbeitbar.

## Funktionen
- `slice_grid(cell_size, offset, padding, skip_empty, prefix, replace)`: Raster; leere Zellen werden ausgelassen.
- `slice_automatic(alpha_threshold, min_size, merge_distance, prefix, replace)`: ein Ausschnitt je zusammenhängender Fläche sichtbarer Pixel; zu kleine Flecken werden ignoriert, nahe Teile (z. B. Arm neben Körper) lassen sich zusammenfassen; Reihenfolge wie beim Lesen (Zeilen von oben, links nach rechts).
- `generate_outline(index, alpha_threshold, epsilon)`: Umriss der undurchsichtigen Pixel (für Kollision oder Licht-Occluder).
- `get_slice_texture(name)`: `AtlasTexture` des Ausschnitts (mit `filter_clip`).
- `create_sprite(name)`: `Sprite2D`, dessen Node-Ursprung der Pivot ist.
- `create_nine_patch(name)`: `NinePatchRect` mit Rändern aus `border`, Pivot am Ursprung.

## Gemessen / getestet
Cloud, Software-Vulkan, `tools/godot-noa/tests/sprite_sheet` (`RESULT PASS`): Raster mit und ohne leere Zellen, Autoschnitt mit Fleck und Zusammenfassen, Lesereihenfolge, Pivot-Versatz, Neun-Teile-Ränder, Umriss in Ausschnitt-Koordinaten, Speichern und Neuladen.

## Noch offen (Stufe 2)
Das **Fenster** dazu: Rechtsklick auf eine Textur > „Sprite Editor“, Ausschnitte ziehen, Pivot und Ränder anfassen, Raster-/Autoschnitt per Knopf, Vorschau, danach Ausschnitt per Ziehen in die Szene (fertiger Sprite mit Pivot und Umriss als Kollision). Dazu optional ein Importer, der `SpriteSheet` neben der Textur ablegt. Stufe 1 ist absichtlich ohne Oberfläche, damit die Datenstruktur und die Algorithmen unabhängig getestet sind.
