# Path tracing: checks on the PC

Run from the repository root with a binary built from the branch under test. `P` is a project with `rendering/raytracing/enabled=true` (for example the diag project). Add `--gpu-validation` once per item; only the known messages VUID-VkDeviceCreateInfo-pNext-02830 and VUID-vkDestroyDevice-device-05137 are allowed (07999 only on branches without PR 180). On the RTX card and once with `--gpu-index <AMD iGPU>`.

| PR | Command | Expected |
|---|---|---|
| 178 denoiser_quality | `MODE=2 DENOISER=2 TRACE=1 godot --rendering-driver vulkan --path P -s tools/godot-noa/raytracing_diag.gd`, three runs with `rendering/pathtracing/denoiser_quality` = 0, 1, 2 in `project.godot` | No errors. The denoiser time per frame is smaller for 0 than for 1 and for 1 than for 2 (low = 2 passes of 3x3, medium = 3 passes of 3x3, high = 4 passes of 5x5). `raytracing_denoise_motion.gd` shows no longer trail behind the moving sphere at 0 than a noisier but equal-brightness image; mean brightness of all three within 2 %. |
| 179 opaque overlay warning | Scene with an opaque `material_overlay` (no transparency) on a mesh | One line "Path tracing does not draw an opaque material_overlay or next_pass material ..." once. A transparent overlay prints nothing (since the change that follows PR 185). |
| 185 overlay | `godot --rendering-driver vulkan --path P -s tools/godot-noa/raytracing_overlay_check.gd` | `mode 0` and `mode 2` both print a positive `blue tint` (around 0.2 to 0.35), mode 2 within 0.1 of mode 0. Invisible overlay would give about 0. |
| 180 empty hit group | Any path tracing run with `--gpu-validation` | No `VUID-VkRayTracingPipelineCreateInfoKHR-pLibraryInfo-07999`. Greycard `tools/godot-noa/raytracing_greycard.gd` still 0.2122 in all three modes. |
| 320 material switches | `godot --rendering-driver vulkan --path P -s tools/godot-noa/raytracing_material_check.gd` | `none` stays below 0.02 in both. `back`, `sss`, `skin`, `trans` are each clearly brighter than `none` in the path tracer and their ratio pathtraced / raster is between 0.7 and 1.3. `back` ratio between 0.8 and 1.2; `trans` raster and pathtraced above 0; `sss`/`skin` pathtraced above 0 (the raster is 0 there with shadows). Also run `scons tests=yes` and `bin/godot... --test --test-case="*raytracing*"`: all pass. |
| 335 BLAS range check | `scons dev_build=yes` build, then `--test` with `--gpu-validation` on a scene with a mesh that has no index range | Builds; with `DEBUG_ENABLED` the BLAS index check is active and no assert fires on the diag scene. |

Notes: the script `raytracing_material_check.gd` and `raytracing_overlay_check.gd` were written without a GPU run (the cloud test host lost its software Vulkan), so a script error is possible; tell me the message.

## Custom shader parameters and compile state

- `tools/godot-noa/raytracing_custom_params.gd` draws an unshaded ShaderMaterial quad (and the fork's EyeMaterial and SkinMaterial with textures set after creation) in raster and in path tracing. Every row must print `OK` (ratio PT / raster within 10 %).
- `rendering/pathtracing/debug/log_custom_materials=true` prints, for every custom shader material the path tracer (re)builds, its uniform values and texture slots, and for every hit group how long the driver took to compile it (or why it failed), plus the pipeline creation time.
- Custom hit groups compile in the background. Until they are done a surface is drawn with the default hit group (the material's plain colour). A test that saves a picture after a fixed number of frames must wait until `RenderingServer.get_rendering_not_ready_reasons() == 0` for a few frames in a row, otherwise it captures the fallback look (white eyes, flat skin, grey hair) on a slow run and the real look on a fast one.
