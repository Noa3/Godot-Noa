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

## Automatic split distances for the sun

`DirectionalLight3D.directional_shadow_split_mode` is **Project Default**, **Manual** or **Automatic**. Lights on Project Default follow the project setting `rendering/lights_and_shadows/directional_shadow/automatic_splits`: off for existing projects (so nothing changes there), on in new projects and in the project templates. **Manual** is the old behaviour (`directional_shadow_split_1` to `_3` as fractions of the shadow distance).

How Automatic chooses the distances (`servers/rendering/directional_shadow_splits.h`, shared by the renderer's culling and the cascade debug view):

- It uses only the camera's near plane, `directional_shadow_max_distance` (or the camera's far plane) and the number of splits. No scene content, no frame-to-frame state, so the distances never change while the camera moves, turns or zooms and the shadows cannot jump or shimmer. The existing texel snapping of each cascade is unchanged.
- The cascade ends form a geometric series. The bounding sphere of a cascade `[a, b]` has radius `sqrt(((b - a) / 2)^2 + b^2 * (tan_x^2 + tan_y^2))`, and the shadow texels per screen pixel at its start are proportional to `r / a`. That ratio is equal in all cascades exactly when `b / a` is the same for all of them, so every cascade is equally sharp where it starts and the step in sharpness at each seam is the same. It does not depend on the field of view.
- The series starts at 60 times the near plane (3 m for the default 0.05 m); the first cascade also covers everything in front of that. A step is at most 4x, so with a very long shadow distance the series starts later instead (100 m, 2 splits: first split ends at 25 m).
- Automatic always blends into the next cascade (as `directional_shadow_blend_splits` does), because a visible edge between cascades is what makes shadows look inconsistent. The split and blend properties are hidden in the inspector while the mode is automatic.
- Orthogonal cameras get equal-length cascades (pixel size is the same at all distances).
- The radius of each cascade's bounding sphere is rounded up to one of 8 sizes per octave (at most 9 % larger). The sphere follows the field of view and the aspect ratio, so without this the shadow maps are re-fitted every frame while zooming or resizing the window, and the shadows shimmer (the cascade distances themselves do not depend on the field of view or aspect ratio and never move). Moving and turning the camera was already stable (texel snapping).

Split ends for 4 splits, near 0.05, shadow distance 100 m (measured in `tests/directional_shadow_splits`, view depth in m): manual 10.1 / 20.0 / 48.9, automatic 7.2 / 17.3 / 41.9. Computed shadow texels per screen pixel (720p, 70 degrees, 2048 px per cascade, lower is sharper):

| Distance | 1 m | 2 m | 3 m | 5 m | 8 m | 12 m | 20 m | 30 m | 50 m | 80 m |
|---|---|---|---|---|---|---|---|---|---|---|
| Manual (0.1 / 0.2 / 0.5) | 7.6 | 3.8 | 2.5 | 1.5 | 1.0 | 1.2 | 0.7 | 1.2 | 0.7 | 0.9 |
| Automatic | 5.5 | 2.7 | 1.8 | 1.1 | 1.6 | 1.1 | 1.5 | 1.0 | 1.5 | 0.9 |

Automatic is sharper up close and a little softer in the middle of the larger cascades; the worst value from 1 m on is 5.5 instead of 7.6, and from 5 m on it never exceeds 1.6. Where it matters more is when the setup changes: a shadow distance of 400 m with the old fractions puts the first split at 40 m, Automatic keeps one near the camera.

Motion test (`--mode=motion`, hard shadow filter so that filter noise does not hide the grid, 60 frames per phase, a wall's shadow edge measured at 12 fixed depths from 4 to 90 m, summed movement of the edge over all depths and frames):

| Phase | Manual | Automatic |
|---|---|---|
| Move 3 m and turn 3 degrees | edge wanders at most 2.3 cm, cascade ends do not move | at most 2.1 cm, ends do not move (except 15 cm inside a blend zone: the edge slides from one cascade's grid to the next, which is the point of blending) |
| Zoom (field of view 70 to 110 to 40 and back) | 3403 cm | 1713 cm |
| Window size (width 800 to 1600, height 600 to 720) | 2962 cm | 887 cm |

The largest distance between the edge's positions in a zoom is about the same in both (85 to 90 cm at 60 m, because the shadow map is coarser at the widest field of view); automatic just gets there in a few steps instead of a jitter every frame. Cascade ends read from the debug colors do not change with the field of view or the window size (the 1 to 5 m spread seen at the far ends in zoom and resize runs is pixel quantisation, the same in manual).

Seams (`--mode=seam`, jump of the wall-shadow edge between neighboring depths in pixels): manual without blending 4.7 px at the 20 m cascade end (12 px with 2 splits at 10 m), manual with blending 1.95 px, automatic 2.2 px; elsewhere the same measure gives 1.5 to 1.8 px, the noise of the measurement.

- Test: `godot --path tests/directional_shadow_splits --rendering-method forward_plus -- --mode=splits --split=manual|auto|default [--project-auto] [--count=2] [--near=0.5] [--max=40] [--fov=25]`, line `SPLITS ... ends: ...` (view depth in m where the cascade color changes). `--mode=view --out=a.png` renders a grid of posts for comparing shadows by eye, `--mode=seam [--blend]` measures the seam jump, `--mode=motion [--measure=edges|ends] [--phases=move_turn,zoom,resize] [--hard]` moves, zooms and resizes (all three modes need a few minutes with software Vulkan). Unit test of the numbers: `tests/servers/rendering/test_directional_shadow_splits.cpp` (needs a `tests=yes` build).
- **The 15 cm outlier at the split (move_turn, auto, 17 to 19 m) and the zoom outlier at 45 m.** Both come from the normal bias, which grows with the texel size of the cascade, so two cascades place the same shadow edge about 15 cm apart (cascade 3 reads 4.17 m, cascades 1 and 2 read 4.32 m for a wall shadow whose true end is about 4.3 m). When the camera crosses a split, the measured edge moves from one value to the other. Without blending that is one jump of 18 cm (about 5 px) in a single frame (manual, `--split=manual`). With blending, in manual and in Automatic, the move takes several frames (Automatic: 4 cm, then 8 cm; manual with blend: 2 cm, then 8 cm, plus 2 cm flicker), so the two cascade edges cross-fade; it is the same size in both modes (Automatic 15.2 cm at 17 to 19 m, manual with blend 13.8 cm at 19 to 22 m, the depth range differs because the splits are at 17.4 and 20.2 m). The zoom outlier at 45 m (Automatic 90 cm, manual 39 cm) is the last cascade: Automatic puts 45 m into cascade 4, manual only from 50 m, and in manual the same 84 cm shows at 58 m. With `--normal-bias=0` Automatic drops from 90 to 28 cm and manual at 58 m from 84 to 41 cm. These numbers are software Vulkan and the PC (RTX 5090) run of the same test (PR #619 thread), `--depths=...`, `--strip=<m> --out=x.png` (picture of the edge, one row per second frame) and `--normal-bias=<n>` reproduce them.
- Seen while testing, not caused by this change: a single 200 m wide roof does not shade the floor under it in the first two cascades (a 100 m roof does), in Manual as well. Cause: the shadow pancake clamped the depth per vertex in the vertex shader, which distorts triangles with vertices far outside a cascade (`pancake=0` or subdividing the roof hides it; the culling setting is not involved). Fixed separately in PR #621 (hardware depth clamp, test `tests/large_shadow_caster`). The test projects of this section use 60 m roof tiles, so they do not depend on that fix.
