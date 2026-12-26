shader_type spatial;
render_mode unshaded, cull_disabled, depth_draw_opaque, blend_mix;
// Default look of RibbonLine3D and RibbonTrail3D: the texture times the vertex colour times the tint.
// Normal blending. See ribbon_add.gdshader for the glowing variant.

#include "res://addons/spline_kit/ribbon_billboard.gdshaderinc"

uniform sampler2D albedo_texture : source_color, hint_default_white, filter_linear_mipmap, repeat_enable;
uniform vec4 tint : source_color = vec4(1.0);
uniform float miter_limit = 3.0;

void vertex() {
	ribbon_vertex(VERTEX, NORMAL, CUSTOM0, CUSTOM1, UV2.x, MODELVIEW_MATRIX, miter_limit);
}

void fragment() {
	vec4 c = texture(albedo_texture, UV) * ribbon_vertex_color(COLOR) * tint;
	ALBEDO = c.rgb;
	ALPHA = c.a;
}
