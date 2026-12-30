# Prefab variants: overrides against the base

A variant is an inherited scene (Project > Tools > Prefab: Create Variant...). When a variant is open and no prefab instance node is selected, **Prefab: Overrides...** (the same dialog as for instances) shows the variant's overrides against its base:

- changed properties (also on the root node), with a Revert button: resets the value to that of the base (Ctrl+Z works);
- nodes added in the variant ("Added node"); Revert removes them.
- Inherited nodes cannot be deleted in Godot, so there is no "Removed".

**Apply** (single or "Apply All") writes the override into the **base scene** (like "Apply to Base" in Unity). This changes all other variants and instances of the base and cannot be undone with Ctrl+Z; the button's tooltip says so. Afterwards the value is no longer an override of the variant.

Instances of a variant in another scene work as before (overrides against the variant).

Test: `godot --headless --editor --path tools/godot-noa/tests/variant_overrides` prints `RESULT: PASS`.
