# Dustwyrm

A small browser game made with GodotN: ride a giant desert worm, eat glimmers to
grow, make the other riders run into your body. Single player against bots,
keyboard, mouse and touch. English and German.

It is an original game (own name, own models, procedurally generated sounds).
It is inspired by the slither.io style of play and by the idea of riding giant
sandworms, and uses no names, art or music from any film or book.

Live: https://noa3.github.io/Godot-Noa/dustwyrm/

## Layout

- `main.gd` wires everything together (world, camera, input, quality presets).
- `game.gd` / `worm.gd` hold the simulation (20 Hz tick, bots, collisions).
- `worm_view.gd`, `models.gd`, `terrain.gd`, `shaders/` draw it (Compatibility renderer).
- `ui.gd`, `i18n.gd`, `sfx.gd` are the HUD, texts and sound.
- `shell.html` is the custom web page shell (loading bar, loads the `.gz` files).
- `tools/make_sfx.py` generates the sounds in `sfx/` (numpy + ffmpeg).

## Web build

GitHub Pages cannot set the headers that threaded web exports need, so the demo
uses a **no-threads** web template. To keep the download small the template is
built with a build profile that only contains the classes the game uses:

```bash
# 1. detect the classes the project uses
godotn --headless --path demos/dustwyrm --detect-build-profile profile.json
# 2. build the template (emsdk active)
scons platform=web target=template_release threads=no optimize=size lto=none \
      debug_symbols=no tests=no build_profile=profile.json
```

`engine_classes.gd` lists engine classes that are only created by name or in
code, so that the detection keeps them. If the game starts using a new engine
class, add it there, detect again and rebuild the template.

`build.sh <out>` exports the game with that template (`GODOTN_EDITOR` and
`GODOTN_WEB_TEMPLATE` point to the editor and the template zip).
`tools/assemble-site.sh` shows how the site (`site/` plus the game under
`dustwyrm/`, with `.gz` copies of the wasm and pck) is put together.
