# Sorting layers

Draw order in 2D through **named layers** instead of bare Z numbers.

- Project setting `rendering/2d/sorting/layers`: an ordered list, **further down = further in front**. Default: `Default`.
- Every `CanvasItem` (sprites, TileMapLayer, Control, ...) has two new fields in the inspector under **Ordering**: **Sorting Layer** (a name from the list) and **Order in Layer** (an integer, higher = further in front, about -511 to 511).
- Sorting first by layer, then by order in layer, then (as before) by tree order or Y-sort.

## Existing scenes stay the same
The default of **Sorting Layer** is *empty* = off. Then `z_index` and `z_as_relative` apply as always. If a layer is set, it replaces both (they are read-only in the inspector then).

Internally the layer is converted into an absolute Z index, around the layer `Default`, which sits at Z index 0. Nodes without a layer (Z index 0) therefore mix with the layer `Default`. The more layers, the smaller the value range of order in layer (up to 8 layers: about ±511).

A layer that is no longer in the list counts as `Default`. If the list is changed or reordered, all nodes with a layer re-sort at once.

## Script
```gdscript
sprite.sorting_layer = &"Characters"
sprite.order_in_layer = 3
var layers := CanvasItem.get_sorting_layer_names()
```

## For the Unity import
Unity sorting layers (name, order) are taken over one to one into the list, and `sortingLayerID`/`sortingOrder` of a renderer become `sorting_layer`/`order_in_layer`. Names and order are deliberately kept as in Unity.

## Test
`tools/godot-noa/tests/sorting_layers`: four checks (layer beats tree order, order in layer, unchanged z_index scene, mixing with nodes without a layer) and a re-sort of the list at run time; prints `RESULT PASS`.
