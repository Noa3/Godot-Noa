# Burley diffuse: energy conservation

Finding from [MATERIAL_CHECKS.md](MATERIAL_CHECKS.md), item 7: the default diffuse mode `DIFFUSE_BURLEY` (Disney, `fd90 = 0.5 + 2·roughness·cos²(L,H)`) is not renormalised. A white, rough surface returns more light than it receives, especially at the edge of the silhouette.

## Measurement

`tests/burley_energy`: white, non-metallic surfaces without specular are lit by **one** directional light at a time, from 600 directions evenly over the sphere (Fibonacci). For each surface the pixel values are summed with their solid angle; this is the albedo for the camera's view angle. A Lambert surface with the same tilt (albedo exactly 1) is the unit. The output is the albedo of the Burley term, rows = roughness, columns = NdotV.

```
godot --path tests/burley_energy --rendering-method forward_plus --rendering-driver vulkan -- --lights=600
godot --path tests/burley_energy --rendering-method mobile       --rendering-driver vulkan -- --lights=600
godot --path tests/burley_energy --rendering-method gl_compatibility --rendering-driver opengl3 -- --lights=600
```

Switch on: `rendering/shading/burley_diffuse/energy_conserving=true` under `[rendering]` in `project.godot`. `--lambert` uses Lambert instead of Burley and must output 1.000 everywhere (a probe of the test setup).

Values (software renderer; all three renderers agree to ±0.003; Forward+ shown):

| Roughness | off: NdotV 1.0 | 0.4 | 0.1 | 0.05 | on: 1.0 | 0.4 | 0.1 | 0.05 |
|---|---|---|---|---|---|---|---|---|
| 0.25 | 0.991 | 0.975 | 0.847 | 0.790 | 0.988 | 0.970 | 0.838 | 0.782 |
| 0.5 | 1.006 | 1.013 | 1.022 | 1.015 | 0.997 | 0.991 | 0.966 | 0.951 |
| 0.75 | 1.021 | 1.051 | 1.204 | 1.248 | 1.001 | 1.001 | 1.020 | 1.023 |
| 1.0 | 1.036 | 1.089 | 1.392 | 1.488 | 1.001 | 0.999 | 0.988 | 0.987 |

The largest value drops from 1.488 to 1.023. The numbers 1.04 and 1.38 from the finding (roughness 1, head-on and NdotV 0.1) are confirmed.

## Change

The Burley term is multiplied by a factor `1 / (1 + excess(roughness, NdotV))`. The excess is the numerically computed albedo minus 1, approximated by a polynomial in roughness and `1 − NdotV` (`tests/burley_energy/fit_burley.py`; coefficients in `burley_energy_factor()` in `scene_forward_lights_inc.glsl` and `scene.glsl`). Where the albedo is below 1 (smooth surfaces, roughness 0.25: down to 0.79 at the edge, which is the model's original darkening), it stays unchanged; only the excess is removed. The factor depends only on view angle and roughness, costs one polynomial per light and applies identically in Forward+, Mobile and Compatibility.

Not changed: indirect light (ambient, lightmaps) is Lambert; the other diffuse modes and the SSS wrap light are unchanged.

Switched by `rendering/shading/burley_diffuse/energy_conserving`: off for existing projects (they look as before), on for new projects (`EditorNode::get_initial_settings()`). A restart is needed.

## Rejected

The Frostbite variant (Lagarde 2014: `fd90 = 0.5·roughness + 2·roughness·cos²`, times `lerp(1, 1/1.51, roughness)`) gives only 0.69 albedo head-on at roughness 1 and would make every rough surface visibly darker. The excess factor leaves everything that was not too bright as it is.

## Residual error

The approximation is up to 2.3 % above 1 (roughness 0.75, NdotV 0.05) and up to 1.5 % below (roughness 1). The measurement itself has about ±0.003 from the 8-bit pixels.
