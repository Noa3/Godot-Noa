// Prototype of the sweat layer of SkinMaterial: one texture (sweat_map, in the UV of the mesh) holds everything the shader needs.
//   R, G = normal x, y of the liquid surface (0.5 = flat): beads and drops are domes
//   B    = time of the last wetting, in units of time_window seconds
//   A    = wetness (1 = fully wet), dries with exp(-(sweat_time - B * time_window) / dry_time)
// One texture lookup, so Mobile, Compatibility and path tracing can read the same map.
shader_type spatial;
render_mode diffuse_burley, specular_schlick_ggx, sss_mode_skin;

uniform vec4 albedo : source_color = vec4(0.80, 0.55, 0.46, 1.0);
uniform sampler2D albedo_texture : source_color, filter_linear_mipmap, hint_default_white;
uniform float roughness : hint_range(0.0, 1.0, 0.01) = 0.55;
uniform sampler2D sweat_map : filter_linear, repeat_disable;
uniform bool use_uv2 = false;   // sweat map in UV2 (a head: UV2 is the non-overlapping layout); the tangent frame then comes from the UV2 derivatives
uniform float sweat_time = 0.0;
uniform float time_window = 600.0;
uniform float dry_time = 25.0;
uniform float sweat_relief : hint_range(0.0, 2.0, 0.01) = 1.0;
uniform float sweat_darkening : hint_range(0.0, 0.6, 0.01) = 0.18;
uniform float sweat_roughness : hint_range(0.0, 0.3, 0.005) = 0.04;
uniform float sweat_sheen : hint_range(0.0, 1.0, 0.01) = 0.9;
uniform vec3 key_dir_world = vec3(0.5, -0.5, -0.7);   // direction the key light travels (world space), for the focused light under a drop
uniform float sweat_caustic : hint_range(0.0, 2.0, 0.01) = 0.7;
uniform float sss_strength : hint_range(0.0, 1.0, 0.01) = 0.4;

void fragment() {
	vec2 suv = use_uv2 ? UV2 : UV;
	vec4 s = texture(sweat_map, suv);
	vec3 Tn = TANGENT;
	vec3 Bn = BINORMAL;
	if (use_uv2) {
		vec3 dp1 = dFdx(VERTEX);
		vec3 dp2 = dFdy(VERTEX);
		vec2 duv1 = dFdx(UV2);
		vec2 duv2 = dFdy(UV2);
		vec3 dp2perp = cross(dp2, NORMAL);
		vec3 dp1perp = cross(NORMAL, dp1);
		vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
		vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
		float invmax = inversesqrt(max(max(dot(T, T), dot(B, B)), 1e-20));
		Tn = T * invmax;
		Bn = -B * invmax;   // the map's G channel points to -v
	}
	float wet = s.a * exp(-max(sweat_time - s.b * time_window, 0.0) / dry_time);
	vec2 nxy = (s.rg * 2.0 - 1.0) * sweat_relief;
	vec3 n = normalize(vec3(nxy, sqrt(max(1.0 - dot(nxy, nxy), 0.05))));
	if (!use_uv2) {
		NORMAL_MAP = n * 0.5 + 0.5;
	}
	// Water has hardly any shading of its own: the diffuse light sees only a weak dome; the highlight is added below with the full dome.
	NORMAL_MAP_DEPTH = 0.3;
	// A trail shows as gloss, not as a stripe: it takes the roughness down early but darkens the skin only a little. Beads and drops
	// (wet = 1) are clear water: a darker rim of skin under them, a hard highlight, hardly any shading of their own.
	float gloss = smoothstep(0.06, 0.4, wet);
	float body = smoothstep(0.75, 0.98, wet);   // beads and drops only: a trail is visible in the highlight, never as a stripe of colour
	ALBEDO = albedo.rgb * texture(albedo_texture, UV).rgb * (1.0 - sweat_darkening * body);
	ROUGHNESS = mix(mix(roughness, 0.22, gloss), sweat_roughness, body);
	SPECULAR = mix(0.4, 0.6, gloss);
	CLEARCOAT = sweat_sheen * smoothstep(0.5, 0.95, wet);
	CLEARCOAT_ROUGHNESS = 0.03;
	// Water on skin is clear: seen through a drop the skin is slightly darker towards the rim, and the light that enters on the lit
	// side is focused onto the skin on the other side (a brighter spot), while the highlight itself comes from the glossy cap.
	float drop = smoothstep(0.7, 0.95, s.a);
	float edge = smoothstep(0.12, 0.5, length(nxy));
	vec3 nv = normalize(Tn * nxy.x + Bn * nxy.y + NORMAL * n.z);
	vec3 N0 = NORMAL;
	if (use_uv2) {
		NORMAL = normalize(mix(NORMAL, nv, 0.3));
	}
	vec3 to_light = normalize((VIEW_MATRIX * vec4(-key_dir_world, 0.0)).xyz);
	vec3 tilt = nv - N0 * dot(nv, N0);
	float away = clamp(-dot(tilt, to_light) * 2.5, 0.0, 1.0);
	ALBEDO *= 1.0 - 0.35 * edge * drop;
	vec3 hv = normalize(to_light + VIEW);
	float spec = pow(max(dot(nv, hv), 0.0), 220.0) * 3.0 + pow(max(dot(nv, hv), 0.0), 40.0) * 0.12;
	vec3 skin = albedo.rgb * texture(albedo_texture, UV).rgb;
	EMISSION = skin * sweat_caustic * drop * pow(away, 2.0) * (1.0 - 0.5 * edge) * 0.2 + vec3(spec) * drop * (0.6 + 0.4 * (1.0 - edge));
	SSS_STRENGTH = sss_strength;
}
