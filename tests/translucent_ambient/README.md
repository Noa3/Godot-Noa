# Translucent ambient test

A tree canopy of double sided leaf cards (green albedo, BACKLIGHT on), seen from below, lit by the sky only (`--sun=<energy>` adds a sun, `--sdfgi=1` turns SDFGI on).
`run.sh <godot binary> on|off [args]` runs it with `rendering/shading/translucent_ambient/enabled` switched on or off (a copy of the project, the setting needs a restart);
`RM=mobile` selects the Mobile renderer. It prints the mean linear colour of the picture (`MEAN_LIN`) and of the middle where the leaves are (`MEAN_LEAF_LIN`).

Cloud numbers (lavapipe, linear light, middle of the picture, green channel): off 0.0227, on 0.0446 (Forward+), off 0.0213, on 0.0433 (Mobile); leaves without BACKLIGHT: identical on and off.
With SDFGI and a sun (GI buffers, see the limits in the project setting's help): 0.0174 against 0.0219.
