shader_type spatial;
// Soft beams of sunlight falling through the tree crowns. Each instance is a quad along the sun direction that turns
// around that axis to face the camera. INSTANCE_CUSTOM: x = width, y = length, z = random, w = strength.
// Alpha blended (not added), so Compatibility, which blends in sRGB space, looks the same within a little.
render_mode unshaded, blend_mix, cull_disabled, depth_draw_never, skip_vertex_transform;

#include "meadow_common.gdshaderinc"

varying vec2 v_uv;
varying float v_strength;
varying vec3 v_world;
varying float v_seed;

void vertex() {
	vec3 top = MODEL_MATRIX[3].xyz;
	vec3 axis = -normalize(u_sun_dir); // the light travels down
	float width = INSTANCE_CUSTOM.x;
	float len = INSTANCE_CUSTOM.y;
	vec3 to_cam = INV_VIEW_MATRIX[3].xyz - top;
	vec3 side = normalize(cross(axis, to_cam) + vec3(1e-5));
	// UV.y 0 at the top of the beam, 1 at the bottom
	vec3 world = top + axis * len * UV.y + side * (UV.x - 0.5) * 2.0 * width * (0.7 + 0.5 * UV.y);
	v_world = world;
	v_uv = UV;
	v_seed = INSTANCE_CUSTOM.z;
	float dist = length(to_cam);
	v_strength = INSTANCE_CUSTOM.w * smoothstep(2.0, 10.0, dist) * (1.0 - smoothstep(70.0, 130.0, dist)) * meadow_cloud_lit(top.xz);
	VERTEX = (VIEW_MATRIX * vec4(world, 1.0)).xyz;
}

void fragment() {
	float across = 1.0 - abs(v_uv.x * 2.0 - 1.0);
	float soft = smoothstep(0.0, 0.7, across);
	float ends = smoothstep(0.0, 0.4, v_uv.y) * (1.0 - smoothstep(0.35, 0.95, v_uv.y));
	float above_ground = smoothstep(0.0, 3.0, v_world.y - meadow_height(v_world.xz)); // no hard cut where it meets the ground
	float streak = 0.65 + 0.35 * meadow_noise(vec2(v_uv.x * 5.0 + v_seed * 20.0, v_world.y * 0.4 + u_time * 0.15));
	float a = soft * soft * soft * ends * above_ground * streak * v_strength * 0.11;
	ALBEDO = meadow_out(meadow_dec(u_haze_sun) * 1.1);
	ALPHA = clamp(a, 0.0, 1.0);
}
