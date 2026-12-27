# Head base from the Blender Human Base Meshes (CC0, Dan Ulrich)

Pipeline for the aged head (all scripts run with the bpy wheel from PyPI, `import bpy` before `bmesh`):

1. `eval_head.py` exports the level-3 evaluated body mesh, `mkcrop.py` crops it (z > 1.10) to `base_crop.npz`.
2. `age1.py` ages it in anatomical groups (volume loss, soft-tissue sag, nose/ears/lips), `age2.py` subdivides once and carves the fine wrinkles.
3. `render_clay2.py` / `clay_rig.py` render clay checks.
4. `../build_new_head.py` builds the character (eyes, hair, beard, brows, lashes, shirt) from the aged mesh, `../texgen.py --geo --macro 0.3` makes the skin set, `../eyetex.py` the eye textures, `../render_blend.py` the Cycles reference.

Only the CC0 base mesh is used as the starting shape; nothing of a real person's likeness is transferred.
