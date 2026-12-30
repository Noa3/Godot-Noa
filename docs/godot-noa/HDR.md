# HDR output and calibration

Godot 4.9 can already output HDR (`Window.hdr_output_requested`, project setting `display/window/hdr/request_hdr_output`, `DisplayServer.window_set_hdr_output_*`). What was missing is a place where the player sets up their display. That is the **HDRCalibration** control in the `hdr_calibration` module.

## HDRCalibration

A full-screen control with two tests:

1. **Peak brightness.** A bright field (4000 nits) with one square per brightness step (200 to 4000 nits). The brightest square the player can still tell from the field is the display's peak brightness.
2. **Paper white** (reference brightness). A white area with text and a greyscale bar. The player chooses the brightness of "white" (80 to 500 nits, default 203 per ITU-R BT.2408), that is of menus and text.

Controls: Tab switches the test, Left/Right change the value (Ctrl for fine steps), R resets to the operating system's values, Enter confirms (signal `confirmed`), Esc cancels (`canceled`).

The values go to `DisplayServer.window_set_hdr_output_max_luminance` and `window_set_hdr_output_reference_luminance` of the window that holds the control, in nits. `save_settings(path)` and `load_settings(path)` write and read them in a `ConfigFile` (section `hdr`, other sections are kept). Negative values mean "use the operating system's values". A developer can also use the control as a template and build their own interface: `get_linear_value_for_nits()`, `is_hdr_output_active()` and the properties are enough for that.

Requirements and limits:

- The control draws colours above 1.0. This needs HDR output and the project setting `rendering/viewport/hdr_2d`. Without HDR it shows a note and the steps run into white; it stays usable.
- Maximum brightness works only on Windows and macOS, reference brightness only on Windows (as the engine documentation says). Elsewhere the operating system's values stay. On platforms without HDR output the control does not change the window (no warning); the values are still remembered.
- The control is only needed in games. To leave it out: `scons module_hdr_calibration_enabled=no`; slim export templates leave the module out when the project does not use `HDRCalibration`.
- Checked only on lavapipe (no HDR): values, keys, signals, saving and loading, the picture. **Not checked:** a real HDR picture on an HDR display.

## Own effects and HDR (code review)

Effects run in linear colour before tonemapping or in the sky shader and must not clip values above 1.0. Reviewed:

- **post_process** (module `post_process`): no colour clipping. The `clamp(..., 0.0, 1.0)` calls only affect blend weights (vignette, mid-tone mask for film grain). Film grain therefore gets weaker in very bright areas, which is intended.
- **Local exposure** (`post_process_exposure.glsl`): works in log brightness with limits from 2^-7 to 1000 times reference white. 4000 nits at 203 nits white is about 20, far below that.
- **Atmosphere/sky** (`atmosphere`): the `clamp` calls in the shader only affect lookup-table coordinates, not colour. The sky returns unbounded radiance.
- **Clouds:** no colour clipping found in the sky shader or `sky.glsl`.

Not checkable by reading, so open for a test on an HDR display: interaction with the game's tonemapper, cloud shadow/decal, bloom edges around very bright pixels, display in the editor preview.
