shader_type spatial;
// Trees and bushes in the shared wind. The whole plant bends as one (flow sampled at the plant
// origin, so a gust band passes through a forest tree by tree) and the leaves flutter on top.
// Set flutter to 0 for trunks and branches.
render_mode cull_disabled;

#include "wind_global.gdshaderinc"

uniform vec4 albedo : source_color = vec4(0.18, 0.30, 0.08, 1.0);
uniform float tree_height = 6.0;
// Metres of bend at the top of the tree per unit of wind (0.08 is about 0.2 m in a breeze, never more than about half a metre).
uniform float sway = 0.08;
// Leaf flutter amplitude (0 = rigid).
uniform float flutter = 0.3;
uniform float roughness : hint_range(0.0, 1.0) = 0.8;

void vertex() {
	vec3 origin = MODEL_MATRIX[3].xyz;
	vec3 world = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	float w = clamp(VERTEX.y / max(tree_height, 1e-3), 0.0, 1.0);
	vec2 flow = wind_flow_at(origin);
	// Soft limit: a storm must not stretch the tree.
	float strength = length(flow);
	float bend = strength / sqrt(1.0 + (strength * sway / 0.5) * (strength * sway / 0.5));
	vec2 dir = strength > 1e-4 ? flow / strength : vec2(1.0, 0.0);
	vec3 offset = vec3(dir.x, -0.04 * w, dir.y) * bend * sway * w * w;
	if (flutter > 0.0) {
		offset += wind_sway_vertex(world, w, flutter) * 0.25;
	}
	VERTEX += inverse(mat3(MODEL_MATRIX)) * offset;
}

void fragment() {
	ALBEDO = albedo.rgb;
	ROUGHNESS = roughness;
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	// ALBEDO is an sRGB value in Compatibility, BACKLIGHT is linear in all renderers.
	BACKLIGHT = pow(ALBEDO, vec3(2.2)) * 0.25;
#else
	BACKLIGHT = ALBEDO * 0.25;
#endif
}
