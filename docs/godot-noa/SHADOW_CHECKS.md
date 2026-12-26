# Schatten: Prüfungen und Korrekturen

Teil der Prüfung von Materialien, Schatten und Reflexionen (Rangliste: `MATERIAL_CHECKS.md`).

## Weiche Sonnenschatten: Überblendung über die ganze Stufe

Projekteinstellung `rendering/lights_and_shadows/directional_shadow/narrow_split_blend`. Standard **aus**, in neuen Projekten **an**. Wirkt nur in Forward+ und nur bei Sonnenlicht mit weichen Schatten (`light_angular_distance > 0`, `shadow_blur > 0`) und `directional_shadow_blend_splits`.

- **Befund:** Im Zweig für weiche Schatten blendet `scene_forward_clustered.glsl` jede Schattenstufe über ihre **ganze Tiefe** in die nächste (gröbere) Stufe, mit `smoothstep(0, ende, tiefe)`. Der harte Zweig, Mobile und Compatibility blenden nur auf den letzten 10 %. Folge: Die feine Auflösung einer Stufe gilt nur an ihrem Anfang, am Ende ist der Schatten schon der der nächsten, gröberen Stufe. Dazu wird die nächste Stufe überall mitgelesen, auch wo ihr Gewicht null ist.
- **Korrektur:** Mit der Einstellung an wird nur auf den letzten 10 % einer Stufe überblendet, und die nächste Stufe wird nur dort gelesen. Das ist auch billiger.
- **Messung** (`tests/directional_shadow_blend`, Software-Vulkan, vier Stufen bei 6, 12, 30 und 60 m, Breite der Schattenkante in cm, kleiner ist schärfer):

| Abstand der Säule zur Kamera | 8 m | 10 m | 20 m | 27 m | 40 m |
|---|---|---|---|---|---|
| Einstellung aus | 212 | 210 | 237 | 238 | 285 |
| Einstellung an | 206 | 205 | 212 | 212 | 285 |
| Überblendung der Stufen aus (Vergleich) | 206 | 203 | 212 | 212 | 227 |

  Mit der Einstellung an stimmen die Werte mit "Überblendung aus" überein, außer ganz am Rand einer Stufe, wo die Überblendung gewollt ist. Die Breite ist hier hauptsächlich die echte Halbschatten-Breite der Sonnengröße 0,3°; der Unterschied von 10 bis 25 % ist der Auflösungsverlust der gröberen Stufe.
- Test starten: `godot --path tests/directional_shadow_blend --rendering-method forward_plus -- [--noblend] [--out=bild.png]`, Zeile `BLEND ...`.
