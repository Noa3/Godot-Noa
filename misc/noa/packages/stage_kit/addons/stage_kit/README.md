# Stage Kit

A few calls for a good-looking 3D scene made entirely from code: no editor, no imported assets, no scene
files. Made for people and coding agents who want a small demo, a product shot or a prototype that looks
finished on the first run. Optional package: nothing in the engine depends on it.

```gdscript
extends SceneTree

func _initialize() -> void:
	Stage.look(root, "studio")
	Stage.camera(root, Vector3(0, 2, 8), Vector3(0, 1, 0))
	Stage.add(root, Stage.mesh("torus_knot"), Stage.material("gold"), Vector3(0, 1, 0))
```

Run it with `godotn --path <project> --script res://addons/stage_kit/demo/product_shot.gd`, or set
`application/run/main_script` in the project settings and start the project normally.

## What it does

| Call | Result |
| --- | --- |
| `Stage.look(root, preset, options)` | Environment: sky or backdrop, light from the sky, tonemapping, exposure, wide soft glow, fog. Presets `studio`, `day`, `dusk`, `space`. Sets the `RenderQuality` level when that module is in the build. |
| `Stage.sun / point_light / spot` | Lights with sensible defaults (sun with shadows from height and compass direction). |
| `Stage.camera / orbit` | Camera looking at a target (works inside `_initialize`), and a circular move around it. |
| `Stage.material(kind, options)` | `gold`, `silver`, `copper`, `plastic`, `matte`, `clearcoat`, `emissive`, and a real thick `glass` (refraction, thickness, tint, roughness). |
| `Stage.mesh(kind, options)` | `sphere`, `box`, `torus_knot`, `icosphere`, `lathe`. |
| `Stage.scatter(...)` | Thousands of copies of one mesh in a single draw call, placed by a function. |
| `Stage.points(...)` | Hundreds of thousands of additive glowing points (stars, dust, sparks) on the GPU. |
| `Stage.terrain / water` | Height-field terrain from a function and a water plane with moving normal maps. |

Every function is static, returns what it creates and keeps no state. Use the returned nodes and
resources to change anything afterwards.

## Looks

- `studio`: hidden soft boxes as sky, dark backdrop, light from the sky only, ACES exposure 1.1, glow.
- `day` / `dusk`: procedural sky with clouds, sun with shadows, aerial perspective, water reflections.
- `space`: near-black background, blue ambient colour, strong wide glow for points and neon.

Compatibility (web, old GPUs) is supported: the calls skip what that renderer does not have and use more
glow gain for points. The look is close, not identical; judge it side by side with `tools/godot-noa/test_stage_kit.sh`.

## Demos

`demo/product_shot.gd` (19 lines), `demo/galaxy.gd` (37 lines: 150 000 points and 4 000 rocks) and
`demo/island.gd` (15 lines: terrain, clouds, water). `tools/godot-noa/test_stage_kit.sh <godotn binary>` renders each for a few
frames, fails on script or shader errors or an empty picture, and keeps the pictures.

Licence: see `LICENSE.md` in this folder.
