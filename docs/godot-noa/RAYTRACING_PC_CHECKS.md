# Path tracing: checks on the PC

Run from the repository root with a binary built from the branch under test. `P` is a project with `rendering/raytracing/enabled=true` (for example the diag project). Add `--gpu-validation` once per item; only the known messages VUID-VkDeviceCreateInfo-pNext-02830 and VUID-vkDestroyDevice-device-05137 are allowed (07999 only on branches without PR 180). On the RTX card and once with `--gpu-index <AMD iGPU>`.

| PR | Command | Expected |
|---|---|---|
| 178 denoiser_quality | `MODE=2 DENOISER=2 TRACE=1 godot --rendering-driver vulkan --path P -s tools/godot-noa/raytracing_diag.gd`, three runs with `rendering/pathtracing/denoiser_quality` = 0, 1, 2 in `project.godot` | No errors. The denoiser time per frame is smaller for 0 than for 1 and for 1 than for 2 (low = 2 passes of 3x3, medium = 3 passes of 3x3, high = 4 passes of 5x5). `raytracing_denoise_motion.gd` shows no longer trail behind the moving sphere at 0 than a noisier but equal-brightness image; mean brightness of all three within 2 %. |
| 179 overlay warning | Scene with `material_overlay` on a mesh, `rendering/pathtracing/max_transparency_layers` > 0, built **without PR 185** | One line "Path tracing does not draw material_overlay or next_pass ..." in the console, printed once. With PR 185 in the build the overlay is drawn and the warning is not needed (check that it is not printed for the overlay case, or tell me). |
| 185 overlay | `godot --rendering-driver vulkan --path P -s tools/godot-noa/raytracing_overlay_check.gd` | `mode 0` and `mode 2` both print a positive `blue tint` (around 0.2 to 0.35), mode 2 within 0.1 of mode 0. Invisible overlay would give about 0. |
| 180 empty hit group | Any path tracing run with `--gpu-validation` | No `VUID-VkRayTracingPipelineCreateInfoKHR-pLibraryInfo-07999`. Greycard `tools/godot-noa/raytracing_greycard.gd` still 0.2122 in all three modes. |
| 320 material switches | `godot --rendering-driver vulkan --path P -s tools/godot-noa/raytracing_material_check.gd` | `none` stays below 0.02 in both. `back`, `sss`, `skin`, `trans` are each clearly brighter than `none` in the path tracer and their ratio pathtraced / raster is between 0.7 and 1.3. Also run `scons tests=yes` and `bin/godot... --test --test-case="*raytracing*"`: all pass. |
| 335 BLAS range check | `scons dev_build=yes` build, then `--test` with `--gpu-validation` on a scene with a mesh that has no index range | Builds; with `DEBUG_ENABLED` the BLAS index check is active and no assert fires on the diag scene. |

Notes: the script `raytracing_material_check.gd` and `raytracing_overlay_check.gd` were written without a GPU run (the cloud test host lost its software Vulkan), so a script error is possible; tell me the message.
