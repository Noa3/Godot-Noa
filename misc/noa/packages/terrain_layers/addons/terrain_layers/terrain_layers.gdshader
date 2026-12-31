shader_type spatial;
// Terrain with up to 12 physically based ground layers (meadow, forest floor, path, gravel, rock, scree, snow, trodden
// earth, limestone cliff, alpine turf, needle litter, moss) taken from two texture arrays.
//
// The weight of each layer comes from rules (height, slope, noise: meadow below, alpine turf above, forest floor in
// patches, rock on steep slopes, scree below it, moss on damp rock, gravel on the shore, snow above the snow line) and
// from up to three painted control maps (RGBA each, four layers per map) that take over where they have weight.
// Layers are blended by their height so that stones stand out of soil instead of fading into it.
//
// Works on any mesh and needs no UVs (world space). Far away the layers fade to their mean colour, so there is no
// shimmer and no cost. Compatibility, Mobile and Forward+ show the same picture (see SHADERS_ALL_RENDERERS.md).
// The arrays: albedo RGB + height in A, normal RGB (OpenGL, +Y up) + roughness in A. Make them with TerrainLayerSet
// (ProceduralLayers for a start without downloads, tools/build_layer_arrays.py for the CC0 photo textures).

#include "terrain_layers.gdshaderinc"

uniform sampler2DArray albedo_array : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2DArray normal_array : filter_linear_mipmap_anisotropic, repeat_enable;
uniform int layer_count : hint_range(1, 12) = 12;
uniform float layer_tile[12];    // metres of ground per repeat of each layer
uniform vec3 layer_mean[12];     // mean colour of each layer as sRGB, the colour far away
uniform float layer_mean_rough[12];

group_uniforms rules;
uniform float rules_strength : hint_range(0.0, 1.0) = 1.0;      // 0 = only the control maps decide
uniform float alpine_from = 1250.0;     // m: meadow turns into short alpine turf
uniform float conifer_from = 900.0;     // m: broadleaf litter under forest turns into needle litter
uniform float limestone_from = 1000.0;  // m: steep rock above this is the pale cliff layer, below it the mossy rock
uniform float snow_line = 1900.0;       // m: snow lies above, on slopes that are not too steep
uniform float snow_fade = 120.0;        // m over which the snow line fades out
uniform float snow_noise = 80.0;        // m the snow line wanders with the noise
uniform vec2 rock_slope = vec2(34.0, 50.0);   // degrees: rock starts to show / is all rock
uniform vec2 scree_slope = vec2(24.0, 36.0);  // degrees: scree band under the rock
uniform float scree_from = 700.0;       // m: no scree below this height
uniform vec2 snow_slope = vec2(48.0, 62.0);   // degrees: snow slides off beyond this
uniform vec2 forest_band = vec2(250.0, 1500.0); // m: forest patches grow between these heights
uniform float forest_amount : hint_range(0.0, 1.0) = 0.45;   // 0 = no forest patches, 1 = forest everywhere in the band
uniform vec2 forest_max_slope = vec2(24.0, 34.0);     // degrees
uniform float moss_amount : hint_range(0.0, 1.0) = 0.5;
uniform float water_level = -10000.0;   // m: gravel on the shore and mud below this height (-10000 = off)
uniform float shore_width = 2.5;
uniform float height_noise = 60.0;      // m the height rules wander with the noise

group_uniforms control;
uniform sampler2D control_a : filter_linear_mipmap, repeat_disable;   // layers 0 to 3 in R, G, B, A
uniform sampler2D control_b : filter_linear_mipmap, repeat_disable;   // layers 4 to 7
uniform sampler2D control_c : filter_linear_mipmap, repeat_disable;   // layers 8 to 11
uniform vec4 control_rect = vec4(0.0, 0.0, 1000.0, 1000.0);           // x_min, z_min, x_max, z_max of the maps in world metres
uniform bool use_control = false;

group_uniforms look;
uniform float blend_depth : hint_range(0.0, 0.6) = 0.18;     // 0 = soft cross-fade, more = stones stand out of soil
uniform float normal_strength : hint_range(0.0, 2.0) = 1.0;
uniform float anti_tiling : hint_range(0.0, 1.0) = 1.0;
uniform float roughness_floor : hint_range(0.0, 1.0) = 0.6;  // scans of grass and moss come out glossy; ground is not
uniform float detail_far = 320.0;        // m: beyond this the layers are only their mean colour
uniform float macro_variation : hint_range(0.0, 0.6) = 0.22; // brightness patches of 60 m that break up flat colour
uniform float triplanar_from : hint_range(0.0, 1.0) = 0.45;  // slope (1 - up) from which the steep layers use three projections
uniform int debug_layer : hint_range(-1, 11) = -1;            // >= 0 shows only that layer (tests)

varying vec3 w_pos;
varying vec3 w_nrm;

void vertex() {
	w_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	w_nrm = normalize(mat3(MODEL_MATRIX) * NORMAL);
}

void fragment() {
	vec3 p = w_pos;
	vec3 n = normalize(w_nrm);
	vec3 p_dx = dFdx(p), p_dy = dFdy(p);
	float cam_d = length(p - CAMERA_POSITION_WORLD);
	float ang = degrees(acos(clamp(n.y, 0.0, 1.0)));

	float n_big = fbm(p.xz * 0.0045 + 3.1);   // patches of a few hundred metres
	float n_mid = fbm(p.xz * 0.019 + 11.7);   // tens of metres
	float n_fine = vnoise(p.xz * 0.35);       // the edge of a patch
	float hh = p.y + (n_big - 0.5) * height_noise;

	float w[12];
	for (int i = 0; i < 12; i++) {
		w[i] = 0.0;
	}

	// --- rules -----------------------------------------------------------------------------------
	float rock = smoothstep(rock_slope.x, rock_slope.y, ang + (n_mid - 0.5) * 9.0);
	float scree = smoothstep(scree_slope.x, scree_slope.y, ang + (n_mid - 0.5) * 7.0) * (1.0 - rock)
			* smoothstep(scree_from - 150.0, scree_from + 150.0, hh);
	float ground = max(1.0 - rock - scree, 0.0);
	float lime = smoothstep(limestone_from - 80.0, limestone_from + 80.0, hh);
	float alpine = smoothstep(alpine_from - 60.0, alpine_from + 60.0, hh);
	float conifer = smoothstep(conifer_from - 80.0, conifer_from + 80.0, hh);
	float band = smoothstep(forest_band.x - 60.0, forest_band.x + 60.0, hh) * (1.0 - smoothstep(forest_band.y - 100.0, forest_band.y + 100.0, hh));
	float patch = smoothstep(1.0 - forest_amount - 0.1, 1.0 - forest_amount + 0.1, n_big * 0.7 + n_mid * 0.3 + (n_fine - 0.5) * 0.12) * float(forest_amount > 0.0);
	float forest = patch * band * (1.0 - smoothstep(forest_max_slope.x, forest_max_slope.y, ang));
	float damp = smoothstep(0.52, 0.72, fbm(p.xz * 0.045 + 29.0)) * moss_amount;
	float moss = clamp(damp * (rock * 0.55 + scree * 0.35 + ground * 0.12), 0.0, 0.7);
	float shore = 1.0 - smoothstep(0.0, shore_width, abs(p.y - water_level));
	float below = 1.0 - smoothstep(-0.3, 0.3, p.y - water_level);
	float snow = smoothstep(snow_line - snow_fade, snow_line + snow_fade * 0.2, hh + (n_mid - 0.5) * snow_noise)
			* (1.0 - smoothstep(snow_slope.x, snow_slope.y, ang));

	float g_open = ground * (1.0 - forest);
	w[0] = g_open * (1.0 - alpine);
	w[9] = g_open * alpine;
	w[1] = ground * forest * (1.0 - conifer);
	w[10] = ground * forest * conifer;
	w[4] = rock * (1.0 - lime);
	w[8] = rock * lime;
	w[5] = scree;
	// moss, gravel and mud take their share from what is already there
	float take = moss;
	for (int i = 0; i < 12; i++) {
		w[i] *= 1.0 - take;
	}
	w[11] = take;
	float gravel = shore * (1.0 - below);
	float mud = below;
	for (int i = 0; i < 12; i++) {
		w[i] *= 1.0 - max(gravel, mud) * float(water_level > -9999.0);
	}
	w[3] += gravel * float(water_level > -9999.0);
	w[2] += mud * float(water_level > -9999.0);
	for (int i = 0; i < 12; i++) {
		w[i] *= 1.0 - snow;
	}
	w[6] += snow;
	for (int i = 0; i < 12; i++) {
		w[i] *= rules_strength;
	}
	// no rules at all: lowest layer as the base
	w[0] += 1.0 - rules_strength;

	// --- painted control maps ------------------------------------------------------------------------
	if (use_control) {
		vec2 cuv = (p.xz - control_rect.xy) / (control_rect.zw - control_rect.xy);
		if (all(greaterThan(cuv, vec2(0.0))) && all(lessThan(cuv, vec2(1.0)))) {
			vec4 ca = texture(control_a, cuv), cb = texture(control_b, cuv), cc = texture(control_c, cuv);
			float total = clamp(dot(ca, vec4(1.0)) + dot(cb, vec4(1.0)) + dot(cc, vec4(1.0)), 0.0, 1.0);
			float norm = max(dot(ca, vec4(1.0)) + dot(cb, vec4(1.0)) + dot(cc, vec4(1.0)), 1.0);
			for (int i = 0; i < 12; i++) {
				w[i] *= 1.0 - total;
			}
			w[0] += ca.r / norm; w[1] += ca.g / norm; w[2] += ca.b / norm; w[3] += ca.a / norm;
			w[4] += cb.r / norm; w[5] += cb.g / norm; w[6] += cb.b / norm; w[7] += cb.a / norm;
			w[8] += cc.r / norm; w[9] += cc.g / norm; w[10] += cc.b / norm; w[11] += cc.a / norm;
		}
	}

	if (debug_layer >= 0) {
		for (int i = 0; i < 12; i++) {
			w[i] = float(i == debug_layer);
		}
	}
	float sum = 0.0;
	for (int i = 0; i < 12; i++) {
		if (i >= layer_count) {
			w[i] = 0.0;
		}
		sum += w[i];
	}
	for (int i = 0; i < 12; i++) {
		w[i] /= max(sum, 1e-4);
	}

	// --- taps ------------------------------------------------------------------------------------------
	float far = smoothstep(detail_far * 0.55, detail_far, cam_d);
	float steep = smoothstep(triplanar_from * 0.8, triplanar_from, 1.0 - n.y);
	vec3 tri = pow(abs(n), vec3(4.0));
	tri /= tri.x + tri.y + tri.z;
	vec2 dx2 = p_dx.xz, dy2 = p_dy.xz;

	// First pass: look the active layers up. Tangent space of a normal map to world space: u runs along +x (+z on
	// the side planes), the image's up is towards -z on the ground (-y on the side planes).
	float hgt[12];
	vec3 col[12];
	vec3 off[12];
	float rgh[12];
	float top = 0.0;
	bool detail = far < 1.0;
	bool sharpen = blend_depth > 0.005;
	for (int i = 0; i < 12; i++) {
		hgt[i] = 0.5;
		col[i] = vec3(0.0);
		off[i] = vec3(0.0);
		rgh[i] = layer_mean_rough[i];
		if (w[i] > 0.004) {
			float tile = layer_tile[i];
			float layer = float(i);
			bool cliff = steep > 0.0 && (i == 4 || i == 5 || i == 8);
			vec4 a = vec4(0.0, 0.0, 0.0, 0.5);
			vec4 t = vec4(0.5, 0.5, 1.0, layer_mean_rough[i]);
			if (detail) {
				a = planar_tap(albedo_array, p.xz, dx2, dy2, tile, layer, n_mid, anti_tiling, false);
				t = planar_tap(normal_array, p.xz, dx2, dy2, tile, layer, n_mid, anti_tiling, true);
				vec2 tn = t.rg * 2.0 - 1.0;
				off[i] = vec3(tn.x, 0.0, -tn.y);
				if (cliff) {
					vec4 ax = textureGrad(albedo_array, vec3(p.zy / tile, layer), p_dx.zy / tile, p_dy.zy / tile);
					vec4 az = textureGrad(albedo_array, vec3(p.xy / tile, layer), p_dx.xy / tile, p_dy.xy / tile);
					vec4 nx = textureGrad(normal_array, vec3(p.zy / tile, layer), p_dx.zy / tile, p_dy.zy / tile);
					vec4 nz = textureGrad(normal_array, vec3(p.xy / tile, layer), p_dx.xy / tile, p_dy.xy / tile);
					vec2 tx = nx.rg * 2.0 - 1.0, tz = nz.rg * 2.0 - 1.0;
					vec4 a3 = ax * tri.x + a * tri.y + az * tri.z;
					vec3 o3 = vec3(0.0, -tx.y, tx.x) * tri.x + off[i] * tri.y + vec3(tz.x, -tz.y, 0.0) * tri.z;
					float r3 = nx.a * tri.x + t.a * tri.y + nz.a * tri.z;
					a = mix(a, a3, steep);
					off[i] = mix(off[i], o3, steep);
					t.a = mix(t.a, r3, steep);
				}
			}
			col[i] = a.rgb;
			hgt[i] = a.a;
			rgh[i] = t.a;
			top = max(top, w[i] + a.a * blend_depth);
		}
	}
	// Height blend: a layer counts where its weight plus its height comes within blend_depth of the highest one.
	float tsum = 0.0;
	for (int i = 0; i < 12; i++) {
		if (w[i] > 0.004) {
			if (sharpen) {
				w[i] = max(w[i] + hgt[i] * blend_depth - top + blend_depth, 0.0);
			}
			tsum += w[i];
		} else {
			w[i] = 0.0;
		}
	}
	vec3 color = vec3(0.0);
	vec3 offset = vec3(0.0);
	float rough = 0.0;
	for (int i = 0; i < 12; i++) {
		if (w[i] > 0.0) {
			float wi = w[i] / max(tsum, 1e-4);
			color += mix(col[i], srgb_to_albedo(layer_mean[i]), far) * wi;
			rough += mix(rgh[i], layer_mean_rough[i], far) * wi;
			offset += off[i] * wi;
		}
	}
	// brightness patches, so that the far colour is not flat either
	float macro = 1.0 + (fbm(p.xz * 0.016 + 5.5) - 0.5) * macro_variation * 2.0;
	color *= noa_factor(macro);

	ALBEDO = color;
	ROUGHNESS = clamp(max(rough, roughness_floor), 0.04, 1.0);
	SPECULAR = 0.4;
	vec3 nw = normalize(n + (offset - n * dot(offset, n)) * normal_strength * (1.0 - far));
	NORMAL = normalize((VIEW_MATRIX * vec4(nw, 0.0)).xyz);
}
