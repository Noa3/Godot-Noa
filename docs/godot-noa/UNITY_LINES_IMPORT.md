# Unity import: splines, trail renderer, line renderer

The Unity import (`modules/unity_import`) also converts these components. Everything is our own code written to the publicly documented settings; no Unity code.

| Unity | GodotN | Note |
| --- | --- | --- |
| `SplineContainer` (Splines package) | `Path3D` with `Curve3D`, with the Spline Kit installed `SplinePath3D` | several splines in the container: one node "Spline n" per curve |
| Knot: position, TangentIn/Out, rotation | Point with in/out handle (tangents in knot space, rotated by the knot rotation, Z mirrored) | the knots' twist is not taken over |
| Tangent mode (AutoSmooth, Linear, Mirrored, Continuous, Broken) | `SplinePath3D.point_modes`: Smooth, Linear, Mirrored, Aligned, Free | without the Spline Kit only the handles; if the mode is missing in the file it is inferred from the handles |
| `m_Closed` | `Curve3D.closed` | |
| `TrailRenderer` | `Trail3D` (engine) | Time = `lifetime`, Min Vertex Distance = `min_section_length`, width, width curve, colour gradient, alignment (View = billboard, Transform Z = local), texture mode Stretch/Tile, Emitting |
| `LineRenderer` | `RibbonLine3D` of the Spline Kit (if installed), otherwise a simple mesh | positions, loop, use world space, width, width curve, colour gradient, corner and cap vertices, alignment, texture mode |
| Material of trail/line | Texture and colour from the converted material, additive blending is detected | |

With the Spline Kit, the "Smooth" mode (AutoSmooth) recomputes the handles itself, so the handles Unity stored for these knots apply exactly only without the kit. The curve stays smooth while editing.

Not converted (listed in the import report): knot twist, autodestruct, corners/caps on the trail, the texture modes Distribute/Repeat/Static on the trail, gradient in the linear colour space. `SplineExtrude`, `SplineAnimate` and other scripts of the Splines package stay, like any C# script, in the metadata `unity_components` (fields).

The Spline Kit is an optional package. Without it, the line renderer becomes a mesh that always faces the camera (alignment "View") or lies flat in the Z plane (alignment "Transform Z"), without corner and cap rounding.

**Not checked against a real Unity file.** The field names come from the documentation and the known layout of the text serialisation; the sample scene in `tests/unity_lines_import` is written to that layout. With a real scene containing splines, please look at the report and the result.

Test: `tests/unity_lines_import` (`make_sample.py`, `test.gd`, instructions at the top of `test.gd`).
