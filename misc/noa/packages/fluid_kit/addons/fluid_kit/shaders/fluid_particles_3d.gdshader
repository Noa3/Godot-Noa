shader_type spatial;
// Every particle as a small sphere (billboard with a sphere normal). Used for the CPU solver, the
// Compatibility-free fallback and for looking at the raw particles.
render_mode cull_disabled, shadows_disabled;

uniform sampler2D pos_tex : filter_nearest, repeat_disable;
uniform float radius = 0.012;
uniform vec4 color : source_color = vec4(0.3, 0.62, 0.85, 1.0);
uniform float opacity = 0.0;
uniform vec3 glow = vec3(0.0);

void vertex() {
	ivec2 tc = ivec2(INSTANCE_ID & 255, INSTANCE_ID >> 8);
	vec4 pd = texelFetch(pos_tex, tc, 0);
	if (pd.w < 0.4) {
		POSITION = vec4(2.0, 2.0, 2.0, 1.0);
	} else {
		vec3 center = (VIEW_MATRIX * vec4(pd.xyz, 1.0)).xyz;
		POSITION = PROJECTION_MATRIX * vec4(center + vec3(VERTEX.xy * 2.0 * radius, 0.0), 1.0);
	}
	UV = VERTEX.xy * 2.0;
}

void fragment() {
	float r2 = dot(UV, UV);
	if (r2 > 1.0) {
		discard;
	}
	vec3 n = vec3(UV, sqrt(1.0 - r2));
	NORMAL = n;
	ALBEDO = mix(color.rgb * 0.35, color.rgb, opacity);
	EMISSION = glow;
	ROUGHNESS = 0.08;
	SPECULAR = 0.6;
	ALPHA = mix(0.7, 1.0, opacity);
}
