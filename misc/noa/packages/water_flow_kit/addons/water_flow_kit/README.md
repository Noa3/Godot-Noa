# Water Flow Kit

How fast water runs, so that the water in a game moves the way it should: slow and deep in a level stretch, fast and shallow where it falls, white where it breaks, and the same speed in the shader, in the things that float on it and in the numbers of gameplay. GDScript only, no shader of its own to replace yours, runs in every renderer.

- **`WaterFlow`**: the model as pure functions. Manning's equation for a wide open channel: from the fall of the surface (metres per metre), the roughness of the bed and the water per metre of width, `speed()` gives metres per second, `depth()` the depth, `froude()` the Froude number (calm below 1, a torrent above), `foam_amount()` how much white water to show. The water never stands (the depth is limited, so the slowest speed is `q / max_depth`) and has a ceiling. `slope_for_speed()` is the inverse for level design: how steep a stretch must be for a wanted speed. Constants for typical beds (`BROOK`, `CANAL`, `ROCKY_TORRENT`, ...).
- **`FlowPath3D`** (a `Path3D`): draw the curve from the spring downstream, set `width_m`, `discharge_m3s` and `roughness`, optionally a `width_profile` (narrow places run faster). Every point of the curve then knows speed, depth, slope, Froude number and foam. The fall is measured over `smoothing_m`, so a bump in the curve is not a waterfall.
  - `apply_to_material(material, from_offset, to_offset, repeat_length_m)` sets `flow_speed` of a scrolling water shader to the mean speed of a stretch, in texture repeats per second (and the foam, if the shader has a uniform for it). It works with any shader that has a uniform of that name, for example `spline_water.gdshader` of the Spline Kit, so the texture runs as fast as the water.
  - `velocity_at(world_position)` is the velocity of the water there, along the river, fastest in the middle and a quarter of that at the bank, zero beyond the bank. Use it to move leaves, boats, swimmers, logs.
  - `travel_time()`, `mean_speed()`, `sample_at_offset()` for gameplay and level design.
- **`FlowProfile`**: the sampled numbers behind it, usable without a node: `FlowProfile.build(points, width, discharge, roughness)`.
- **`MillRace`**: an undershot water wheel from the fall in front of the gate and the flow through it: jet speed, gate opening, turns per minute, power.

## Install

Pick **Water Flow Kit** in the package manager (installs to `res://addons/water_flow_kit`, nothing to enable), then:

```gdscript
var river := FlowPath3D.new()
river.curve = my_curve                    # from the spring down; the curve is the water surface line
river.width_m = 4.0
river.discharge_m3s = 0.8                 # a brook carries 0.1 to 1, a small river 5 to 50
add_child(river)

# a water shader that scrolls with flow_speed, one repeat of its texture is 4 m long on the water
river.apply_to_material(water_material, 0.0, river.get_length(), 4.0)

# a leaf on the water
leaf.global_position += river.velocity_at(leaf.global_position) * delta
```

For a long river with very different stretches, give each stretch its own mesh and material and call `apply_to_material` with the offsets of that stretch (the demo does it with segments of 4 m). Run `addons/water_flow_kit/demo/flow_demo.tscn`: a brook that runs gently, falls down a cascade, runs on in a narrowing and ends in a pool; the stripes run at the speed of the model, the cascade is white, the spheres drift with `velocity_at()`.

## Numbers

A brook (n 0.045) at 0.2 m2/s per metre of width runs at about 0.3 m/s on a level and 0.6 m deep; at 1 % fall at about 0.8 m/s and 0.2 m deep; at 25 % at 2 m/s and 0.1 m deep, with a Froude number of 2.4 (white). The tests check the closed forms, the symmetry of the model (the inverse gives back the slope), and a drop between two level reaches.

## Notes

- The model is for shallow open channels (brooks, streams, canals, small rivers). Big rivers, tides and waves are not in it.
- The curve is the surface of the water. The kit does not make a water mesh and does not carve the bed; the demo's stripe shader only shows that the numbers fit the eye.
- A non-uniform scale on the node counts in the node's metres, not the world's.
