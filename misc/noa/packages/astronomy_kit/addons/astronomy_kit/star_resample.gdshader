shader_type canvas_item;
// Turns the picture of the star sphere into the night sky of the world: for every pixel of the output (a direction in the
// world) it looks up the star picture in the direction rotated by the matrix. Same panorama mapping on both sides.
// Run once whenever the sky has turned a little (see SkyAstronomy), not every frame.

uniform sampler2D stars : filter_linear, repeat_enable;
uniform mat3 sky_from_world = mat3(1.0);
uniform float lod = 0.0;   // log2(source rows / output rows), at least 0: only when the output is smaller than the source

void fragment() {
	float lon = (0.5 - UV.x) * TAU;
	float lat = UV.y * PI;
	vec3 world = vec3(sin(lat) * sin(lon), cos(lat), sin(lat) * cos(lon));
	vec3 d = normalize(sky_from_world * world);
	vec2 uv = vec2(0.5 - atan(d.x, d.z) / TAU, acos(clamp(d.y, -1.0, 1.0)) / PI);
	// a fixed level: the footprint of a pixel on the sphere is round, the picture's pixels are not near its poles,
	// where an automatic level would blur whole rows
	COLOR = vec4(textureLod(stars, uv, lod).rgb, 1.0);
}
