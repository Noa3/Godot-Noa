# sprite_atlas_export

Creates a small 2D project to check the automatic export atlas (`modules/sprite_atlas`).

```bash
python3 tools/godot-noa/tests/sprite_atlas_export/make_project.py /path/to/testproject   # create the folder with art/ and scenes/ first
cd /path/to/testproject
godot --headless --path . --import
godot --headless --path . --export-pack "Linux" out/off.pck      # atlas off (default)
# add under [rendering] in project.godot: 2d/sprite_atlas/enabled=true
godot --headless --path . --export-pack "Linux" out/on.pck       # atlas on, writes out/on.sprite-atlas-report.txt
SHOT=/tmp/off.png godot_template --main-pack out/off.pck          # prints DRAWCALLS and the texture classes
SHOT=/tmp/on.png  godot_template --main-pack out/on.pck
```

Expected (Mobile, software Vulkan): 53 draw calls without the atlas, 8 with it, and both screenshots identical pixel for pixel. Report: 18 packed onto 2 pages, 6 left out (big, repeat, scripted, shaded, withnormal, withnormal_n).
