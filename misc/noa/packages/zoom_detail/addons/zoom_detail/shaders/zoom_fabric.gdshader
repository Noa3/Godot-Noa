// Zoom fabric: plain weave -> two-ply twist -> single fibres -> fibre surface, from 1 m down to about a micrometer.
// Own work (Noa additions). Surface meters come from the UV of the mesh (zoom_uv_scale_m).
//
// Bands (cell size / feature size):
//   0 weave           2 mm repeat, yarns 1 mm wide, round-backed, twill or plain      analytic, always evaluated
//   1 ply twist       0.25 mm, helical ridges of a two-ply yarn                        analytic, always evaluated
//   2 fibres          12.5 um pitch, single fibres with random height, gaps, tint      hashed, only while visible
//   3 fibre surface   3 um, cuticle scales along the fibre and striations across it   hashed, only while visible
shader_type spatial;
render_mode cull_disabled;

#include "zoom_common.gdshaderinc"

uniform vec3 warp_color : source_color = vec3(0.50, 0.11, 0.10);
uniform vec3 weft_color : source_color = vec3(0.42, 0.09, 0.10);
uniform float yarn_variation : hint_range(0.0, 0.5) = 0.18;
uniform int weave : hint_enum("Plain", "Twill 2/2") = 1;
uniform float yarn_height_m = 0.00011;    // crimp: how far a yarn rises over and dips under
uniform float yarn_radius_m = 0.00018;   // height of the round crown of a yarn's cross-section
uniform float yarn_width : hint_range(0.5, 0.98) = 0.86; // yarn width in yarn pitches; the rest is the gap between neighbors
uniform float ply_height_m = 0.000007;
uniform float fibre_height_m = 0.0000011;
uniform float streak_height_m = 0.000004; // fibre bundles along the ply ridges
uniform float fibre_variation : hint_range(0.0, 1.0) = 0.35;
uniform float scale_height_m = 0.00000008;
uniform float striation_height_m = 0.0000002;
uniform float roughness : hint_range(0.0, 1.0, 0.01) = 0.62;
uniform float sheen : hint_range(0.0, 1.0) = 0.35;
uniform float fold_strength : hint_range(0.0, 2.0) = 0.5;

const float PI2 = 6.28318530718;
const float T0 = 0.002;   // band 0 cell: 2 x 2 yarns
const float P0 = 0.001;   // yarn pitch
const float T1 = 0.00025; // twist pitch along a yarn
const float FIB = 40.0;   // fibres per ply ridge
const float TW = 3.0;     // slant of the ply ridges (whole number so the pattern stays continuous)

// Irregular wander along a yarn: two octaves of smooth noise on integer lattices (the yarn pitch and a quarter of it),
// centered on zero. [along_idx] is the yarn pitch cell along the yarn, [yarn] the yarn's own index.
float zoom_ynoise(float along_idx, float yarn, float u_along, uint salt, float a1, float a2) {
	vec2 g;
	float n1 = zoom_vnoise(vec2(mod(along_idx, 4096.0), mod(yarn, 4096.0)), vec2(u_along, 0.0), salt, g);
	float q = u_along * 4.0;
	float fq = floor(q);
	float n2 = zoom_vnoise(vec2(mod(along_idx, 4096.0) * 4.0 + fq, mod(yarn, 4096.0)), vec2(q - fq, 0.0), salt + 100u, g);
	return a1 * (n1 - 0.5) * 2.0 + a2 * (n2 - 0.5) * 2.0;
}

void fragment() {
	float ndv0 = dot(normalize(NORMAL), -normalize(VERTEX));
	ZoomHit hit = zoom_locate(SCREEN_UV, VERTEX, NORMAL, UV, PROJECTION_MATRIX, INV_PROJECTION_MATRIX, VIEWPORT_SIZE, T0);
	float f = hit.f;
	float amount = zoom_amount;
	float w0 = zoom_fine_weight(8.0e-4, f) * amount; // the yarn pitch is 1 mm: fade before it gets close to 4 pixels
	float w1 = zoom_fine_weight(4.0e-4, f) * amount;
	float w2 = zoom_fine_weight(8.0e-6, f) * zoom_near_weight(8.0e-6, hit.screen) * amount;
	float w3 = zoom_fine_weight(2.6e-6, f) * zoom_near_weight(2.6e-6, hit.screen) * amount;
	// Between the ply ridges and single fibres: bundles of a few fibres, 20 to 40 um wide, running along the ridge.
	float ws = zoom_fine_weight(4.0e-5, f) * zoom_near_weight(4.0e-5, hit.screen) * amount;
	if ((zoom_band_mask & 16) == 0) { ws = 0.0; }
	if ((zoom_band_mask & 1) == 0) { w0 = 0.0; }
	if ((zoom_band_mask & 2) == 0) { w1 = 0.0; }
	if ((zoom_band_mask & 4) == 0) { w2 = 0.0; }
	if ((zoom_band_mask & 8) == 0) { w3 = 0.0; }

	// Band 0: weave. Cell of 2 x 2 yarns; the yarn on top alternates like a checkerboard. A yarn is a round-backed ridge
	// (elliptic cross-section) that rises over the crossing and dips under the next one; between neighbors is a gap.
	vec2 y2 = hit.local * 2.0;
	vec2 yc = floor(y2);
	vec2 u = y2 - yc;
	vec2 yi = hit.cell * 2.0 + yc;
	float A = yarn_height_m;
	float R = yarn_radius_m;
	// Over/under wave of the yarns. With period P (2 plain, 4 twill) a warp yarn is over for P/2 weft yarns, then under.
	// m = (column - row) mod P is exact because the indices stay below 2^24.
	float P = weave == 0 ? 2.0 : 4.0;
	float m = mod(yi.x - yi.y, P);
	float cw = (P * 0.5 - 1.0) * 0.5 - 0.5;
	float kw = 2.0 * PI / P;
	float xw = kw * ((m - u.y) - cw) + 0.5 * PI;
	float xf = kw * ((m + u.x) - 0.25 * P) + 0.5 * PI;
	float tw = tanh(1.6 * sin(xw)); // flat on the floats, smooth where a yarn dives under the next one
	float tf = tanh(1.6 * sin(xf));
	float sw = tw;
	float sf = tf;
	float dsw = 1.6 * cos(xw) * (1.0 - tw * tw);
	float dsf = 1.6 * cos(xf) * (1.0 - tf * tf);
	float sgn = sw >= 0.0 ? 1.0 : -1.0;
	float hwid = 0.5 * yarn_width;
	// The width of a yarn wanders a little along its length, so that its edges are not cut straight.
	vec2 hw2 = hwid * vec2(mix(0.62, 1.0, smoothstep(-0.9, 0.9, sw)), mix(0.62, 1.0, smoothstep(-0.9, 0.9, -sf))) // the yarn narrows where it dives: round ends
			* (1.0 + vec2(zoom_ynoise(yi.y, yi.x, u.y, 61u, 0.08, 0.05), zoom_ynoise(yi.x, yi.y + 5000.0, u.x, 62u, 0.08, 0.05)));
	vec2 tt = (u - 0.5) / hw2; // -1 .. 1 across each yarn, beyond that is the gap
	vec2 q = sqrt(max(1.0 - tt * tt, vec2(0.0)) + 0.02);
	vec2 prof = q - sqrt(0.02);
	vec2 dprof = -tt / q * step(abs(tt), vec2(1.0));
	// A yarn flattens and sinks where it dives under the next one: its crown is lower there, so its end is round, not cut.
	float dive_w = 0.35 + 0.65 * smoothstep(-0.8, 0.8, sw);
	float dive_f = 0.35 + 0.65 * smoothstep(-0.8, 0.8, -sf);
	float hw = R * prof.x * dive_w + A * sw;    // warp yarn, runs along t
	float hf = R * prof.y * dive_f - A * sf;    // weft yarn, runs along s
	vec2 gw = vec2(R * dprof.x / (hw2.x * P0), -A * dsw * -kw / P0);
	vec2 gf = vec2(-A * dsf * kw / P0, R * dprof.y / (hw2.y * P0));
	float wA = 1.0 / (1.0 + exp(-(hw - hf) / 7.0e-5));
	float contact = smoothstep(0.0, 2.0e-4, abs(hw - hf)); // 0 where the two yarns meet in height
	float height = mix(hf, hw, wA);
	vec2 g0 = mix(gf, gw, wA);
	g0 = g0 / max(1.0, length(g0) / 2.5); // the sides of a yarn are steep, not vertical
	bool warp_top = wA > 0.5;
	vec2 edge_t = smoothstep(vec2(0.8), vec2(1.05), abs(tt));
	float gap = edge_t.x * edge_t.y; // no yarn at all here: the hole between four yarns
	float side = warp_top ? edge_t.x : edge_t.y; // the top yarn's own edge: darker where it falls away
	// Fibres that fray across the edge of the top yarn, each stretch a different length. Smooth along the yarn (no blocks).
	{
		vec2 c8 = hit.cell;
		vec2 l8 = hit.local;
		zoom_refine(c8, l8, 16.0);
		float along8 = warp_top ? l8.y : l8.x;
		float cell8 = mod(warp_top ? c8.y : c8.x, 262144.0);
		float yid = warp_top ? yi.x : yi.y;
		float tac = warp_top ? tt.x : tt.y;
		float at = abs(tac);
		float sd = tac < 0.0 ? 0.0 : 1.0;
		vec2 gn;
		vec2 key = vec2(cell8, mod(yid, 4096.0) * 2.0 + sd + (warp_top ? 0.0 : 8192.0));
		float n1 = zoom_vnoise(key, vec2(along8, 0.0), 51u, gn);
		float n2 = zoom_vnoise(vec2(cell8 * 4.0 + floor(along8 * 4.0), key.y), vec2(fract(along8 * 4.0), 0.0), 53u, gn);
		float press = smoothstep(0.38, 0.62, 0.65 * n1 + 0.35 * n2);
		float ext = 1.0 + 0.3 * n2;
		float hx = clamp((at - 0.88) / (ext - 0.88), 0.0, 1.0);
		float fall = 1.0 - hx * hx * (3.0 - 2.0 * hx);
		float dfall = -6.0 * hx * (1.0 - hx) / (ext - 0.88);
		float side_w = smoothstep(0.7, 0.9, at);
		height += 0.2 * R * fall * press * side_w;
		float dh = 0.2 * R * dfall * press * side_w * sign(tac) / ((warp_top ? hw2.x : hw2.y) * P0);
		g0 += warp_top ? vec2(dh, 0.0) : vec2(0.0, dh);
	}

	// Band 1: ply twist on the yarn that is on top.
	vec2 c1 = hit.cell;
	vec2 l1 = hit.local;
	zoom_refine(c1, l1, 8.0);
	float along = warp_top ? l1.y : l1.x;
	float across = warp_top ? u.x : u.y;
	float c1a = mod(warp_top ? c1.y : c1.x, 262144.0); // 40 x this stays exact in 32 bits
	float yarn_id = warp_top ? yi.x : yi.y;
	vec2 gwob;
	float wobble = 0.1 * sin(PI2 * along + 1.7 * yarn_id)
			+ 0.1 * (zoom_vnoise(vec2(mod(c1a, 4096.0), mod(yarn_id, 4096.0) * 2.0 + (warp_top ? 0.0 : 1.0)), vec2(along, 0.0), 63u, gwob) - 0.5);
	float sc = along + TW * across + wobble;
	vec2 gsc = warp_top ? vec2(TW / P0, 1.0 / T1) : vec2(1.0 / T1, TW / P0);
	float ply_phase = PI2 * sc;
	float crown = warp_top ? prof.x : prof.y;
	vec2 g1 = -ply_height_m * (0.25 + crown) * PI2 * sin(ply_phase) * gsc;

	vec2 gfib = vec2(0.0);
	float tint = 1.0;
	float ao = 1.0;
	float edge_dark = 1.0;
	float tint_yarn = 1.0 + yarn_variation * (zoom_rand(vec2(yarn_id, warp_top ? 1.0 : 2.0), 11u) - 0.5) * 2.0;

	// Fibre bundles: streaks along the ridge. They carry the look of fibre direction (normal, roughness, tint) from about
	// 15 um per pixel down to where single fibres take over.
	float streak = 0.0;
	if (ws > 0.002) {
		const float SB = 8.0; // bundles per ply ridge
		float xs = sc * SB + 0.25 * sin(PI2 * (1.0 * along + 0.7 * yarn_id));
		float is = floor(xs);
		vec2 gs;
		float ykey = mod(yarn_id, 4096.0) * 2.0 + (warp_top ? 0.0 : 1.0);
		float ns = zoom_vnoise(vec2(is + SB * c1a, ykey), vec2(xs - is, 0.0), 91u, gs);
		float ns2 = zoom_vnoise(vec2(floor(xs * 3.0) + 3.0 * SB * c1a, ykey), vec2(fract(xs * 3.0), 0.0), 92u, gs);
		streak = 0.6 * (ns - 0.5) + 0.4 * (ns2 - 0.5);
		// the slope of the streak profile (numerically, the lattice is cheap)
		float e = 0.03;
		float xs2 = xs + e;
		float is2 = floor(xs2);
		float nsb = zoom_vnoise(vec2(is2 + SB * c1a, ykey), vec2(xs2 - is2, 0.0), 91u, gs);
		float nsb2 = zoom_vnoise(vec2(floor(xs2 * 3.0) + 3.0 * SB * c1a, ykey), vec2(fract(xs2 * 3.0), 0.0), 92u, gs);
		float dstreak = (0.6 * (nsb - ns) + 0.4 * (nsb2 - ns2)) / e;
		gfib += ws * streak_height_m * 2.0 * dstreak * SB * gsc;
		height += ws * streak_height_m * streak;
	}

	// Bands 2 and 3 are hashed, so they only run while a pixel is small enough to resolve a fibre.
	if (w2 > 0.002) {
		float x2 = sc * FIB;
		float yk = yarn_id * 2.0 + (warp_top ? 0.0 : 1.0);
		float i0 = floor(x2);
		// Fibres differ in width: the borders between them are jittered.
		float a0 = i0 + 0.7 * (zoom_rand(vec2(i0 + FIB * c1a, yk), 20u) - 0.5);
		float fi = x2 < a0 ? i0 - 1.0 : i0;
		float afi = fi + 0.7 * (zoom_rand(vec2(fi + FIB * c1a, yk), 20u) - 0.5);
		float afn = fi + 1.0 + 0.7 * (zoom_rand(vec2(fi + 1.0 + FIB * c1a, yk), 20u) - 0.5);
		float fw = afn - afi;
		float lf = (x2 - afi) / fw;
		vec2 fid = vec2(fi + FIB * c1a, yarn_id * 2.0 + (warp_top ? 0.0 : 1.0));
		float r1 = zoom_rand(fid, 21u);
		float r2 = zoom_rand(fid, 22u);
		float r3 = zoom_rand(fid, 23u);
		float seg = floor(across * 6.0 + r3 * 6.0);
		float present = step(0.05, r2) * step(0.12, zoom_rand(vec2(fid.x, seg + 31.0 * fid.y), 24u));
		float tx = 2.0 * lf - 1.0;
		float on_top = step(0.88, r3); // a few fibres lie on top of their neighbors
		float fh = fibre_height_m * (0.35 + 1.3 * r1 * r1 + 1.8 * on_top) * present;
		float hf2 = fh * (1.0 - tx * tx);
		vec2 g2 = (-4.0 * fh * tx) * FIB * gsc / fw;
		float fiber_tint = 1.0 + fibre_variation * (r3 - 0.5) * 2.0;
		float gap = (1.0 - present);
		// A second family of fibres lies across the first (loose, fuzzy fibres of a real yarn).
		float sc2 = along - 2.0 * across + 0.05 * sin(PI2 * (2.0 * across) + 1.3 * yarn_id);
		float x2b = sc2 * 28.0;
		float fib2 = floor(x2b);
		float lb = x2b - fib2;
		vec2 fid2 = vec2(fib2 + 28.0 * c1a, yarn_id * 2.0 + (warp_top ? 0.0 : 1.0) + 7919.0);
		float q1b = zoom_rand(fid2, 41u);
		float q2b = zoom_rand(fid2, 42u);
		float segb = floor(across * 5.0 + q1b * 5.0); // each of these fibres ends after a part of the yarn width
		float present_b = step(0.7, q2b) * step(0.45, zoom_rand(vec2(fid2.x, segb + 17.0 * fid2.y), 43u));
		float fhb = fibre_height_m * (0.5 + 0.9 * q1b) * present_b;
		float tb = 2.0 * lb - 1.0;
		float hb = fhb * (1.0 - tb * tb) + fibre_height_m * (q1b - 0.4);
		vec2 gscb = warp_top ? vec2(-2.0 / P0, 1.0 / T1) : vec2(1.0 / T1, -2.0 / P0);
		vec2 gb = (-4.0 * fhb * tb) * 28.0 * gscb;
		float wb = present_b / (1.0 + exp(-(hb - hf2 - 0.3 * fibre_height_m) / 4.0e-7));
		hf2 = mix(hf2, hb, wb);
		g2 = mix(g2, gb, wb);
		fiber_tint = mix(fiber_tint, 1.0 + fibre_variation * (q1b - 0.5) * 2.0, wb);
		gap = gap * (1.0 - wb);
		tint = mix(1.0, mix(fiber_tint, 0.7, gap), w2);
		ao = 1.0 - w2 * (0.3 * pow(abs(mix(tx, tb, wb)), 4.0) + 0.2 * gap);
		gfib += g2 * w2;
		height += hf2 * w2;
		if (w3 > 0.002) {
			// Band 3: cuticle scales along the fibre (a saw tooth) and striations across it.
			vec2 dir = warp_top ? normalize(vec2(P0, -TW * T1)) : normalize(vec2(-TW * T1, P0));
			float al = across * 600.0 + r1 * 3.0;
			float saw = fract(al);
			float sph = PI2 * lf * 3.0;
			gfib += w3 * (scale_height_m / 3.0e-6 * dir * present - striation_height_m * sin(sph) * PI2 * 3.0 * FIB * gsc * present);
			edge_dark = mix(1.0, mix(0.8, 1.0, smoothstep(0.0, 0.1, saw)), w3);
			tint *= 1.0 + 0.1 * w3 * cos(sph) * present;
		}
	}

	vec2 G = w0 * g0 + w1 * g1 + gfib;
	// What is still too fine to see goes into the roughness.
	float var_unresolved = fold_strength * ((1.0 - w0) * 0.09 + (1.0 - w1) * 0.015 + (1.0 - w2) * 0.04 + (1.0 - w3) * 0.004) * amount;

	vec3 n = normalize(NORMAL);
	vec3 es = normalize(TANGENT - n * dot(n, TANGENT));
	vec3 et = cross(n, es) * zoom_t_sign;
	NORMAL = normalize(n - G.x * es - G.y * et);

	// Occlusion: a yarn is darker where it dips under the next one and at its sides, the holes are nearly black.
	float cav = clamp(0.5 + 0.5 * height / (yarn_height_m + yarn_radius_m), 0.0, 1.0);
	float weave_ao = mix(0.35, 1.0, cav) * (1.0 - 0.35 * side) * (1.0 - 0.8 * gap);
	weave_ao *= mix(0.35, 1.0, contact);
	ao = mix(0.8, weave_ao, w0) * ao;
	// Colour differences between yarns are only drawn while single yarns can be told apart.
	vec3 base = mix(0.5 * (warp_color + weft_color), warp_top ? warp_color : weft_color, w0);
	float ply_shade = 1.0 + 0.1 * w1 * cos(ply_phase);
	ALBEDO = base * mix(1.0, tint_yarn, w0) * ply_shade * tint * edge_dark * (1.0 + 0.5 * ws * streak);
	AO = ao;
	AO_LIGHT_AFFECT = 0.6;
	float far = (1.0 - w0) * amount;
	ROUGHNESS = clamp(zoom_fold_roughness(roughness, var_unresolved) + 0.45 * ws * streak + 0.2 * far, 0.05, 1.0);
	SPECULAR = 0.25;
	RIM = clamp(sheen * (1.0 + 1.2 * ws * streak) * (1.0 + 1.3 * far), 0.0, 1.0);
	RIM_TINT = mix(0.6, 0.9, far);
	if (zoom_debug != 0) {
		// Debug views are drawn as emission only (use a linear tone mapper to read the numbers).
		ALBEDO = vec3(0.0);
		SPECULAR = 0.0;
		RIM = 0.0;
		AO = 1.0;
		if (zoom_debug == 1) {
			EMISSION = vec3(w0, w1, w2 + w3);
		} else if (zoom_debug == 3) {
			EMISSION = vec3((log(f) / 2.302585 + 10.0) / 8.0, (log(hit.screen) / 2.302585 + 10.0) / 8.0, hit.anchored ? 1.0 : 0.0);
		} else if (zoom_debug == 4) {
			EMISSION = vec3(clamp(ndv0, 0.0, 1.0), clamp(-ndv0, 0.0, 1.0), hit.f * 1.0e4);
		} else if (zoom_debug == 2) {
			EMISSION = vec3(fract(sc), fract(sc * FIB), warp_top ? 1.0 : 0.0);
		}
	}
}
