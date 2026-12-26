# Sorting Layers (wie in Unity)

Zeichenreihenfolge in 2D über **benannte Ebenen** statt nackter Z-Zahlen.

- Projekteinstellung `rendering/2d/sorting/layers`: geordnete Liste, **weiter unten = weiter vorn**. Standard: `Default`.
- Jeder `CanvasItem` (Sprites, TileMapLayer, Control, ...) hat im Inspector unter **Ordering** zwei neue Felder: **Sorting Layer** (Name aus der Liste) und **Order in Layer** (ganze Zahl, höher = weiter vorn, etwa -511 bis 511).
- Wie Unity: erst nach Ebene, dann nach Order in Layer, dann (wie bisher) nach Baumreihenfolge beziehungsweise Y-Sort.

## Bestehende Szenen bleiben gleich
Standard von **Sorting Layer** ist *leer* = aus. Dann gelten `z_index` und `z_as_relative` wie immer. Ist eine Ebene gesetzt, ersetzt sie beide (im Inspector sind sie dann schreibgeschützt).

Intern wird die Ebene in einen absoluten Z-Index umgerechnet, rund um die Ebene `Default`, die bei Z-Index 0 liegt. Knoten ohne Ebene (Z-Index 0) mischen sich also mit der Ebene `Default`, so wie Unity-Objekte standardmäßig in `Default` liegen. Je mehr Ebenen, desto kleiner der Wertebereich von Order in Layer (bis 8 Ebenen: etwa ±511).

Eine Ebene, die nicht mehr in der Liste steht, zählt als `Default`. Wird die Liste geändert oder umsortiert, sortieren sich alle Knoten mit Ebene sofort neu.

## Skript
```gdscript
sprite.sorting_layer = &"Characters"
sprite.order_in_layer = 3
var layers := CanvasItem.get_sorting_layer_names()
```

## Für den Unity-Import
Unity-Sortierebenen (Name, Reihenfolge) werden 1:1 in die Liste übernommen, `sortingLayerID`/`sortingOrder` eines Renderers werden zu `sorting_layer`/`order_in_layer`. Namen und Reihenfolge sind absichtlich wie in Unity.

## Test
`tools/godot-noa/tests/sorting_layers`: vier Prüfungen (Ebene schlägt Baumreihenfolge, Order in Layer, unveränderte z_index-Szene, Mischung mit Knoten ohne Ebene) und eine Neusortierung der Liste zur Laufzeit; druckt `RESULT PASS`.
