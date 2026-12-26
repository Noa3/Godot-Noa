// Wind Kit: the shared wind vocabulary for shaders.
//
// The values are published by WindSystem (wind_system.gd) as global shader parameters:
// wind_direction, wind_strength, wind_time, wind_turbulence, wind_gust_wavelength,
// wind_gust_speed and wind_gustiness. The plugin (or the WindSystem node) declares them; where
// nothing declares them, a shader that includes this file does not compile.
//
// Usage in any spatial shader:
//   #include "res://addons/wind_kit/wind_global.gdshaderinc"
//   // inside vertex():
//   vec3 world = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
//   float weight = clamp(VERTEX.y / your_height, 0.0, 1.0);    // 0 = rigid base, 1 = tip
//   VERTEX += inverse(mat3(MODEL_MATRIX)) * wind_sway_vertex(world, weight, your_amplitude);
//
// Everything samples one direction, strength and clock, so grass, crowns, particles and water
// agree. Two things make it read as real wind rather than a fan:
//   * plants LEAN downwind and oscillate around that lean (they do not swing symmetrically upwind);
//   * gust bands (wind_gust_field) travel downwind across the landscape: a wave runs through a
//     meadow and then through the forest behind it.
// Per-vertex hash phases keep neighbours out of lock-step. Pure arithmetic, no textures.

#ifndef WIND_GLOBAL_GLSL
#define WIND_GLOBAL_GLSL

global uniform vec3 wind_direction;
global uniform float wind_strength;
global uniform float wind_time;
global uniform float wind_turbulence;
global uniform float wind_gust_wavelength;  // metres between gust bands
global uniform float wind_gust_speed;       // m/s the bands travel downwind
global uniform float wind_gustiness;        // band contrast, 0 = uniform wind

// Deterministic per-vertex hash (position-derived) so neighbouring vegetation does
// not sway in lock-step even though it samples identical global uniforms.
float wind_hash(vec3 p)
{
	p = fract(p * 0.1031);
	p += dot(p, p.zyx + 31.32);
	return fract((p.x + p.y) * p.z);
}

// Horizontal unit wind direction.
vec2 wind_dir2()
{
	vec2 d = wind_direction.xz;
	return d / max(length(d), 1e-4);
}

// Travelling gust field at a world position: mean 1, roughly 1 +- wind_gustiness. Two band systems
// at different scales, the long one bent sideways so the fronts are not ruler-straight.
// WindModel.gust_field() in wind_model.gd computes the same value on the CPU.
float wind_gust_field(vec2 world_xz)
{
	vec2 d = wind_dir2();
	vec2 s = vec2(-d.y, d.x);
	float L = max(wind_gust_wavelength, 1.0);
	float along = dot(world_xz, d) - wind_time * wind_gust_speed;
	float across = dot(world_xz, s);
	float w = sin(along * 6.2832 / L + sin(across * 6.2832 / (L * 1.7)) * 1.3)
			+ 0.5 * sin(along * 6.2832 / (L * 0.43) + across * 6.2832 / (L * 0.9) + 1.7);
	return max(0.0, 1.0 + wind_gustiness * w * 0.6667);
}

// Bend amount for one vertex: a downwind lean that follows the gust field, plus a slow sway band
// and a mid wobble band, phase-shifted per vertex. Scales with wind_strength.
float wind_gust(float t, vec3 local)
{
	float h1 = wind_hash(local);
	float h2 = wind_hash(local * 3.71);
	float slow = sin(t * 0.45 + local.x * 1.7 + local.z * 0.9 + h1 * 6.2832);
	float mid = sin(t * 1.31 + local.y * 0.35 + h2 * 6.2832);
	float field = wind_gust_field(local.xz);
	return wind_strength * field * (0.45 + 0.55 * (slow * 0.6 + mid * 0.4));
}

// World-space displacement for one vertex (grass blades, small plants, canopy balls).
//   world_vertex   : the vertex position in world space (deterministic across instances)
//   height_weight  : 0 = rigid base, 1 = full tip (quadratic falloff is applied for you)
//   amplitude      : per-material sway amount (tune per asset, roughly 0.2..1.2)
vec3 wind_sway_vertex(vec3 world_vertex, float height_weight, float amplitude)
{
	vec3 dir = normalize(wind_direction);
	vec3 up = vec3(0.0, 1.0, 0.0);
	vec3 side = normalize(cross(dir, up));
	if (length(cross(dir, up)) < 1e-4) {
		side = vec3(1.0, 0.0, 0.0);
	}

	float h = wind_hash(world_vertex);
	float bend = height_weight * height_weight * amplitude * wind_gust(wind_time, world_vertex);
	// Soft knee: a storm (about 3x strength) must not stretch geometry; calm values change < 7 %.
	bend = bend / sqrt(1.0 + (bend / 2.5) * (bend / 2.5));

	// Cross-wind wobble grows with turbulence; the base direction always dominates.
	vec3 sway_axis = normalize(vec3(dir.x, 0.0, dir.z) + side * wind_turbulence * 0.35);
	vec3 offset = sway_axis * bend * 0.5;
	offset.y -= abs(bend) * 0.08; // slight downward flatten when bent far

	offset += side * h * wind_turbulence * 0.04 * height_weight; // cheap per-vertex jitter
	return offset;
}

// Length-preserving bend for short plants (grass tufts, flowers, shrubs): the vertex ROTATES about
// the plant root instead of sliding, so a storm flattens grass (up to about 70 degrees at the tip)
// instead of stretching it into tents. Returns a world-space offset.
// Pass the PLANT ROOT (e.g. MODEL_MATRIX[3].xyz) as world_vertex for meshes with many thin blades:
// the gust phase is hashed from it, and per-vertex positions tear thin blades into random triangles.
//   height_above_root : vertex height above the plant root in metres (local VERTEX.y for most meshes)
//   blade_height      : full plant height in metres
//   amplitude         : lean per unit wind (0.05 gives about 15 deg in a breeze, about 50 deg in a storm)
vec3 wind_blade_offset(vec3 world_vertex, float height_above_root, float blade_height, float amplitude)
{
	vec3 dir = normalize(vec3(wind_direction.x, 0.0, wind_direction.z) + vec3(1e-4, 0.0, 0.0));
	vec3 side = vec3(-dir.z, 0.0, dir.x);
	float w = clamp(height_above_root / max(blade_height, 1e-3), 0.0, 1.0);
	float raw = amplitude * wind_gust(wind_time, world_vertex) / max(blade_height, 0.05);
	float ang = 1.25 * raw / (1.0 + abs(raw)) * w;
	vec3 axis = normalize(dir + side * wind_turbulence * 0.3 * (wind_hash(world_vertex) - 0.5));
	return axis * (height_above_root * sin(ang)) + vec3(0.0, height_above_root * (cos(ang) - 1.0), 0.0);
}

// Whole-plant flow vector (x, z) sampled at the plant ORIGIN, for models that bend coherently
// (trees): direction * strength * local gust. Same units as wind_strength.
vec2 wind_flow_at(vec3 origin_world)
{
	return wind_dir2() * wind_strength * wind_gust_field(origin_world.xz);
}

#endif
