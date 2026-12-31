shader_type canvas_item;
// Pass 2 of the 2D drawing: the density picture becomes a liquid: where it is above the threshold the liquid is
// drawn, with a lit rim (a fake normal from the density slope), a darker body and foam where it moves fast.

uniform float iso = 0.5;
uniform float edge = 0.06;
uniform vec4 color : source_color = vec4(0.3, 0.62, 0.85, 1.0);
uniform vec4 deep_color : source_color = vec4(0.02, 0.1, 0.22, 1.0);
uniform float opacity = 0.0;
uniform float foam = 0.4;
uniform float glow_energy = 0.0;
uniform vec3 glow : source_color = vec3(1.0, 0.3, 0.05);
uniform vec2 light_dir = vec2(-0.5, -0.8);

void fragment() {
	vec2 px = TEXTURE_PIXEL_SIZE * 1.5;
	float d = texture(TEXTURE, UV).r;
	float a = smoothstep(iso - edge, iso + edge, d);
	if (a <= 0.0) {
		discard;
	}
	float dx = texture(TEXTURE, UV + vec2(px.x, 0.0)).r - texture(TEXTURE, UV - vec2(px.x, 0.0)).r;
	float dy = texture(TEXTURE, UV + vec2(0.0, px.y)).r - texture(TEXTURE, UV - vec2(0.0, px.y)).r;
	vec3 n = normalize(vec3(-dx * 3.0, -dy * 3.0, 0.5));
	float body = smoothstep(iso, 1.0, d);
	vec3 base = mix(color.rgb, deep_color.rgb, body * (1.0 - opacity * 0.5));
	float lit = clamp(dot(n.xy, normalize(light_dir)) * 0.5 + 0.5, 0.0, 1.0);
	float rim = 1.0 - clamp(n.z * 1.6, 0.0, 1.0);
	vec3 col = base * (0.75 + 0.35 * lit);
	col += vec3(1.0) * pow(rim, 2.0) * 0.35 * (1.0 - opacity * 0.5);
	float spec = pow(clamp(dot(normalize(vec3(-light_dir, 1.0)), n), 0.0, 1.0), 40.0);
	col += vec3(spec) * 0.6;
	float speed = texture(TEXTURE, UV).g / max(d, 0.001);
	col = mix(col, vec3(1.0), foam * smoothstep(0.35, 0.9, speed) * 0.6);
	col += glow * glow_energy * 0.3 * (1.0 - rim);
	COLOR = vec4(col, a * mix(0.82, 1.0, opacity));
}
