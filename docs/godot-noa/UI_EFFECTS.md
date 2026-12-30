# UI effects

Module `ui_effects` (can be left out with `module_ui_effects_enabled=no`), node `UIBackdropEffect` (a `Control`).

It shows what is drawn behind it with blur (`blur`, 0 to 1), tint (`tint`, alpha = strength), saturation (`saturation`, 0 = greyscale) and brightness (`brightness`). No shader is needed.

Background blur behind a panel: make `UIBackdropEffect` the first child of the panel (or put it behind the panel), give it the panel's size and set `blur` to about 0.5. It reads what was drawn earlier in the same viewport.

Cost: with all values at their defaults nothing is drawn and no material is used. With an effect, Godot needs a copy of the screen contents (as for any shader that uses `hint_screen_texture`); the shader itself reads nine samples of one mip level.

The shader was checked against the real shader compiler. How it looks (softness of the blur, panel edges) has to be judged on a real display.
