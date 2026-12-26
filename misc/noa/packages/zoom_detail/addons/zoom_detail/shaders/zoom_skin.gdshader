// Zoom skin: soft colour -> polygonal skin lines with pores -> fine secondary furrows -> cell plates -> micro relief,
// from 1 m to about a micrometer. Own work (Noa additions). Surface meters come from the UV of the mesh (zoom_uv_scale_m).
//
// Bands (cell size / feature size):
//   0 tone            30 mm    soft, irregular variation of colour and a barely visible undulation   noise, cheap
//   1 skin lines      0.9 mm   irregular polygonal fields bounded by furrows of varying depth;       cellular, only while visible
//                              shallow pores where three furrows meet
//   2 fine furrows    0.3 mm   shallow secondary furrows in other directions                          cellular, only while visible
//   3 cell plates     24 um    flat plates with thin, low edges, each tilted a little                 cellular, only while visible
//   4 micro           3 um     lipid film and flakes, two octaves of gradient noise                   noise, only while visible
// A hair that leaves a pore, or the outline of a plate edge, is geometry, not shading: see the README.
shader_type spatial;

#include "zoom_common.gdshaderinc"

// Parameter names follow SkinMaterial of the material_types module where they mean the same (albedo, roughness, specular,
// sss_strength, normal_strength), so that this kit can later sit on top of it.
uniform vec4 albedo : source_color = vec4(0.80, 0.55, 0.45, 1.0);
uniform vec3 blood_color : source_color = vec3(0.78, 0.30, 0.28);
uniform vec3 pore_color : source_color = vec3(0.60, 0.36, 0.30);
uniform float tone_depth_m = 0.00006;
uniform float furrow_depth_m = 0.000012;
uniform float field_warp : hint_range(0.0, 0.5) = 0.3; // how much the borders of the fields wander
uniform float field_dome_m = 0.00006;
uniform float fine_furrow_depth_m = 0.000004;
uniform float pore_depth_m = 0.00002;
uniform float plate_height_m = 0.0000004;
uniform float micro_height_m = 0.0000002;
uniform float roughness : hint_range(0.0, 1.0, 0.01) = 0.40;
uniform float oily_sheen : hint_range(0.0, 1.0, 0.01) = 0.15;
uniform float specular : hint_range(0.0, 1.0, 0.01) = 0.45;
uniform float normal_strength : hint_range(0.0, 4.0, 0.01) = 1.0;
uniform float fold_strength : hint_range(0.0, 2.0) = 0.5;
uniform float sss_strength : hint_range(0.0, 1.0, 0.01) = 0.35;

const float T0 = 0.03;

void fragment() {
	ZoomHit hit = zoom_locate(SCREEN_UV, VERTEX, NORMAL, UV, PROJECTION_MATRIX, INV_PROJECTION_MATRIX, VIEWPORT_SIZE, T0);
	float f = hit.f;
	float amount = zoom_amount;
	float w0 = zoom_fine_weight(0.02, f) * amount;
	float w1 = zoom_fine_weight(4.0e-4, f) * zoom_near_weight(1.0e-3, hit.screen) * amount;
	float w2 = zoom_fine_weight(1.6e-4, f) * zoom_near_weight(4.0e-4, hit.screen) * amount;
	float w3 = zoom_fine_weight(1.0e-5, f) * zoom_near_weight(3.0e-5, hit.screen) * amount;
	float w4 = zoom_fine_weight(2.0e-6, f) * zoom_near_weight(3.0e-6, hit.screen) * amount;
	if ((zoom_band_mask & 1) == 0) { w0 = 0.0; }
	if ((zoom_band_mask & 2) == 0) { w1 = 0.0; }
	if ((zoom_band_mask & 4) == 0) { w2 = 0.0; }
	if ((zoom_band_mask & 8) == 0) { w3 = 0.0; }
	if ((zoom_band_mask & 16) == 0) { w4 = 0.0; }

	vec2 G = vec2(0.0);
	float redness = 0.0;
	float pore_dark = 0.0;
	float shade = 1.0;
	float rough_add = 0.0;
	float ao = 1.0;
	vec2 dbg_cell = vec2(0.0);
	float dbg_edge = 0.0;

	// Band 0: soft tone. Two octaves of gradient noise: no lines, no blocks.
	vec2 c0 = hit.cell;
	vec2 l0 = hit.local;
	vec2 ga0;
	float n0 = zoom_gnoise(c0, l0, 53u, ga0);
	vec2 c0b = c0 * 4.0 + floor(l0 * 4.0);
	vec2 gb0;
	float n0b = zoom_gnoise(c0b, fract(l0 * 4.0), 54u, gb0);
	float tone_fade = zoom_fine_weight(T0, f) * amount;
	redness = (n0 * 1.1 + n0b * 0.5) * tone_fade;
	shade *= 1.0 + 0.05 * (n0 + 0.5 * n0b) * tone_fade;
	G += w0 * tone_depth_m * (ga0 / T0 + 0.35 * gb0 * 4.0 / T0);

	// Band 1: skin lines. Irregular fields (cellular pattern stretched along x), furrows along the borders, pores at the
	// corners where three fields meet.
	vec2 c1 = c0;
	vec2 l1 = l0;
	zoom_refine(c1, l1, 32.0);
	if (w1 > 0.002) {
		float T1 = T0 / 32.0;
		vec2 gw;
		vec2 warp = field_warp * vec2(zoom_gnoise(c1, l1, 64u, gw), zoom_gnoise(c1, l1, 65u, gw));
		ZoomVor v = zoom_voronoi(c1, l1 + warp, 61u, 0.85, vec2(1.0, 1.2));
		vec2 gedge;
		float edge = zoom_border(v, gedge);
		vec2 gmod;
		vec2 cm = floor(c1 * 0.25); // a coarser lattice: four cells of this band
		float m = zoom_gnoise(cm, (c1 - cm * 4.0 + l1) * 0.25, 62u, gmod);
		float depth_mod = 0.25 + 0.75 * smoothstep(-0.35, 0.35, m);
		float wid = 0.45 + 0.25 * depth_mod;
		float s = smoothstep(0.0, wid, edge);
		float ds = (edge < wid) ? 6.0 * (edge / wid) * (1.0 - edge / wid) / wid : 0.0;
		// Where three furrows meet, the distance to the nearest border has a point; fade the furrows out there so that no
		// star is left, the pore dent takes over.
		float pvalid;
		vec2 pc = zoom_vertex(v, pvalid);
		float vfade = mix(1.0, smoothstep(0.08, 0.38, length(pc)), pvalid);
		float groove = (1.0 - s) * (1.0 - s) * vfade;
		// Furrows: wide, soft and shallow; the fields between them are slightly domed.
		G += w1 * furrow_depth_m * depth_mod * 2.0 * (1.0 - s) * ds * gedge * vfade / T1;
		// The dome is a paraboloid around each field's point: it is continuous over the borders, so the borders become
		// shallow valleys and nothing flips in the middle of a field.
		G += w1 * field_dome_m * smoothstep(0.0, 0.35, edge) * (-2.0 * v.p1 * v.st) / T1; // zero at the border: no kink
		ao *= 1.0 - w1 * 0.12 * depth_mod * groove;
		shade *= 1.0 - w1 * 0.02 * depth_mod * groove;
		redness += w1 * 0.3 * groove * depth_mod; // blood shows through the thin skin in the furrows
		// Pores: a round, shallow dent at the corner where three fields meet (Voronoi vertex).
		float pr = 0.13;
		vec2 gpr;
		// Smooth in space (a hashed choice per cell would cut a pore in two where the nearest field changes).
		float present = smoothstep(-0.15, 0.1, zoom_gnoise(c1, l1, 66u, gpr)) * pvalid;
		float e = exp(-dot(pc, pc) / (pr * pr)) * present;
		G += w1 * pore_depth_m * e * 2.0 * (-pc * v.st) / (pr * pr) / T1;
		pore_dark += w1 * e * 0.5;
		ao *= 1.0 - w1 * 0.25 * e;
		rough_add += w1 * 0.1 * e;
		dbg_cell = v.cell1;
		dbg_edge = edge;
	}

	// Band 2: fine secondary furrows, shallow, in other directions.
	vec2 c2 = c1;
	vec2 l2 = l1;
	zoom_refine(c2, l2, 3.0);
	if (w2 > 0.002) {
		float T2 = T0 / 96.0;
		vec2 gw2;
		vec2 warp2 = 0.25 * vec2(zoom_gnoise(c2, l2, 74u, gw2), zoom_gnoise(c2, l2, 75u, gw2));
		ZoomVor v2 = zoom_voronoi(c2, l2 + warp2, 71u, 0.9, vec2(1.2, 1.0));
		vec2 gedge2;
		float edge2 = zoom_border(v2, gedge2);
		float wid2 = 0.5;
		float s2 = smoothstep(0.0, wid2, edge2);
		float ds2 = (edge2 < wid2) ? 6.0 * (edge2 / wid2) * (1.0 - edge2 / wid2) / wid2 : 0.0;
		float present2 = 0.45 + 0.55 * smoothstep(-0.3, 0.3, zoom_gnoise(c2, l2, 72u, gw2));
		float pvalid2;
		vec2 pc2 = zoom_vertex(v2, pvalid2);
		float vfade2 = mix(1.0, smoothstep(0.08, 0.38, length(pc2)), pvalid2);
		G += w2 * fine_furrow_depth_m * present2 * 2.0 * (1.0 - s2) * ds2 * gedge2 * vfade2 / T2;
		ao *= 1.0 - w2 * 0.06 * present2 * (1.0 - s2) * (1.0 - s2) * vfade2;
	}

	// Band 3: cell plates. Flat, with thin, low borders, each plate tilted a little.
	vec2 c3 = c2;
	vec2 l3 = l2;
	zoom_refine(c3, l3, 13.0);
	if (w3 > 0.002) {
		float T3 = T0 / 1248.0;
		vec2 gw3;
		vec2 warp3 = 0.18 * vec2(zoom_gnoise(c3, l3, 85u, gw3), zoom_gnoise(c3, l3, 86u, gw3));
		ZoomVor v3 = zoom_voronoi(c3, l3 + warp3, 81u, 0.8, vec2(1.0, 1.0));
		vec2 gedge3;
		float edge3 = zoom_border(v3, gedge3);
		float wid3 = 0.2;
		float s3 = smoothstep(0.0, wid3, edge3);
		float ds3 = (edge3 < wid3) ? 6.0 * (edge3 / wid3) * (1.0 - edge3 / wid3) / wid3 : 0.0;
		vec2 tilt = (zoom_rand2(v3.cell1, 82u) - 0.5) * 0.5;
		G += w3 * plate_height_m * (2.0 * (1.0 - s3) * ds3 * gedge3 * 1.0) / T3 + w3 * tilt * 0.03;
		float pg = (1.0 - s3) * (1.0 - s3);
		ao *= 1.0 - w3 * 0.1 * pg;
		redness += w3 * (zoom_rand(v3.cell1, 83u) - 0.5) * 0.25;
		shade *= 1.0 + w3 * 0.03 * (zoom_rand(v3.cell1, 84u) - 0.5);
	}

	// Band 4: micro relief.
	vec2 c4 = c3;
	vec2 l4 = l3;
	zoom_refine(c4, l4, 10.0);
	if (w4 > 0.002) {
		float T4 = T0 / 12480.0;
		vec2 ga;
		float a = zoom_gnoise(c4, l4, 91u, ga);
		vec2 gb3;
		vec2 q2 = l4 * 2.0 + vec2(0.37, 0.61);
		float b = zoom_gnoise(c4 * 2.0 + floor(q2), fract(q2), 92u, gb3);
		vec2 q3 = l4 * 3.0 + vec2(0.21, 0.73);
		vec2 gc3;
		float c = zoom_gnoise(c4 * 3.0 + floor(q3), fract(q3), 93u, gc3);
		G += w4 * micro_height_m * (ga + gb3 * 2.0 * 0.5 + gc3 * 3.0 * 0.3) / T4;
		shade *= 1.0 + w4 * 0.04 * a + w4 * 0.02 * b + w4 * 0.015 * c;
		rough_add += w4 * 0.1 * b;
	}

	float var_unresolved = fold_strength * ((1.0 - w0) * 0.02 + (1.0 - w1) * 0.05 + (1.0 - w2) * 0.025 + (1.0 - w3) * 0.012 + (1.0 - w4) * 0.006) * amount;

	vec3 nrm = normalize(NORMAL);
	vec3 es = normalize(TANGENT - nrm * dot(nrm, TANGENT));
	vec3 et = cross(nrm, es) * zoom_t_sign;
	NORMAL = normalize(nrm - normal_strength * (G.x * es + G.y * et));

	vec3 col = mix(albedo.rgb, blood_color, clamp(0.5 + redness * 0.5, 0.0, 1.0) * 0.4);
	col = mix(col, pore_color, clamp(pore_dark, 0.0, 1.0));
	ALBEDO = col * shade;
	AO = ao;
	AO_LIGHT_AFFECT = 0.5;
	CLEARCOAT = oily_sheen;
	CLEARCOAT_ROUGHNESS = 0.3;
	// Light that scatters through the thin skin at furrow edges and plate borders.
	BACKLIGHT = vec3(0.35, 0.12, 0.08) * sss_strength * smoothstep(4.0e-5, 4.0e-4, f);
	ROUGHNESS = zoom_fold_roughness(clamp(roughness + rough_add, 0.05, 1.0), var_unresolved);
	SPECULAR = specular;
	// Screen-space scattering blurs over a fixed number of pixels, so it is faded out once a pixel is much smaller
	// than the scattering distance of skin (about a millimeter). Left on it would smear the fine detail.
	SSS_STRENGTH = sss_strength * smoothstep(4.0e-5, 4.0e-4, f);
	if (zoom_debug != 0) {
		ALBEDO = vec3(0.0);
		SPECULAR = 0.0;
		AO = 1.0;
		SSS_STRENGTH = 0.0;
		if (zoom_debug == 1) {
			EMISSION = vec3(w0 + w1, w2, w3 + w4);
		} else if (zoom_debug == 7) {
			EMISSION = vec3(0.5 + 0.5 * clamp(G.x * 4.0, -1.0, 1.0), 0.5 + 0.5 * clamp(G.y * 4.0, -1.0, 1.0), 0.5);
		} else if (zoom_debug == 6) {
			EMISSION = vec3(l3, fract(c3.x * 0.01));
		} else if (zoom_debug == 5) {
			EMISSION = vec3(zoom_rand(dbg_cell, 1u), zoom_rand(dbg_cell, 2u), clamp(dbg_edge * 3.0, 0.0, 1.0));
		} else if (zoom_debug == 3) {
			EMISSION = vec3(hit.plane ? 1.0 : 0.0, hit.anchored ? 1.0 : 0.0, 0.0);
		}
	}
}
