shader_type spatial;
// Octahedral impostor: the far layer of a LOD chain. One camera-facing quad per object, drawn from a baked
// atlas of the object seen from grid x grid directions on the upper hemisphere (ImpostorBaker). The four
// captured views nearest to the actual view direction are blended, so walking around a distant tree turns
// it smoothly instead of snapping between pictures. All variants live in one Texture2DArray;
// INSTANCE_CUSTOM.x is the layer. ImpostorAtlas.make_material() sets every uniform.
//
// The fade with the detailed layer is a screen-door crossfade: both shaders compute the same visible
// fraction from the distance, the detailed layer keeps the pixels below it, the impostor the rest, so the
// pixel set is exactly complementary (no double object, no hole). See lod_fade.gdshaderinc.
render_mode cull_disabled, world_vertex_coords;

#include "lod_fade.gdshaderinc"

const int MAX_VARIANTS = 64;

uniform sampler2DArray albedo_tex : source_color, filter_linear_mipmap, repeat_disable;
uniform sampler2DArray normal_tex : filter_linear_mipmap, repeat_disable;
uniform vec4 variant_info[MAX_VARIANTS];  // xyz = bounding-sphere centre (model units), w = radius
uniform vec4 variant_lod[MAX_VARIANTS];   // x = model height (m) for the distance scaling, y = light through the leaves (0 = needles)
uniform float grid = 8.0;
// Distance band of this layer for a 25 m object: fade in over x..y, fade out over z..w (0 = never).
uniform vec4 band = vec4(130.0, 150.0, 5600.0, 6000.0);
// Debug colour (a = strength): shows where the impostors are drawn.
uniform vec4 debug_tint : source_color = vec4(1.0, 0.0, 0.0, 0.0);

varying vec2 f0;  // frame-local uv of the four blended frames (outside [0,1] = not covered)
varying vec2 f1;
varying vec2 f2;
varying vec2 f3;
varying vec2 base_cell;
varying vec4 wts;
varying float layer;
varying float cam_dist;
varying vec4 band_scaled;
varying float through;

vec3 oct_dir(vec2 cell) {
	vec2 t = cell / (grid - 1.0) * 2.0 - 1.0;
	vec2 p = vec2(t.x + t.y, t.x - t.y) * 0.5;
	float y = 1.0 - abs(p.x) - abs(p.y);
	return normalize(vec3(p.x, max(y, 0.0), p.y));
}

vec2 oct_cell(vec3 d) {
	vec2 p = d.xz / (abs(d.x) + abs(d.y) + abs(d.z));
	vec2 t = vec2(p.x + p.y, p.x - p.y);
	return (t * 0.5 + 0.5) * (grid - 1.0);
}

// Frame-local uv of a point Q (object units, relative to the sphere centre) in the frame captured
// along the direction of `cell` (orthographic, same camera basis as the baker).
vec2 frame_uv(vec2 cell, vec3 q, float r) {
	vec3 d = oct_dir(cell);
	vec3 up = abs(d.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(0.0, 0.0, -1.0);
	vec3 x = normalize(cross(up, d));
	vec3 y = cross(d, x);
	return vec2(dot(q, x), -dot(q, y)) / (2.0 * r) + 0.5;
}

void vertex() {
	int id = clamp(int(INSTANCE_CUSTOM.x + 0.5), 0, MAX_VARIANTS - 1);
	layer = float(id);
	vec4 info = variant_info[id];
	mat3 m = mat3(MODEL_MATRIX);
	float s = length(m[1]);
	vec3 centre = (MODEL_MATRIX * vec4(info.xyz, 1.0)).xyz;
	float rw = info.w * s;
	vec3 to_cam = CAMERA_POSITION_WORLD - centre;
	through = variant_lod[id].y;
	cam_dist = lod_distance(MODEL_MATRIX[3].xyz);
	band_scaled = lod_band_for_height(band, variant_lod[id].x * s);
	// objects still drawn in detail: no quad at all (a near quad would rasterise and discard every pixel)
	bool hidden = cam_dist < band_scaled.x || (band_scaled.w > 0.0 && cam_dist > band_scaled.w);

	// camera direction in object space, folded onto the captured hemisphere
	vec3 d_obj = normalize(inverse(m) * to_cam);
	d_obj.y = max(d_obj.y, 0.0);
	d_obj = normalize(d_obj);
	vec2 g = clamp(oct_cell(d_obj), vec2(0.0), vec2(grid - 1.0));
	vec2 base = min(floor(g), vec2(grid - 2.0));
	vec2 f = g - base;
	wts = vec4((1.0 - f.x) * (1.0 - f.y), f.x * (1.0 - f.y), (1.0 - f.x) * f.y, f.x * f.y);

	// spherical billboard facing the camera
	vec3 fwd = normalize(to_cam);
	vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), fwd));
	vec3 upv = cross(fwd, right);
	vec2 corner = vec2(UV.x * 2.0 - 1.0, 1.0 - UV.y * 2.0);
	vec3 world = centre + (right * corner.x + upv * corner.y) * rw;
	VERTEX = hidden ? vec3(0.0) : world;

	vec3 q = inverse(m) * (world - centre);
	base_cell = base;
	f0 = frame_uv(base, q, info.w);
	f1 = frame_uv(base + vec2(1.0, 0.0), q, info.w);
	f2 = frame_uv(base + vec2(0.0, 1.0), q, info.w);
	f3 = frame_uv(base + vec2(1.0, 1.0), q, info.w);
}

vec4 tap(sampler2DArray t, vec2 cell, vec2 f, float lod) {
	if (any(lessThan(f, vec2(0.0))) || any(greaterThan(f, vec2(1.0)))) {
		return vec4(0.0);
	}
	// half a texel inset so bilinear filtering never reads the neighbouring frame
	vec2 inset = clamp(f, vec2(0.004), vec2(0.996));
	return textureLod(t, vec3((cell + inset) / grid, layer), lod);
}

void fragment() {
	// screen-door crossfade: the detailed layer keeps exactly the other pixels
	if (!lod_keep(band_scaled, cam_dist, lod_dither(FRAGCOORD.xy))) {
		discard;
	}

	// cap the mip level so a frame never bleeds into its neighbours in the atlas
	vec2 c1 = base_cell + vec2(1.0, 0.0), c2 = base_cell + vec2(0.0, 1.0), c3 = base_cell + vec2(1.0, 1.0);
	float lod = min(textureQueryLod(albedo_tex, (base_cell + f0) / grid).x, 3.5);
	vec4 a0 = tap(albedo_tex, base_cell, f0, lod), a1 = tap(albedo_tex, c1, f1, lod);
	vec4 a2 = tap(albedo_tex, c2, f2, lod), a3 = tap(albedo_tex, c3, f3, lod);
	vec4 w = wts * vec4(a0.a, a1.a, a2.a, a3.a);
	float cov = w.x + w.y + w.z + w.w;
	if (cov < 0.5) {
		discard;
	}
	vec3 col = (a0.rgb * w.x + a1.rgb * w.y + a2.rgb * w.z + a3.rgb * w.w) / cov;
	vec3 n = tap(normal_tex, base_cell, f0, lod).rgb * w.x + tap(normal_tex, c1, f1, lod).rgb * w.y
			+ tap(normal_tex, c2, f2, lod).rgb * w.z + tap(normal_tex, c3, f3, lod).rgb * w.w;
	n = normalize(n / cov * 2.0 - 1.0);
	vec3 nw = normalize(mat3(MODEL_MATRIX) * n);
	NORMAL = normalize((VIEW_MATRIX * vec4(nw, 0.0)).xyz);
	ALBEDO = mix(col, debug_tint.rgb, debug_tint.a);
	ROUGHNESS = 0.85;
	// No specular, and no backlight for needles: the baked normals of two-sided needle cards all face the
	// bake camera, so against the sun both terms would light whole forests chalk-white. Broad leaves let
	// the sun through, or a third of the crown turns black against the light; brown is wood and stays dark.
	SPECULAR = 0.0;
	BACKLIGHT = vec3(1.10, 1.0, 0.50) * through * smoothstep(0.95, 1.35, col.g / max(col.r, 0.001));
}
