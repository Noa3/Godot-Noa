// Surface state map: reads what the SurfaceStateMap node keeps about the ground (prints, wetness, water, mud).
// Usage in a spatial shader:
//   #include "res://surface_state.gdshaderinc"
//   void fragment() {
//       vec3 wp = (INV_VIEW_MATRIX * vec4(VERTEX, 1.0)).xyz;
//       SurfaceState s = sample_surface_state(wp);
//       apply_surface_state(s, ALBEDO, ROUGHNESS);
//       NORMAL = surface_state_normal(NORMAL, wp, s, VIEW_MATRIX);
//   }
// Without a SurfaceStateMap node in the scene `s.weight` is 0 and nothing changes.

global uniform sampler2D surface_state_a0 : filter_linear, repeat_enable;
global uniform sampler2D surface_state_b0 : filter_linear, repeat_enable;
global uniform sampler2D surface_state_a1 : filter_linear, repeat_enable;
global uniform sampler2D surface_state_b1 : filter_linear, repeat_enable;
// x, y: centre of the window in metres (world x and z); z: size of the window in metres; w: 1 when the level is in use.
global uniform vec4 surface_state_coarse;
global uniform vec4 surface_state_fine;

struct SurfaceState {
	float weight; // 0 outside the map (or without one), 1 inside
	float displacement; // metres, negative = pressed in
	float moisture; // 0..1
	float water; // metres of standing water
	float snow; // metres
	float compaction; // 0..1
	float mud; // 0..1
	float stand; // 1 = plants upright, 0 = flat
	float cell; // size of one texel in metres in the level that was read
	float age; // seconds since the last print
};

float surface_state_level_weight(vec4 level, vec2 xz) {
	float half_size = level.z * 0.5;
	vec2 d = abs(xz - level.xy) / max(half_size, 1e-4);
	float edge = max(d.x, d.y);
	return level.w * (1.0 - smoothstep(0.85, 1.0, edge));
}

SurfaceState sample_surface_state(vec3 wp) {
	SurfaceState s;
	s.weight = 0.0;
	s.displacement = 0.0;
	s.moisture = 0.0;
	s.water = 0.0;
	s.snow = 0.0;
	s.compaction = 0.0;
	s.mud = 0.0;
	s.stand = 1.0;
	s.cell = 1.0;
	s.age = 0.0;
	float wf = surface_state_level_weight(surface_state_fine, wp.xz);
	float wc = surface_state_level_weight(surface_state_coarse, wp.xz);
	if (wf <= 0.0 && wc <= 0.0) {
		return s;
	}
	vec4 a = vec4(0.0);
	vec4 b = vec4(0.0, 0.0, 1.0, 0.0);
	s.cell = surface_state_coarse.z / float(textureSize(surface_state_a0, 0).x);
	if (wc > 0.0) {
		vec2 uv = wp.xz / surface_state_coarse.z;
		a = textureLod(surface_state_a0, uv, 0.0);
		b = textureLod(surface_state_b0, uv, 0.0);
	}
	if (wf > 0.0) {
		// Inside the fine window the fine cells win; at its edge they blend into the coarse ones.
		vec2 uv = wp.xz / surface_state_fine.z;
		float k = wc > 0.0 ? wf : 1.0;
		a = mix(a, textureLod(surface_state_a1, uv, 0.0), k);
		b = mix(b, textureLod(surface_state_b1, uv, 0.0), k);
		s.cell = surface_state_fine.z / float(textureSize(surface_state_a1, 0).x);
	}
	s.weight = wf + (1.0 - wf) * wc;
	s.displacement = a.r;
	s.moisture = a.g;
	s.water = a.b;
	s.snow = a.a;
	s.compaction = b.r;
	s.mud = b.g;
	s.stand = b.b;
	s.age = b.a;
	return s;
}

// Darkens wet ground, turns muddy ground brown, makes standing water mirror-like.
void apply_surface_state(SurfaceState s, inout vec3 albedo, inout float roughness) {
	float wet = s.weight * smoothstep(0.0, 0.8, s.moisture);
	albedo *= mix(1.0, 0.62, wet);
	roughness = mix(roughness, roughness * 0.55, wet);
	float mud = s.weight * s.mud;
	albedo = mix(albedo, albedo * vec3(0.55, 0.45, 0.35), mud);
	roughness = mix(roughness, 0.35, mud * 0.6);
	float compacted = s.weight * s.compaction;
	albedo *= mix(1.0, 0.85, compacted);
	float water = s.weight * smoothstep(0.0005, 0.004, s.water);
	albedo = mix(albedo, albedo * 0.45, water);
	roughness = mix(roughness, 0.04, water);
}

// Normal of the pressed-in ground, in view space. `base` is the surface's own normal in view space (with its normal map);
// the slope of the prints is added to it, so the detail of the material stays. Exact for ground that faces up (the
// usual case for prints) and a good approximation for gentle slopes.
vec3 surface_state_normal(vec3 base, vec3 wp, SurfaceState s, mat4 view_matrix) {
	if (s.weight <= 0.0) {
		return base;
	}
	float e = s.cell;
	bool fine = surface_state_level_weight(surface_state_fine, wp.xz) > 0.0;
	float hx0;
	float hx1;
	float hz0;
	float hz1;
	if (fine) {
		hx0 = textureLod(surface_state_a1, (wp.xz - vec2(e, 0.0)) / surface_state_fine.z, 0.0).r;
		hx1 = textureLod(surface_state_a1, (wp.xz + vec2(e, 0.0)) / surface_state_fine.z, 0.0).r;
		hz0 = textureLod(surface_state_a1, (wp.xz - vec2(0.0, e)) / surface_state_fine.z, 0.0).r;
		hz1 = textureLod(surface_state_a1, (wp.xz + vec2(0.0, e)) / surface_state_fine.z, 0.0).r;
	} else {
		hx0 = textureLod(surface_state_a0, (wp.xz - vec2(e, 0.0)) / surface_state_coarse.z, 0.0).r;
		hx1 = textureLod(surface_state_a0, (wp.xz + vec2(e, 0.0)) / surface_state_coarse.z, 0.0).r;
		hz0 = textureLod(surface_state_a0, (wp.xz - vec2(0.0, e)) / surface_state_coarse.z, 0.0).r;
		hz1 = textureLod(surface_state_a0, (wp.xz + vec2(0.0, e)) / surface_state_coarse.z, 0.0).r;
	}
	vec3 slope_world = vec3(-(hx1 - hx0) / (2.0 * e), 0.0, -(hz1 - hz0) / (2.0 * e));
	// Pressed ground is smoother than loose ground: the small bumps of the material are flattened inside a print.
	vec3 up_view = normalize((view_matrix * vec4(0.0, 1.0, 0.0, 0.0)).xyz);
	vec3 flat_base = normalize(mix(base, up_view, 0.75 * s.compaction * s.weight));
	return normalize(flat_base + (view_matrix * vec4(slope_world, 0.0)).xyz * s.weight);
}
