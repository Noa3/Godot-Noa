# Compatibility: spot light shadow bias

**Problem.** A smooth, shiny object lit by a shadow-casting spot light showed dark, jagged rings around the
highlight in the Compatibility renderer (self-shadowing), with the default bias. Forward+ and Mobile were clean.
Turning the shadow off, or raising `shadow_bias` to 0.3, removed the rings.

**Cause.** Forward+ and Mobile add `shadow_bias / 100` to the depth of the shadow lookup (in the receiver).
Compatibility instead pushed the vertices of the casters away from the light while rendering the shadow map,
by `shadow_bias / 10 * range / distance_to_light`. That push gets smaller with distance, but the depth error of
a perspective shadow map grows with distance, so at a few metres from a light with a long range the bias was
too small and the surface shadowed itself.

**Change.** Spot lights in Compatibility use the same lookup bias as the other renderers: `shadow_bias / 100`
is added to the depth of the lookup (`shadow_coord.z += bias * w` in the vertex shader of `scene.glsl`, per-light
value in the positional shadow UBO, which keeps its size) and the shadow map pass no longer moves the casters
for spot lights. Omni and directional lights are unchanged.

**Test.** `tests/compat_spot_shadow` (one script, prints the depth of the deepest dark line on the lit part of
a sphere, exit code 1 above 12 levels): 203 before the change, 3.7 after in Compatibility; Forward+ 8.5 either way.

```bash
godotn --path tests/compat_spot_shadow --script res://main.gd --rendering-method gl_compatibility --rendering-driver opengl3
```

Existing Compatibility projects with spot shadows get slightly different bias (usually less acne, contact
shadows may move a little); `shadow_bias` keeps its meaning.
