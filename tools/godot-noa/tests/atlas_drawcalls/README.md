# atlas_drawcalls

Misst, wie viele 2D-Draw-Calls (und wie viel Renderzeit) N Sprites mit M verschiedenen Texturen brauchen: einzelne Texturen gegen einen Atlas (`AtlasTexture`), jeweils in zufälliger und nach Textur sortierter Zeichenreihenfolge.

```bash
bin/godot.linuxbsd.template_debug.x86_64 --path tools/godot-noa/tests/atlas_drawcalls --rendering-method mobile -- 600 24
```

Argumente nach `--`: Zahl der Sprites, Zahl der Texturen. Für die anderen Renderer `--rendering-method forward_plus` bzw. `gl_compatibility` angeben. Draw Calls sind auf jeder Grafikkarte (auch mit Software-Vulkan) gleich. Die Millisekunden zählen nur auf einer echten Karte.

Ergebnis in der Cloud (Software-Vulkan, 600 Sprites, 24 Texturen, Mobile und Forward+ gleich): 573 / 24 / 1 / 1 Draw Calls.
