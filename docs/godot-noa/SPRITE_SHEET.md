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

## Sprite Editor (Fenster)

Rechtsklick auf ein Bild im FileSystem-Dock, dann **Sprite Editor...**. Das Fenster arbeitet auf einer Kopie, erst **Apply** schreibt die Datei `<bild>.sheet.tres` neben das Bild (eine `SpriteSheet`-Resource); **Cancel** verwirft alles.

- **Slices**-Modus: auf leere Fläche ziehen schneidet einen neuen Ausschnitt, ein Ausschnitt lässt sich verschieben, an den acht Griffen in der Größe ändern, **Entf** löscht ihn.
- **Pivot & Borders**-Modus: den roten Pivot und die grünen 9-Slice-Linien ziehen. Der Pivot rastet an Ecken, Kanten und Mitte ein.
- **Slice by Grid...** und **Slice Automatically...** rufen `slice_grid` und `slice_automatic` auf. **Generate Outline** zeichnet den Umriss nach (violett).
- Rechts stehen Name, Position, Größe, Pivot (Vorgaben oder Zahlen), Ränder und Umriss-Einstellungen für den gewählten Ausschnitt.
- **Add Sprite to Scene** legt den Ausschnitt als `Sprite2D` (Ursprung = Pivot) unter den gewählten Knoten oder die Szenenwurzel, rückgängig machbar. Mit dem Haken „With collision from outline“ wird ein `StaticBody2D` mit `CollisionPolygon2D` aus dem Umriss daraus.
- Mausrad zoomt, mittlere oder rechte Maustaste verschiebt die Ansicht, **Fit** passt ein.

Prüfung in der Cloud: `tools/godot-noa/tests/sprite_editor` (öffnet das Fenster im echten Editor und bedient es). Im Fenster gibt es **Undo** und **Redo** (Knöpfe oben, Strg+Z und Strg+Umschalt+Z im Bild); **Cancel** verwirft alles.
