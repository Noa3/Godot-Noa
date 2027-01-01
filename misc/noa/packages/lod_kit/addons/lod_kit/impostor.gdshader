shader_type spatial;
// Octahedral impostor: the far layer of a LOD chain. One camera-facing quad per object, drawn from a baked
// atlas of the object seen from up to grid x grid directions, on the upper hemisphere or on the whole sphere
// (ImpostorBaker). The four captured views nearest to the actual view direction are blended, so walking
// around a distant tree turns it smoothly instead of snapping between pictures. The pictures of all variants
// share one Texture2DArray of pages; a lookup table (view_table) says where the picture of a view is, and a
// view that was not baked is replaced by the nearest baked one. With a depth channel (normal alpha) every
// picture is shifted per pixel towards the actual view direction (one parallax step), which hides most of the
// jump between two views. INSTANCE_CUSTOM.x is the variant. ImpostorAtlas.make_material() sets every uniform.
//
// Tight strips (optional, see ImpostorAtlas.make_strip_mesh): instead of one quad the impostor is drawn as
// strip_bands horizontal strips, each only as wide as the silhouette of the object is there. The baker stores,
// for every patch of four neighbouring views (the ones this shader blends) and every band, the columns the
// silhouette covers from any direction in the patch (strip_table); the vertex shader moves the corners of the
// strips to those columns plus a margin for the filtering of the mip level. Fewer pixels are rasterized; the
// ones that are drawn are the same. Where the silhouette is not known to match (looking straight down or up,
// a tilted instance, a hemisphere impostor seen from below) the strip is the full width.
//
// The fade with the detailed layer is a screen-door crossfade: both shaders compute the same visible
// fraction from the distance, the detailed layer keeps the pixels below it, the impostor the rest, so the
// pixel set is exactly complementary (no double object, no hole). See lod_fade.gdshaderinc.
render_mode cull_disabled, world_vertex_coords;

#include "lod_fade.gdshaderinc"

const int MAX_VARIANTS = 64;

uniform sampler2DArray albedo_tex : source_color, filter_linear_mipmap, repeat_disable;
uniform sampler2DArray normal_tex : filter_linear_mipmap, repeat_disable;
uniform sampler2D view_table : filter_nearest, repeat_disable;  // per variant row, per view: slot (RG), exists (B)
uniform vec4 variant_info[MAX_VARIANTS];  // xyz = bounding-sphere center (model units), w = radius
uniform vec4 variant_lod[MAX_VARIANTS];   // x = model height (m), y = light through the leaves (0 = needles), z = 1: views from all sides, w = parallax strength
uniform float grid = 8.0;
uniform float page_frames = 8.0;
// Distance band of this layer for a 25 m object: fade in over x..y, fade out over z..w (0 = never).
uniform vec4 band = vec4(130.0, 150.0, 5600.0, 6000.0);
// Tight strips: number of strips of the mesh (0 = one full quad), the table of what every picture holds.
uniform float strip_bands = 0.0;
uniform sampler2D strip_table : filter_nearest, repeat_disable;  // per variant row, per patch and band: column min, max of the silhouette (1/255 of the width)
uniform float strip_margin = 2.0;  // margin of the strips in texels of the mip level the fragment shader reads
uniform float strip_slack = 0.05;  // extra margin (share of the half width) for where a blended picture reaches beyond the silhouette
uniform float frame_px = 128.0;  // pixels of one picture
// Parallax fades out for impostors smaller than this on the screen (pixels, quad height): full strength from
// this size up, none below half of it (0 = never). Saves the texture reads of the parallax steps.
uniform float parallax_min_px = 0.0;
// With strips: the strip mesh draws the impostors from this size on the screen (pixels, quad height) and the
// plain quad mesh (strip_bands = 0, same value) the smaller ones; each drops the others in the vertex shader.
// Small impostors gain little from strips and would pay for 32 instead of 4 vertices. 0 = no selection.
uniform float strip_min_px = 0.0;
// Debug: strips of the full width (measures the strips' effect on the picture, apart from the triangles).
uniform float strip_full = 0.0;
// 1: colour every rasterized pixel of the impostors white, before any discard (measures the area).
uniform float show_area = 0.0;
// Debug colour (a = strength): shows where the impostors are drawn.
uniform vec4 debug_tint : source_color = vec4(1.0, 0.0, 0.0, 0.0);

varying vec3 q_obj;          // object-space offset from the sphere center of this point of the quad
varying flat vec4 slots;     // slot of each of the four frames (-1 = none)
varying flat vec4 wts;
varying flat vec3 dv0;       // capture directions of the four frames
varying flat vec3 dv1;
varying flat vec3 dv2;
varying flat vec3 dv3;
varying flat vec3 v_obj;     // direction to the camera, object space
varying flat float radius;
varying flat float parallax;
varying flat float cam_dist;
varying flat vec4 band_scaled;
varying flat float through;

vec3 oct_dir(vec2 cell, bool sphere) {
	vec2 t = cell / (grid - 1.0) * 2.0 - 1.0;
	if (sphere) {
		float h = 1.0 - abs(t.x) - abs(t.y);
		if (h < 0.0) {
			t = (1.0 - abs(t.yx)) * vec2(t.x >= 0.0 ? 1.0 : -1.0, t.y >= 0.0 ? 1.0 : -1.0);
		}
		return normalize(vec3(t.x, h, t.y));
	}
	vec2 p = vec2(t.x + t.y, t.x - t.y) * 0.5;
	float y = 1.0 - abs(p.x) - abs(p.y);
	return normalize(vec3(p.x, max(y, 0.0), p.y));
}

vec2 oct_cell(vec3 d, bool sphere) {
	vec2 p = d.xz / (abs(d.x) + abs(d.y) + abs(d.z));
	if (sphere) {
		if (d.y < 0.0) {
			p = (1.0 - abs(p.yx)) * vec2(p.x >= 0.0 ? 1.0 : -1.0, p.y >= 0.0 ? 1.0 : -1.0);
		}
		return (p * 0.5 + 0.5) * (grid - 1.0);
	}
	vec2 t = vec2(p.x + p.y, p.x - p.y);
	return (t * 0.5 + 0.5) * (grid - 1.0);
}

// Frame-local uv of a point Q (object units, relative to the sphere center) in the frame captured
// along d (orthographic, same camera basis as the baker).
vec2 frame_uv(vec3 d, vec3 q, float r) {
	vec3 up = abs(d.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(0.0, 0.0, -1.0);
	vec3 x = normalize(cross(up, d));
	vec3 y = cross(d, x);
	return vec2(dot(q, x), -dot(q, y)) / (2.0 * r) + 0.5;
}

float slot_of(int id, vec2 cell) {
	ivec2 c = ivec2(cell);
	vec4 t = texelFetch(view_table, ivec2(c.x + c.y * int(grid), id), 0);
	if (t.b < 0.5) {
		return -1.0;
	}
	return floor(t.r * 255.0 + 0.5) + 256.0 * floor(t.g * 255.0 + 0.5);
}

// The cell whose picture is used for cell c: c itself, or the nearest baked cell within two cells.
vec2 resolve(int id, vec2 c, out float slot) {
	slot = slot_of(id, c);
	if (slot >= 0.0) {
		return c;
	}
	float best = 1e9;
	vec2 found = c;
	for (int dy = -2; dy <= 2; dy++) {
		for (int dx = -2; dx <= 2; dx++) {
			vec2 n = c + vec2(float(dx), float(dy));
			if (n.x < 0.0 || n.y < 0.0 || n.x > grid - 1.0 || n.y > grid - 1.0) {
				continue;
			}
			float s = slot_of(id, n);
			float dd = float(dx * dx + dy * dy);
			if (s >= 0.0 && dd < best) {
				best = dd;
				found = n;
				slot = s;
			}
		}
	}
	return found;
}

void vertex() {
	int id = clamp(int(INSTANCE_CUSTOM.x + 0.5), 0, MAX_VARIANTS - 1);
	vec4 info = variant_info[id];
	bool sphere = variant_lod[id].z > 0.5;
	mat3 m = mat3(MODEL_MATRIX);
	float s = length(m[1]);
	vec3 center = (MODEL_MATRIX * vec4(info.xyz, 1.0)).xyz;
	float rw = info.w * s;
	vec3 to_cam = CAMERA_POSITION_WORLD - center;
	through = variant_lod[id].y;
	radius = info.w;
	// size of the impostor on the screen (pixels), for the parallax cut-off and the margin of the strips
	float focal = abs(PROJECTION_MATRIX[1][1]) * VIEWPORT_SIZE.y * 0.5;  // abs: some renderers flip y
	bool perspective = abs(PROJECTION_MATRIX[2][3]) > 0.5;
	float screen_px = perspective ? 2.0 * rw * focal / max(length(to_cam), 0.01) : 1.0e6;
	float par = variant_lod[id].w;
	if (parallax_min_px > 0.0) {
		par *= smoothstep(0.5 * parallax_min_px, parallax_min_px, screen_px);
		par = par < 0.03 ? 0.0 : par;
	}
	parallax = par;
	cam_dist = lod_distance(MODEL_MATRIX[3].xyz);
	band_scaled = lod_band_for_height(band, variant_lod[id].x * s);
	// objects still drawn in detail: no quad at all (a near quad would rasterize and discard every pixel)
	bool hidden = cam_dist < band_scaled.x || (band_scaled.w > 0.0 && cam_dist > band_scaled.w);

	bool large = screen_px >= strip_min_px;
	bool drop = hidden || (strip_min_px > 0.0 && (strip_bands > 0.5 ? !large : large));
	if (drop) {
		VERTEX = vec3(0.0);
	} else {
		// camera direction in object space (hemisphere variants: folded onto the captured upper hemisphere)
		vec3 d_obj = normalize(inverse(m) * to_cam);
		vec3 view_obj = d_obj;
		v_obj = d_obj;
		if (!sphere) {
			d_obj.y = max(d_obj.y, 0.0);
			d_obj = normalize(d_obj);
		}
		vec2 g = clamp(oct_cell(d_obj, sphere), vec2(0.0), vec2(grid - 1.0));
		vec2 base = min(floor(g), vec2(grid - 2.0));
		vec2 f = g - base;
		wts = vec4((1.0 - f.x) * (1.0 - f.y), f.x * (1.0 - f.y), (1.0 - f.x) * f.y, f.x * f.y);
		float s0, s1, s2, s3;
		vec2 c0 = resolve(id, base, s0);
		vec2 c1 = resolve(id, base + vec2(1.0, 0.0), s1);
		vec2 c2 = resolve(id, base + vec2(0.0, 1.0), s2);
		vec2 c3 = resolve(id, base + vec2(1.0, 1.0), s3);
		slots = vec4(s0, s1, s2, s3);
		dv0 = oct_dir(c0, sphere);
		dv1 = oct_dir(c1, sphere);
		dv2 = oct_dir(c2, sphere);
		dv3 = oct_dir(c3, sphere);

		// spherical billboard facing the camera
		vec3 fwd = normalize(to_cam);
		vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), fwd));
		vec3 upv = cross(fwd, right);
		vec2 corner = vec2(UV.x * 2.0 - 1.0, 1.0 - UV.y * 2.0);
		if (strip_bands > 0.5) {
			// tight strips: the corners of this strip move in to the columns of the silhouette
			bool upright = normalize(m[1]).y > 0.9985;  // the quad axes follow the world up: only right for instances that stand
			bool known = abs(view_obj.y) < 0.98 && (sphere || view_obj.y > -0.03);
			if (upright && known && strip_full < 0.5) {
				int bands = int(strip_bands + 0.5);
				int patch = int(base.x + base.y * (grid - 1.0) + 0.5);
				vec2 t = texelFetch(strip_table, ivec2(patch * bands + int(UV2.x + 0.5), id), 0).rg;
				// margin (in quad half widths) for the filtering of the mip level the fragment shader will pick
				float mip = perspective ? clamp(log2(max(frame_px / max(screen_px, 1.0), 1.0)) + 0.5, 0.0, 3.5) : 3.5;
				float pad = (strip_margin * exp2(mip) + 2.0) * 2.0 / frame_px + strip_slack;
				if (t.g < t.r) {
					corner.x = 0.0;  // nothing in this band
				} else {
					float lo = max(t.r * 2.0 - 1.0 - pad, -1.0);
					float hi = min(t.g * 2.0 - 1.0 + pad, 1.0);
					corner.x = UV.x < 0.5 ? lo : hi;
				}
			}
		}
		vec3 world = center + (right * corner.x + upv * corner.y) * rw;
		VERTEX = world;
		q_obj = inverse(m) * (world - center);
	}
}

// Mip level the hardware would pick for a page coordinate. textureQueryLod does not exist in the
// Compatibility renderer (OpenGL ES 3), where the level is taken from the screen-space derivatives.
float page_lod(vec2 page_uv) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	vec2 texels = page_uv * vec2(textureSize(albedo_tex, 0).xy);
	vec2 dx = dFdx(texels);
	vec2 dy = dFdy(texels);
	return max(0.5 * log2(max(max(dot(dx, dx), dot(dy, dy)), 1e-8)), 0.0);
#else
	return textureQueryLod(albedo_tex, page_uv).x;
#endif
}

// Texture coordinate of slot in its page, f = frame-local uv.
vec3 slot_coord(float slot, vec2 f) {
	int pf = int(page_frames);
	int slot_i = int(slot + 0.5);
	int per_page = pf * pf;
	int page = slot_i / per_page;
	int r = slot_i - page * per_page;
	vec2 origin = vec2(float(r - (r / pf) * pf), float(r / pf));
	// half a texel inset so bilinear filtering never reads the neighboring frame
	vec2 inset = clamp(f, vec2(0.004), vec2(0.996));
	return vec3((origin + inset) / page_frames, float(page));
}

// uv in the frame of capture direction dv for the point q of the quad, moved by parallax steps: the picture
// stores the depth of the surface, so the ray of the actual view direction is intersected with it (two steps).
vec2 corner_uv(float slot, vec3 dv, float lod) {
	vec2 uv = frame_uv(dv, q_obj, radius);
	if (parallax > 0.0 && slot >= 0.0) {
		float facing = max(dot(v_obj, dv), 0.35);
		for (int i = 0; i < 2; i++) {
			if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) {
				break;
			}
			vec3 c = slot_coord(slot, uv);
			if (textureLod(albedo_tex, c, lod).a < 0.5) {
				break;
			}
			float depth = textureLod(normal_tex, c, lod).a;
			// distance of the stored surface from the sphere center along dv: +r (nearest) ... -r (farthest)
			float h = radius - 2.0 * radius * depth;
			float t = clamp((h - dot(q_obj, dv)) / facing, -radius, radius) * parallax;
			vec2 next = frame_uv(dv, q_obj + v_obj * t, radius);
			if (any(lessThan(next, vec2(0.0))) || any(greaterThan(next, vec2(1.0)))
					|| textureLod(albedo_tex, slot_coord(slot, next), lod).a < 0.5) {
				break;
			}
			uv = next;
		}
	}
	return uv;
}

vec4 tap(sampler2DArray t, float slot, vec2 f, float lod) {
	if (slot < 0.0 || any(lessThan(f, vec2(0.0))) || any(greaterThan(f, vec2(1.0)))) {
		return vec4(0.0);
	}
	return textureLod(t, slot_coord(slot, f), lod);
}

void fragment() {
	if (show_area > 0.5) {
		// measuring mode: every rasterized pixel white, before any discard
		ALBEDO = vec3(0.0);
		EMISSION = vec3(1.0);
		SPECULAR = 0.0;
	} else {
		// cap the mip level so a frame never bleeds into its neighbors in the page; computed first, before any
		// discard, because the Compatibility renderer takes it from screen-space derivatives
		vec3 c0 = slot_coord(max(slots.x, 0.0), frame_uv(dv0, q_obj, radius));
		float lod = slots.x >= 0.0 ? min(page_lod(c0.xy), 3.5) : 0.0;

		// screen-door crossfade: the detailed layer keeps exactly the other pixels
		if (!lod_keep(band_scaled, cam_dist, lod_dither(FRAGCOORD.xy))) {
			discard;
		}

		vec2 f0 = corner_uv(slots.x, dv0, lod), f1 = corner_uv(slots.y, dv1, lod);
		vec2 f2 = corner_uv(slots.z, dv2, lod), f3 = corner_uv(slots.w, dv3, lod);
		vec4 a0 = tap(albedo_tex, slots.x, f0, lod), a1 = tap(albedo_tex, slots.y, f1, lod);
		vec4 a2 = tap(albedo_tex, slots.z, f2, lod), a3 = tap(albedo_tex, slots.w, f3, lod);
		vec4 w = wts * vec4(a0.a, a1.a, a2.a, a3.a);
		float cov = w.x + w.y + w.z + w.w;
		if (cov < 0.5) {
			discard;
		}
		vec3 col = (a0.rgb * w.x + a1.rgb * w.y + a2.rgb * w.z + a3.rgb * w.w) / cov;
		vec3 n = tap(normal_tex, slots.x, f0, lod).rgb * w.x + tap(normal_tex, slots.y, f1, lod).rgb * w.y
				+ tap(normal_tex, slots.z, f2, lod).rgb * w.z + tap(normal_tex, slots.w, f3, lod).rgb * w.w;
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
}
