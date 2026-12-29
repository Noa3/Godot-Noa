# NVIDIA DLSS package (Super Resolution)

DLSS upscaling for Godot-Noa, as an optional package. It implements the engine's `UpscalerPlugin` interface
(see `docs/godot-noa/UPSCALER_PACKAGES.md`) on top of NVIDIA's NGX SDK, using Vulkan.

**Nothing from NVIDIA is in this repository, in the editor or in your game unless you build and install this package.**
Existing projects keep their look.

## What you need

* A Godot-Noa editor build with the upscaler interface (`UpscalerRegistry` exists).
* Linux x86_64 with an NVIDIA GPU (RTX), the proprietary NVIDIA driver and Vulkan. Windows is planned and is not built yet.
* `git`, `python3`, `scons` and a C++ compiler.
* You accept NVIDIA's license: [NVIDIA RTX SDKs License](https://github.com/NVIDIA/DLSS/blob/main/LICENSE.txt).

## Build

```sh
python3 packages/nvidia-dlss/build.py --godot /path/to/godot-noa-editor --accept-nvidia-license --install /path/to/your/project
```

Without `--accept-nvidia-license` the script prints what the license asks and stops. With it, the script

1. clones godot-cpp (a pinned commit),
2. dumps the API of your editor (`--dump-extension-api`), so the package matches your engine,
3. downloads NVIDIA's DLSS SDK from NVIDIA's GitHub repository (about 700 MB; only the headers and Linux libraries are kept in `build/`),
4. compiles the extension with scons,
5. copies the extension, `nvidia_dlss.gdextension` and NVIDIA's runtime libraries (`libnvidia-ngx-dlss.so.*` for upscaling, `libnvidia-ngx-dlssd.so.*` for Ray Reconstruction) to `addons/nvidia_dlss/` of your project.

`build/`, `bin/` and everything NVIDIA are in `.gitignore`. Never commit them.

## Use in a game

1. Install as above and restart the editor (the extension loads at start, before the graphics device exists).
2. Project Settings → Rendering → Scaling 3D → Mode: *Upscaler Package (Temporal)*, and set
   `rendering/scaling_3d/plugin` to `dlss`. Set the scale, for example `0.67`.
3. In your game, offer the setting only if `UpscalerRegistry.get_available_plugin_names()` contains `"dlss"`.
   On other GPUs (or if the driver is too old) the package reports itself as not available and the engine uses FSR 2.
4. Optional settings (all are plain project settings; set them in `project.godot`):
   * `rendering/scaling_3d/dlss/render_preset`: the DLSS Super Resolution model, one of `default`, `J`, `K`, `L`, `M`. Default `K`.
     `default` lets NGX choose, which for Performance (0.5) and Ultra Performance (0.33) means the newest models M and L. On the first
     RTX 5090 run those two gave a black picture, so the package asks for K unless you set another one. Changing it at run time makes
     DLSS create a new feature.
   * `rendering/scaling_3d/dlss/rr_render_preset`: the same for Ray Reconstruction, one of `default`, `D`, `E`, `F`. Default `default`: NVIDIA's guide recommends it, and NVIDIA's own Godot integration (through Streamline) asks for it too.
   * `rendering/scaling_3d/dlss/ray_reconstruction`: `false` by default. Ray Reconstruction is not reported as available until you set
     this to `true`, because it has not been shown to work yet (see "What is checked"). With it off, path tracing uses the engine's own
     denoiser and DLSS Super Resolution.
   * `rendering/scaling_3d/dlss/log_level`: `0` off (default), `1` NGX's own log lines go to the console (prefixed `NGX:`), `2` verbose.
     Read when the game starts.
   * `rendering/scaling_3d/dlss/project_id` is the id NGX stores its per-game data under. It must look like a GUID.
   If it is empty, a stable id is made from the project name.

## Ray Reconstruction

With path tracing on and the environment's denoiser set to *DLSS Ray Reconstruction*, the renderer hands the package the
guide buffers (diffuse and specular albedo, normals with roughness, specular motion vectors) and the package runs DLSS
Ray Reconstruction instead of Super Resolution: it denoises and upscales in one step. The package reports
`FEATURE_RAY_RECONSTRUCTION` only if NGX says it is available on this GPU and driver **and** you set
`rendering/scaling_3d/dlss/ray_reconstruction` to `true`. **Ray Reconstruction does not work yet** (black picture on the first
RTX 5090 run), so it is off by default. Without it (or with another upscaler) the engine's own denoiser runs, as before.
To find out why, run the check (`tools/godot-noa/dlss_package_check.sh`, phase `rr`): it writes every input of DLSS as a picture
with its value range (`UPSCALER DUMP` lines, see `docs/godot-noa/UPSCALER_PACKAGES.md`) and lists NGX's requested Vulkan
extensions against the enabled ones. `--validation` runs it with the Vulkan validation layers, `--dev-runtime` installs NVIDIA's
development libraries (more logging, a debug overlay on Ctrl+Alt+F12).

### Finding out why Ray Reconstruction is black

On the RTX 5090 (driver 620.85, NGX 310.9.16) the feature is created, `evaluate` returns success, NVIDIA's dev library draws its
notice into the output, and the rest of the output is black. All inputs the engine hands over are finite and plausible. What the
dump (`UPSCALER DUMP <id> output ...`) adds is the output of DLSS itself: the engine fills the output with a known colour before DLSS
runs and writes it out one frame later, with the verdict `UNCHANGED` (DLSS wrote nothing), `BLACK` (DLSS wrote zeros), numbers that are
not numbers, or "wrote a picture". `dlss_package_check.sh --variants` then tries one switch at a time (each in its own process, so a variant that breaks NGX cannot spoil the next one), set through
`rendering/scaling_3d/dlss/rr_debug` (a comma separated list, empty by default, Ray Reconstruction only):

| Token | What it changes |
| --- | --- |
| `no_matrices` | does not hand over the world to view and view to clip matrices. By default the package hands them over like NVIDIA's own Godot integration (through Streamline) does: row major, built from the camera projection and the inverse camera transform. NVIDIA's guide asks for them whenever specular motion vectors are not given, and with hardware depth NGX may need them to read it. |
| `matrices_t` / `matrices_gpu` | the same matrices transposed / with the view to clip matrix the GPU uses (flipped y axis, reversed depth range) |
| `no_spec_mv` | does not hand over the specular motion vectors |
| `no_mv_low_res` | leaves out the "motion vectors are at render resolution" creation flag |
| `depth_inverted=0` / `=1` | forces the depth convention instead of the engine's (reversed) |
| `frame_time=<ms>` | a fixed frame time instead of the engine's |
| `pre_exposure=<f>` / `exposure_scale=<f>` | NGX's pre-exposure and exposure scale (both 1 by default; NGX takes 0 as 1) |
| `reset` | tells NGX to drop its history every frame |
| `jitter_neg` / `no_jitter` | hands over the negated jitter / a jitter of zero |

The HDR creation flag is not a switch: NGX refuses to create Ray Reconstruction without it ("HDR Color required", 0xbad00005), so it is always set.

With `rendering/scaling_3d/dlss/log_level` at 1 the first evaluate of every feature logs its return code and the values handed over (jitter, frame time, reset, depth convention, motion vector scale, exposure and pre-exposure, and for Ray Reconstruction the 16 floats of each matrix); `2` also makes NGX verbose.
Every feature also asks NGX to reset its history on its first frame. Not tried yet: linear (view space) depth instead of hardware
depth, 16-bit float normals instead of 8-bit normalized ones.

Only Forward+ is supported. The scale you set is rounded to the size of the nearest DLSS quality mode (about 0.33, 0.5, 0.58, 0.67, 0.77 or 1.0): DLSS wants exactly that size when it creates its feature, and Ray Reconstruction has no dynamic resolution (`UpscalerPlugin._get_render_size`).

## Before you ship (NVIDIA's license)

`DLSSPlugin._get_license_notice()` returns this text so tools can show it before an export:

* NVIDIA logo on the splash screen, in the about box and in the credits (the license says how).
* Tell NVIDIA before a commercial release.
* NVIDIA's runtime library may only go into your own game, which has to add its own functionality, and only for systems with an NVIDIA GPU.
* Terms at least as protective as NVIDIA's go to the people you pass the game to.
* NVIDIA may use screenshots of your game for marketing.

This is a summary, not legal advice. Read the license.

## What is checked, what is not

* Compiles and links against NGX SDK `310.9.16` and godot-cpp (4.8 bindings) with this engine's API dump.
* The extension loads at the servers level, registers, and reports itself as not available on a GPU without NVIDIA's driver (checked on lavapipe).
* **Run on an RTX 5090** (driver 620.85, Vulkan 1.4): the package builds, registers, NGX starts, both features are created.
  Super Resolution gives a clean picture at every scale from 0.33 to 1.0 with model preset K (the default model of the 0.5 and 0.33
  modes, presets M and L, gave a black picture, so the package asks for K). Ray Reconstruction gave a black picture at every scale
  tried and every preset; it is switched off by default until that is solved.
* **Untested on real hardware**: motion vector sign and scale and jitter sign beyond "the picture looks right", and everything
  about Ray Reconstruction beyond "the feature is created".
* To check it on an NVIDIA machine run `tools/godot-noa/dlss_package_check.sh <editor> --accept-nvidia-license`. It builds the package into
  `packages/nvidia-dlss/build/pc_test` and runs three phases on a 1080p test scene: Super Resolution at every scale, every model
  preset at 0.5 and 0.33, and path tracing with Ray Reconstruction. It prints `CHECK ... PASS|FAIL` and `INFO` lines, saves the
  pictures and NGX's own log (`ngx_<phase>.log`).
* Windows and Frame Generation are not done.
