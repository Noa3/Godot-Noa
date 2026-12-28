// A black layer of alpha 0.7 over a white ground must keep 0.3 of it in all renderers.
shader_type spatial;
render_mode unshaded, blend_mix;
#include "res://noa_srgb.gdshaderinc"
void fragment() {
	ALBEDO = vec3(0.0);
	ALPHA = noa_dark_alpha(0.7);
}
