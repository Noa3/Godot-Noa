# Mass objects benchmark

Moves N objects (position += velocity * delta) as nodes with a script, as arrays in a script loop, and as arrays with `PackedMath`, and times building a 2D MultiMesh buffer. Nothing is drawn: this measures the CPU side of one frame.

    godot --headless --path . -s bench.gd

Use an optimized editor build. See `docs/godot-noa/PACKED_MATH.md`.
