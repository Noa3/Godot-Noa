// Zoom skin: creases -> fine line network -> pores with hair roots -> cell plates -> micro roughness, from 1 m to about a micrometer.
// Own work (Noa additions). Surface meters come from the UV of the mesh (zoom_uv_scale_m).
//
// Bands (cell size / feature size):
//   0 creases         3 cm      expression lines along the contours of a smooth noise          noise, cheap, always evaluated
//   1 line network    1.5 mm    two families of fine furrows crossing in rhombi               analytic, only while visible
//   2 pores           0.3 mm    one pore per cell with some probability, dark hair root        hashed, only while visible
//   3 cell plates     30 um     flat plates with raised, flaking edges (cellular pattern)      hashed, only while visible
//   4 micro           3 um      lipid film and flakes, two octaves of value noise              hashed, only while visible
// A hair that leaves a pore, or the silhouette of a plate edge, is geometry, not shading: see the README.
shader_type spatial;

#include "zoom_common.gdshaderinc"

uniform vec3 skin_color : source_color = vec3(0.80, 0.55, 0.45);
uniform vec3 blood_color : source_color = vec3(0.78, 0.30, 0.28);
uniform vec3 pore_color : source_color = vec3(0.42, 0.24, 0.20);
uniform float crease_depth_m = 0.0001;
uniform float furrow_depth_m = 0.00005;
uniform float pore_depth_m = 0.00009;
uniform float plate_height_m = 0.0000015;
uniform float micro_height_m = 0.0000004;
uniform float base_roughness : hint_range(0.0, 1.0) = 0.46;
uniform float fold_strength : hint_range(0.0, 2.0) = 0.5;
uniform float subsurface : hint_range(0.0, 1.0) = 0.35;

const float PI2 = 6.28318530718;
const float T0 = 0.03;

void fragment() {
	ZoomHit hit = zoom_locate(SCREEN_UV, VERTEX, NORMAL, UV, PROJECTION_MATRIX, INV_PROJECTION_MATRIX, VIEWPORT_SIZE, T0);
	float f = hit.f;
	float amount = zoom_amount;
	float w0 = zoom_fine_weight(0.02, f) * amount;
	float w1 = zoom_fine_weight(1.0e-3, f) * zoom_near_weight(1.0e-3, hit.screen) * amount;
	float w2 = zoom_fine_weight(1.5e-4, f) * zoom_near_weight(1.5e-4, hit.screen) * amount;
	float w3 = zoom_fine_weight(3.0e-5, f) * zoom_near_weight(3.0e-5, hit.screen) * amount;
	float w4 = zoom_fine_weight(3.0e-6, f) * zoom_near_weight(3.0e-6, hit.screen) * amount;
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

	// Band 0: creases and blotches. Creases are three lines per cell along s, bent by a smooth noise and only present where a
	// second noise is high, like the lines on a forehead.
	vec2 c0 = hit.cell;
	vec2 l0 = hit.local;
	vec2 gb;
	float blotch = zoom_vnoise(c0, l0, 53u, gb);
	redness = (blotch - 0.5) * 2.0 * zoom_fine_weight(T0, f) * amount;
	if (w0 > 0.002) {
		vec2 gn;
		float n = zoom_vnoise(c0, l0, 51u, gn);
		vec2 gm0;
		float present0 = zoom_vnoise(c0, l0, 52u, gm0);
		float phase = l0.y * 3.0 + 1.1 * n;
		vec2 gphase = vec2(1.1 * gn.x, 3.0 + 1.1 * gn.y);
		float sa = sin(PI * phase);
		float groove = exp(-30.0 * sa * sa) * smoothstep(0.35, 0.65, present0);
		G += w0 * crease_depth_m * groove * 30.0 * PI * sin(2.0 * PI * phase) * gphase / T0;
		ao *= 1.0 - w0 * 0.35 * groove;
		shade *= 1.0 - w0 * 0.1 * groove;
	}

	// Band 1: fine line network (two families at +-45 degrees, whole-number directions keep it continuous).
	vec2 c1 = c0;
	vec2 l1 = l0;
	zoom_refine(c1, l1, 20.0);
	if (w1 > 0.002) {
		vec2 gm;
		float m = zoom_vnoise(c1, l1, 61u, gm);
		float depth_mod = 0.35 + 0.65 * m;
		float va = l1.x + l1.y;
		float vb = l1.x - l1.y;
		float sa = sin(PI * va);
		float sb = sin(PI * vb);
		float ga = exp(-14.0 * sa * sa);
		float gb2 = exp(-14.0 * sb * sb);
		vec2 dga = ga * (-14.0 * PI * sin(2.0 * PI * va)) * vec2(1.0, 1.0);
		vec2 dgb = gb2 * (-14.0 * PI * sin(2.0 * PI * vb)) * vec2(1.0, -1.0);
		float T1 = T0 / 20.0;
		G += w1 * (-furrow_depth_m * depth_mod) * (dga + dgb) / T1;
		ao *= 1.0 - w1 * 0.3 * depth_mod * max(ga, gb2);
	}

	// Band 2: pores. One candidate per cell, 3 x 3 cells searched.
	vec2 c2 = c1;
	vec2 l2 = l1;
	zoom_refine(c2, l2, 5.0);
	if (w2 > 0.002) {
		float T2 = T0 / 100.0;
		for (int j = -1; j <= 1; j++) {
			for (int i = -1; i <= 1; i++) {
				vec2 nb = vec2(float(i), float(j));
				vec2 cc = c2 + nb;
				float present = step(0.45, zoom_rand(cc, 71u));
				vec2 ctr = nb + 0.2 + 0.6 * zoom_rand2(cc, 72u);
				float rad = 0.16 + 0.12 * zoom_rand(cc, 73u);
				vec2 d = l2 - ctr;
				float q = dot(d, d) / (rad * rad);
				float e = exp(-q) * present;
				G += w2 * pore_depth_m * e * 2.0 * d / (rad * rad) / T2;
				pore_dark += w2 * e;
				float hair = step(0.4, zoom_rand(cc, 74u)) * present;
				float core = exp(-dot(d, d) / (0.05 * 0.05)) * hair;
				pore_dark += w2 * 0.8 * core;
				ao *= 1.0 - w2 * 0.4 * e;
				rough_add += w2 * 0.3 * e;
			}
		}
	}

	// Band 3: cell plates (cellular pattern, flat plates with raised edges and a random tilt each).
	vec2 c3 = c2;
	vec2 l3 = l2;
	zoom_refine(c3, l3, 10.0);
	if (w3 > 0.002) {
		float T3 = T0 / 1000.0;
		float f1 = 8.0;
		float f2 = 8.0;
		vec2 p1 = vec2(0.0);
		vec2 p2 = vec2(0.0);
		vec2 cell1 = vec2(0.0);
		for (int j = -1; j <= 1; j++) {
			for (int i = -1; i <= 1; i++) {
				vec2 nb = vec2(float(i), float(j));
				vec2 ctr = nb + 0.1 + 0.8 * zoom_rand2(c3 + nb, 81u);
				vec2 d = l3 - ctr;
				float dd = dot(d, d);
				if (dd < f1) {
					f2 = f1; p2 = p1;
					f1 = dd; p1 = d; cell1 = c3 + nb;
				} else if (dd < f2) {
					f2 = dd; p2 = d;
				}
			}
		}
		float d1 = sqrt(f1);
		float d2 = sqrt(f2);
		float edge = d2 - d1;
		dbg_cell = cell1;
		dbg_edge = edge;
		float s = smoothstep(0.0, 0.3, edge);
		float ds = (edge < 0.3) ? 6.0 * (edge / 0.3) * (1.0 - edge / 0.3) / 0.3 : 0.0;
		vec2 gedge = p2 / max(d2, 1.0e-4) * -1.0 + p1 / max(d1, 1.0e-4); // gradient of d2 - d1 wrt the pixel position
		vec2 tilt = (zoom_rand2(cell1, 82u) - 0.5) * 0.35;
		G += w3 * (plate_height_m * ds * gedge + plate_height_m * tilt) / T3;
		shade *= 1.0 - w3 * 0.12 * (1.0 - s);
		redness += w3 * (zoom_rand(cell1, 83u) - 0.5) * 0.4;
		rough_add -= w3 * 0.05 * s;
		ao *= 1.0 - w3 * 0.25 * (1.0 - s);
	}

	// Band 4: micro roughness.
	vec2 c4 = c3;
	vec2 l4 = l3;
	zoom_refine(c4, l4, 10.0);
	if (w4 > 0.002) {
		float T4 = T0 / 10000.0;
		vec2 ga;
		float a = zoom_gnoise(c4, l4, 91u, ga);
		vec2 gb3;
		float b = zoom_gnoise(c4 * 2.0 + floor(l4 * 2.0), fract(l4 * 2.0), 92u, gb3);
		G += w4 * micro_height_m * (ga + gb3 * 2.0 * 0.5) / T4;
		shade *= 1.0 + w4 * 0.12 * a + w4 * 0.06 * b;
		rough_add += w4 * 0.2 * b;
	}

	float var_unresolved = fold_strength * ((1.0 - w0) * 0.04 + (1.0 - w1) * 0.03 + (1.0 - w2) * 0.05 + (1.0 - w3) * 0.015 + (1.0 - w4) * 0.01) * amount;

	vec3 nrm = normalize(NORMAL);
	vec3 es = normalize(TANGENT - nrm * dot(nrm, TANGENT));
	vec3 et = cross(nrm, es) * zoom_t_sign;
	NORMAL = normalize(nrm - G.x * es - G.y * et);

	vec3 col = mix(skin_color, blood_color, clamp(0.5 + redness * 0.5, 0.0, 1.0) * 0.45);
	col = mix(col, pore_color, clamp(pore_dark, 0.0, 1.0));
	ALBEDO = col * shade;
	AO = ao;
	AO_LIGHT_AFFECT = 0.5;
	ROUGHNESS = zoom_fold_roughness(clamp(base_roughness + rough_add, 0.05, 1.0), var_unresolved);
	SPECULAR = 0.45;
	// Screen-space scattering blurs over a fixed number of pixels, so it is faded out once a pixel is much smaller
	// than the scattering distance of skin (about a millimeter). Left on it would smear the fine detail.
	SSS_STRENGTH = subsurface * smoothstep(4.0e-5, 4.0e-4, f);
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
