# atlas_drawcalls

Misst, wie viele 2D-Draw-Calls (und wie viel Renderzeit) N Sprites mit M verschiedenen Texturen brauchen: einzelne Texturen gegen einen Atlas (`AtlasTexture`), jeweils in zufälliger und nach Textur sortierter Zeichenreihenfolge.

```bash
bin/godot.linuxbsd.template_debug.x86_64 --path tools/godot-noa/tests/atlas_drawcalls --rendering-method mobile -- 600 24
```

Argumente nach `--`: Zahl der Sprites, Zahl der Texturen. In zsh müssen die Zahlen also getrennte Wörter stehen (`-- 600 24`, nicht in Anführungszeichen zusammengefasst). Für die anderen Renderer `--rendering-method forward_plus` bzw. `gl_compatibility` angeben. Draw Calls sind auf jeder Grafikkarte (auch mit Software-Vulkan) gleich. Die Millisekunden zählen nur auf einer echten Karte.

Ergebnis in der Cloud (Software-Vulkan, 600 Sprites, 24 Texturen, Mobile und Forward+ gleich): 573 / 24 / 1 / 1 Draw Calls.

Ergebnis am PC (Draw Calls / CPU-ms / GPU-ms, einzelne Texturen gegen Atlas):

| Fall | Renderer | Einzeln | Atlas |
|---|---|---|---|
| 600 Sprites, 24 Texturen | Forward+ (RTX 3080) | 573 / 0,152 / 0,027 | 1 / 0,089 / 0,020 |
| 600 Sprites, 24 Texturen | Mobile | 573 / 0,148 / 0,025 | 1 / 0,088 / 0,018 |
| 600 Sprites, 24 Texturen | Compatibility (RTX 5090) | 573 / 0,776 / 0,050 | 1 / 0,100 / 0,032 |
| 3000 Sprites, 64 Texturen | Forward+ | 2953 / 0,862 / 0,099 | 1 / 0,543 / 0,308 |
| 3000 Sprites, 64 Texturen | Mobile | 2953 / 0,714 / 0,101 | 1 / 0,317 / 0,069 |
| 3000 Sprites, 64 Texturen | Compatibility | 2953 / 3,731 / 1,649 | 1 / 0,340 / 0,061 |
