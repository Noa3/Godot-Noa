// Zoom Detail Kit: code shared by the zoom materials. Own work (Noa additions), no third-party code.
//
// A zoom material draws detail in "bands": every band has a cell size T (meters). A band is only evaluated while a
// screen pixel is clearly smaller than its cells, it fades in smoothly, and what it would add to the roughness while
// it is still too fine to see is folded into the roughness instead (no shimmer).
//
// Coordinates: the pattern lives on the surface in "surface meters" (UV * zoom_uv_scale_m). Band 0 has the coarsest
// cells. Every finer band is a whole-number subdivision of the one before, so a band's cell index and the position
// inside the cell come from the parent's by exact integer arithmetic (cell index + local coordinate), never from
// one big 32-bit float.
//
// Two ways to get the band 0 coordinate:
//  * naive:    UV * scale, split into cell and local part. Cheap and fine down to cells of a few micrometers on a
//              surface of a few decimeters (the 32-bit UV of the mesh itself is the limit).
//  * anchored: the CPU (ZoomSurface, in 64-bit) tells the shader where the camera's focus point is, as cell index and
//              local part, plus the focus point relative to the camera in view space. The shader then only adds
//              the small offset of the pixel's ray to that focus, which is exact down to nanometers.
// "auto" (the default) takes anchored when a pixel is smaller than zoom_anchor_below.

uniform vec4 zoom_anchor;                       // cell.xy (whole numbers), local.xy (0..1) of the focus in band 0
uniform vec3 zoom_focus_view;                   // focus point relative to the camera, view space (meters)
uniform vec3 zoom_row_s;                        // view space offset -> offset along surface s (meters)
uniform vec3 zoom_row_t;                        // view space offset -> offset along surface t (meters)
uniform vec3 zoom_focus_normal = vec3(0.0, 0.0, 1.0); // surface normal at the focus, view space
uniform float zoom_t_sign = 1.0;                // +1 if (normal x tangent) points along +t
uniform float zoom_uv_scale_m = 0.4;            // surface meters per UV unit
uniform float zoom_anchor_below = 5.0e-8;       // pixel size (m) under which the anchored coordinate is used
uniform float zoom_vertex_noise = 2.0e-8;       // rounding noise of the mesh's 32-bit positions (m)
uniform int zoom_mode = 2;                      // 0 naive, 1 anchored, 2 auto
uniform int zoom_band_mask = 255;               // debugging and cost measurement: which bands may be evaluated
uniform float zoom_amount : hint_range(0.0, 1.0) = 1.0; // 0 switches all detail off (flat material)
uniform float zoom_far_screens = 24.0;
uniform bool zoom_no_fade = false;              // debugging: draw every band at full strength at every distance (shows the aliasing the fade avoids)
uniform int zoom_debug = 0;                     // 1: band weights as colour, 2: anchored or naive coordinate          // band cells larger than this many screens are skipped

struct ZoomHit {
	float f;        // meters per pixel on the surface (larger when seen at a grazing angle)
	float screen;   // meters across the screen height at the surface
	vec2 cell;      // band 0 cell index (whole numbers stored in floats)
	vec2 local;     // position inside that cell, 0..1
	bool anchored;
	bool plane;     // the tangent plane of the focus was used for the depth (more exact than the mesh)
};

// Cell indices are kept below this number (a power of two, so the arithmetic stays exact in 32-bit floats). Neighboring
// cells are still neighbors when the index wraps, because the hash reduces every index the same way. The pattern of a
// band repeats every ZOOM_WRAP cells of that band (about 1.5 m for 3 micrometer cells).
const float ZOOM_WRAP = 524288.0;

uint zoom_hash(uvec2 c, uint salt) {
	uint h = c.x * 0x9E3779B1u + c.y * 0x85EBCA77u + salt * 0xC2B2AE3Du + 0x27D4EB2Fu;
	h ^= h >> 15u;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12u;
	h *= 0x297A2D39u;
	h ^= h >> 15u;
	return h;
}

float zoom_rand(vec2 cell, uint salt) {
	return float(zoom_hash(uvec2(ivec2(mod(cell, ZOOM_WRAP))), salt) >> 8u) * (1.0 / 16777216.0);
}

vec2 zoom_rand2(vec2 cell, uint salt) {
	uint h = zoom_hash(uvec2(ivec2(mod(cell, ZOOM_WRAP))), salt);
	return vec2(float(h & 0xFFFFu), float(h >> 16u)) * (1.0 / 65536.0);
}

// Value noise on the lattice of cell indices. Returns the value 0..1, the derivative along the local coordinate in g.
float zoom_vnoise(vec2 cell, vec2 l, uint salt, out vec2 g) {
	vec2 w = l * l * l * (l * (l * 6.0 - 15.0) + 10.0);
	vec2 dw = 30.0 * l * l * (l - 1.0) * (l - 1.0);
	float a = zoom_rand(cell, salt);
	float b = zoom_rand(cell + vec2(1.0, 0.0), salt);
	float c = zoom_rand(cell + vec2(0.0, 1.0), salt);
	float d = zoom_rand(cell + vec2(1.0, 1.0), salt);
	g = dw * vec2((b - a) * (1.0 - w.y) + (d - c) * w.y, (c - a) * (1.0 - w.x) + (d - b) * w.x);
	return mix(mix(a, b, w.x), mix(c, d, w.x), w.y);
}

// Gradient noise (about -0.7..0.7, less boxy than value noise). The derivative along the local coordinate is returned in g.
float zoom_gnoise(vec2 cell, vec2 l, uint salt, out vec2 g) {
	vec2 w = l * l * l * (l * (l * 6.0 - 15.0) + 10.0);
	vec2 dw = 30.0 * l * l * (l - 1.0) * (l - 1.0);
	// Gradients from one hash per corner (two 16-bit halves), no sine and cosine: a little less regular than unit
	// vectors, but several times cheaper, and this noise is evaluated many times per pixel.
	vec2 ga = (zoom_rand2(cell, salt) * 2.0 - 1.0) * 1.3;
	vec2 gb = (zoom_rand2(cell + vec2(1.0, 0.0), salt) * 2.0 - 1.0) * 1.3;
	vec2 gc = (zoom_rand2(cell + vec2(0.0, 1.0), salt) * 2.0 - 1.0) * 1.3;
	vec2 gd = (zoom_rand2(cell + vec2(1.0, 1.0), salt) * 2.0 - 1.0) * 1.3;
	float va = dot(ga, l);
	float vb = dot(gb, l - vec2(1.0, 0.0));
	float vc = dot(gc, l - vec2(0.0, 1.0));
	float vd = dot(gd, l - vec2(1.0, 1.0));
	float k = va - vb - vc + vd;
	g = ga + w.x * (gb - ga) + w.y * (gc - ga) + w.x * w.y * (ga - gb - gc + gd) + dw * (vec2(vb - va, vc - va) + w.yx * k);
	return va + w.x * (vb - va) + w.y * (vc - va) + w.x * w.y * k;
}

// Refines a coordinate by a whole number: cell index and local position of the next, finer band.
void zoom_refine(inout vec2 cell, inout vec2 l, float ratio) {
	vec2 q = l * ratio;
	vec2 fl = floor(q);
	cell = mod(cell, ZOOM_WRAP) * ratio + fl;
	l = q - fl;
}

// Cellular pattern: the three nearest feature points of a jittered lattice (cell index c, position l in the cell).
// st stretches the metric (st.y > 1 makes the cells long along x). Distances are in cell units; g1..g3 are their
// derivatives along l, cell1 is the cell of the nearest point.
struct ZoomVor {
	float d1;
	float d2;
	float d3;
	vec2 g1;
	vec2 g2;
	vec2 g3;
	vec2 cell1;
	vec2 p1;        // displacement from the nearest and second nearest point, in the stretched metric
	vec2 p2;
	vec2 p3;
	vec2 st;
	float border;   // twice the distance to the nearest border of the cell
	vec2 gborder;
	vec2 border_cell; // the cell on the other side of that border
};

ZoomVor zoom_voronoi(vec2 c, vec2 l, uint salt, float jitter, vec2 st) {
	ZoomVor v;
	v.d1 = 9.0; v.d2 = 9.0; v.d3 = 9.0;
	v.g1 = vec2(0.0); v.g2 = vec2(0.0); v.g3 = vec2(0.0);
	v.cell1 = c;
	v.p1 = vec2(0.0);
	v.p2 = vec2(0.0);
	v.p3 = vec2(0.0);
	v.st = st;
	v.border = 9.0;
	v.gborder = vec2(0.0);
	v.border_cell = c;
	vec2 ps_all[9];
	for (int j = -1; j <= 1; j++) {
		for (int i = -1; i <= 1; i++) {
			vec2 nb = vec2(float(i), float(j));
			vec2 ctr = nb + 0.5 + jitter * (zoom_rand2(c + nb, salt) - 0.5);
			vec2 ps = (l - ctr) * st;
			ps_all[(j + 1) * 3 + (i + 1)] = ps;
			float d = max(length(ps), 1.0e-5);
			vec2 g = ps * st / d;
			if (d < v.d1) {
				v.d3 = v.d2; v.g3 = v.g2; v.p3 = v.p2;
				v.d2 = v.d1; v.g2 = v.g1; v.p2 = v.p1;
				v.d1 = d; v.g1 = g; v.p1 = ps; v.cell1 = c + nb;
			} else if (d < v.d2) {
				v.d3 = v.d2; v.g3 = v.g2; v.p3 = v.p2;
				v.d2 = d; v.g2 = g; v.p2 = ps;
			} else if (d < v.d3) {
				v.d3 = d; v.g3 = g; v.p3 = ps;
			}
		}
	}
	// Second pass: exact distance to the nearest border of the cell (over all neighbors, so it has no seam at corners).
	for (int k = 0; k < 9; k++) {
		vec2 pk = ps_all[k];
		vec2 u = v.p1 - pk;
		float lu = length(u);
		if (lu > 1.0e-4) {
			float b = 0.5 * (dot(pk, pk) - dot(v.p1, v.p1)) / lu;
			if (b < v.border) {
				v.border = b;
				v.gborder = (pk - v.p1) * v.st / lu;
				v.border_cell = c + vec2(float(k % 3 - 1), float(k / 3 - 1));
			}
		}
	}
	v.border *= 2.0;
	v.gborder *= 2.0;
	return v;
}

// Vector from the pixel to the Voronoi vertex of the three nearest points (their circumcenter), in the stretched metric;
// valid is 0 where the three points are almost on a line (no vertex there).
vec2 zoom_vertex(ZoomVor v, out float valid) {
	vec2 a = -v.p1;
	vec2 b = -v.p2;
	vec2 c = -v.p3;
	float d = 2.0 * (a.x * (b.y - c.y) + b.x * (c.y - a.y) + c.x * (a.y - b.y));
	valid = abs(d) > 1.0e-3 ? 1.0 : 0.0;
	d = abs(d) > 1.0e-3 ? d : 1.0;
	float a2 = dot(a, a);
	float b2 = dot(b, b);
	float c2 = dot(c, c);
	return vec2(a2 * (b.y - c.y) + b2 * (c.y - a.y) + c2 * (a.y - b.y), a2 * (c.x - b.x) + b2 * (a.x - c.x) + c2 * (b.x - a.x)) / d;
}

// Twice the distance from the pixel to the nearest border of its cell, and the derivative along l.
float zoom_border(ZoomVor v, out vec2 g) {
	g = v.gborder;
	return v.border;
}

// Visible fraction of a band with cell size T at pixel size f: 1 while a cell covers 12 or more pixels, 0 from 2.5 pixels.
float zoom_fine_weight(float T, float f) {
	if (zoom_no_fade) {
		return 1.0;
	}
	return 1.0 - smoothstep(T * 0.08, T * 0.4, f);
}

// 1 while the band's cells are smaller than zoom_far_screens screens, then fades to 0 over one more octave.
float zoom_near_weight(float T, float screen) {
	if (zoom_no_fade) {
		return 1.0;
	}
	return 1.0 - smoothstep(zoom_far_screens, zoom_far_screens * 2.0, T / max(screen, 1.0e-12));
}

ZoomHit zoom_locate(vec2 screen_uv, vec3 vertex, vec3 normal, vec2 uv, mat4 proj, mat4 inv_proj, vec2 vp, float T0) {
	ZoomHit h;
	bool ortho = proj[3][3] != 0.0;
	float depth = max(-vertex.z, 1.0e-9);
	float cot = abs(proj[1][1]); // the sign depends on the renderer's y flip
	float pix = ortho ? 2.0 / (cot * vp.y) : depth * 2.0 / (cot * vp.y);
	float ndv = clamp(dot(normalize(normal), -normalize(vertex)), 0.2, 1.0);
	h.f = pix / ndv;
	h.screen = pix * vp.y;
	h.anchored = false;
	h.plane = false;
	vec2 q = uv * zoom_uv_scale_m / T0;
	h.cell = mod(floor(q), ZOOM_WRAP);
	h.local = q - floor(q);
	if (!ortho && (zoom_mode == 1 || (zoom_mode == 2 && h.f < zoom_anchor_below))) {
		vec2 ndc = screen_uv * 2.0 - 1.0;
		vec4 p4 = inv_proj * vec4(ndc, 0.5, 1.0);
		vec3 ray = p4.xyz / p4.w;
		ray /= -ray.z; // z = -1: the point at depth k is ray * k
		float k = depth;
		float den = dot(zoom_focus_normal, ray);
		if (abs(den) > 1.0e-3) {
			// The pixel's ray meets the tangent plane of the focus point. Where the real mesh is within its own rounding
			// noise of that plane, the plane is the more exact surface.
			float kp = dot(zoom_focus_normal, zoom_focus_view) / den;
			// Below one micrometer per pixel the plane is always taken: the view is then smaller than a millimeter, where the
			// mesh is flat to well under a pixel, while its own 32-bit rounding noise would tear the pattern along triangle edges.
			if (h.f < 1.0e-6 || abs(kp - depth) < 2.0 * zoom_vertex_noise + 0.25 * h.f) {
				k = kp;
				h.plane = true;
			}
		}
		vec3 d = ray * k - zoom_focus_view;
		vec2 a = zoom_anchor.zw + vec2(dot(d, zoom_row_s), dot(d, zoom_row_t)) / T0;
		vec2 fl = floor(a);
		h.cell = mod(zoom_anchor.xy + fl, ZOOM_WRAP);
		h.local = a - fl;
		h.anchored = true;
	}
	return h;
}

// Roughness after adding the slope variance of the parts of a band that are too fine to see.
float zoom_fold_roughness(float roughness, float slope_variance) {
	float a = roughness * roughness;
	return sqrt(sqrt(a * a + 2.0 * slope_variance));
}
