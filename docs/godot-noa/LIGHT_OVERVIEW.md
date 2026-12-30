# Light overview

Project > Tools > Light Overview... opens a dock with all lights (3D and 2D), reflection probes and materials with emission enabled in the open scene.

- Search and filter (All, Lights, Reflection Probes, Emissive Materials).
- Sorting: click a column header (click again to reverse).
- Columns: On, Energy, Color, Shadows, Range. What an object does not have (for example Range on directional and 2D lights) stays empty.
- Editing a cell: tick the box or type the number directly in the table. If several rows are selected and the edited one is among them, the change applies to all.
- Bulk edit: select rows (Ctrl/Shift), choose a property and value at the bottom and press "Apply". For Energy and Range, "Multiply" scales the value instead of setting it.
- Double-click selects the object in the Inspector.
- Every change is one undo step for all affected objects.

The dock exists only in the editor and costs nothing in games. Test: `godot --headless --editor --path tools/godot-noa/tests/light_overview` prints `RESULT: PASS`.
