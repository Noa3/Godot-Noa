# sprite_atlas_export

Erzeugt ein kleines 2D-Projekt, um den automatischen Export-Atlas (`modules/sprite_atlas`) zu prüfen.

```bash
python3 tools/godot-noa/tests/sprite_atlas_export/make_project.py /pfad/zum/testprojekt   # Order mit art/ und scenes/ vorher anlegen
cd /pfad/zum/testprojekt
godot --headless --path . --import
godot --headless --path . --export-pack "Linux" out/off.pck      # Atlas aus (Standard)
# in project.godot under [rendering] eintragen: 2d/sprite_atlas/enabled=true
godot --headless --path . --export-pack "Linux" out/on.pck       # Atlas an, schreibt out/on.sprite-atlas-report.txt
SHOT=/tmp/off.png godot_template --main-pack out/off.pck          # gibt DRAWCALLS und die Texturklassen aus
SHOT=/tmp/on.png  godot_template --main-pack out/on.pck
```

Erwartet (Mobile, Software-Vulkan): 53 Draw Calls ohne Atlas, 8 mit Atlas, beide Screenshots Pixel für Pixel gleich. Bericht: 18 gepackt auf 2 Seiten, 6 draußen (big, repeat, scripted, shaded, withnormal, withnormal_n).
