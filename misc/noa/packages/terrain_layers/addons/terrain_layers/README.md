# Terrain Layers

A ground material with up to **12 physically based layers** for any mesh: meadow, forest floor, path, gravel, rock, scree, snow, trodden earth, limestone cliff, alpine turf, needle litter and moss. GDScript and shaders only, no C#, runs in Forward+, Mobile and Compatibility.

- **Rules and painting.** The weight of each layer comes from rules (height, slope, noise) and from up to three painted control maps (RGBA each, four layers per map). Without any map you already get a believable mountain: meadow and forest patches in the valley, scree and rock on slopes, alpine turf higher up, snow above the snow line, gravel on the shore.
- **Height blending.** Layers cross-fade by their height, so stones stand out of soil instead of melting into it.
- **No UVs.** Everything is projected in world space (planar from above, three planes on steep rock), with two scales mixed so that no repeat can be picked out.
- **Cheap far away.** Beyond `detail_far` (320 m) the layers fade to their mean colour: no shimmer, almost no texture taps.
- **Own textures or the CC0 scans.** `ProceduralLayers.make()` gives twelve noise layers in a second, with no download, for tests and prototypes. `tools/build_layer_arrays.py` builds the photo arrays from twelve CC0 scans.

It does not change `BBTerrain` or any module; it is a material. Where a layer count above four is wanted inside `BBTerrain`, that is a separate decision of the terrain module.

## Install

1. Pick **Terrain Layers** in the package manager (it installs to `res://addons/terrain_layers`). There is nothing to enable.
2. Make a layer set and a material:

```gdscript
var layers := ProceduralLayers.make()          # or TerrainLayerSet.from_folder("res://terrain_layers")
$Terrain.material_override = layers.make_material({"snow_line": 1500.0, "forest_amount": 0.3})
```

`make_material(overrides)` returns a `ShaderMaterial` with `terrain_layers.gdshader`; all parameters of the shader (rules, control maps, look) can be set in the Inspector or by `set_shader_parameter`.

Run the demo scene `addons/terrain_layers/demo/terrain_demo.tscn` for a 3 km landscape that uses it. `W/S/A/D/Q/E` move, `R` switches a painted path (control maps) on and off.

## Photo textures (CC0)

The package ships no photo textures. The two PNGs are about 35 MB each at 1024 px and are made once on your machine:

```bash
pip install pillow numpy
python3 addons/terrain_layers/tools/build_layer_arrays.py --out terrain_layers --size 1024
```

This downloads twelve CC0 scans from Poly Haven and ambientCG (about 340 MB, kept in `~/.cache/terrain_layers`, so a second run is offline), and writes into `terrain_layers/`:

| File | Content |
| --- | --- |
| `terrain_albedo_h12.png` | 12 layers stacked top to bottom: albedo (sRGB) in RGB, height in A |
| `terrain_normal_r12.png` | normal (OpenGL, +Y up) in RGB, roughness in A |
| `*.png.import` | import settings: 2D Array, 12 vertical slices, VRAM compressed (the editor imports them on the next scan; about 16 MB in video memory per array at 1024 px) |
| `terrain_layers.json` | names, tile sizes, mean colours and sources, read by `TerrainLayerSet` |
| `CREDITS.md` | source, author and licence of every layer |

Then `TerrainLayerSet.from_folder("res://terrain_layers")` gives the set. Use `--size 512` for weaker GPUs and `--sources my.json` for your own list of twelve scans (same format as `tools/layer_sources.json`: provider `polyhaven` or `ambientcg`, asset id, metres per repeat).

All twelve sources are **CC0 1.0** (free for any use, attribution not required):

| Layer | Name | Source | Author |
| --- | --- | --- | --- |
| 0 | meadow | ambientCG Grass004 | Lennart Demes |
| 1 | forest floor | Poly Haven forest_leaves_02 | Rob Tuytel |
| 2 | path | Poly Haven brown_mud | Rob Tuytel |
| 3 | gravel | Poly Haven river_small_rocks | Rob Tuytel, Rico Cilliers |
| 4 | rock | Poly Haven mossy_rock | Rob Tuytel |
| 5 | scree | Poly Haven gray_rocks | Dimitrios Savva |
| 6 | snow | Poly Haven snow_02 | Rob Tuytel |
| 7 | trodden earth | ambientCG Ground037 | Lennart Demes |
| 8 | limestone cliff | ambientCG Rock022 | Lennart Demes |
| 9 | alpine turf | Poly Haven rocky_terrain_02 | Amal Kumar |
| 10 | needle litter | Poly Haven forrest_ground_03 | Rob Tuytel |
| 11 | moss | ambientCG Moss001 | Lennart Demes |

## Layer order

The order is the contract with the shader and with the control maps (four layers per map, channels R G B A):

| Map | R | G | B | A |
| --- | --- | --- | --- | --- |
| `control_a` | 0 meadow | 1 forest floor | 2 path | 3 gravel |
| `control_b` | 4 rock | 5 scree | 6 snow | 7 trodden earth |
| `control_c` | 8 limestone | 9 alpine turf | 10 needle litter | 11 moss |

Where a control map has weight, it takes over from the rules by that much (weights above 1 in total are normalised). `use_control = true` and `control_rect` (x_min, z_min, x_max, z_max in world metres) switch it on. Set `rules_strength = 0` to use only the maps.

## Parameters worth knowing

| Parameter | Meaning |
| --- | --- |
| `snow_line`, `snow_fade`, `snow_slope` | height of the snow and the slopes where it slides off |
| `alpine_from`, `conifer_from`, `limestone_from`, `scree_from` | heights where meadow becomes alpine turf, broadleaf litter becomes needle litter, mossy rock becomes limestone, scree starts |
| `rock_slope`, `scree_slope` | degrees where rock and scree show |
| `forest_amount`, `forest_band` | forest-floor patches and the heights they grow in |
| `moss_amount` | moss on damp rock |
| `water_level`, `shore_width` | gravel on the shore and mud below (off by default) |
| `blend_depth` | 0 = soft cross-fade, more = stones stand out of soil |
| `detail_far`, `anti_tiling`, `normal_strength`, `roughness_floor`, `macro_variation` | look and cost |
| `debug_layer` | shows only one layer (0 to 11) |

The defaults are made for Alpine heights (snow above 1900 m); for lower hills lower the height parameters, as the demo does.

## With the other packages and modules

- **SurfaceWeather** sets `material_overlay` on meshes, so wetness, puddles and snow lie on top of this material without any change here.
- **Wind Kit** grass: place the grass on the `meadow` and `alpine turf` areas; the ground colour under the blades comes from this material.
- **CloudLayer** and its cloud shadows are lights and shadows in the scene; the material is lit like any other.

## Limits

- The rules know height, slope and noise, not rivers or roads: draw those into the control maps.
- Forward+ and Mobile agree to the pixel in the demo; Compatibility compiles and renders, but was only measured with stock Godot 4.8 (see the PR).
- No parallax or tessellation; the height channel is used for blending only.
- No decals or tracks; the Decal Kit places those on top.
- Snow is a layer of the ground. For snow that gets deeper and melts use `SurfaceWeather`.

## Origin

The method (rule weights, height blending, anti-tiling, far colours) and the texture list come from an own game of the author and are rewritten here as a generic shader. No third-party code. Textures are CC0 and fetched on demand, see above.

## Tests

```bash
godot --headless --path misc/noa/packages/terrain_layers -s tests/run.gd            # sets, strips, means, material: RESULT: PASS
godot --path misc/noa/packages/terrain_layers res://tests/render_check.tscn          # with a renderer: normal map orientation, all 12 layers, rules
```
