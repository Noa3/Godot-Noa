@tool
class_name RibbonMaterial
extends RefCounted
## The material of a ribbon of marks. One shader for all styles; every style gets a material of its own
## with its textures. It reads what [RibbonBuilder] writes into the vertex colour:
## R = skid (smears the tread and darkens it), G = raised edge (mud, snow), A = strength.
## Works in Forward+, Mobile and Compatibility (no decal needed: the ribbon is a mesh on the ground).

const SHADER_CODE := """
shader_type spatial;
render_mode blend_mix, depth_draw_never, cull_disabled, diffuse_burley, specular_schlick_ggx;

uniform sampler2D albedo_tex : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D normal_tex : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D orm_tex : hint_default_white, filter_linear_mipmap_anisotropic, repeat_enable;
uniform vec4 tint : source_color = vec4(1.0);
uniform float strength = 0.85;
uniform float normal_strength = 1.0;
uniform float edge_softness = 0.18;
uniform float berm_width = 0.2;
uniform float skid_darkening = 0.55;
uniform float wet = 0.0;
uniform float wet_darkening = 0.0;
uniform float fade = 1.0;
uniform float lift = 0.012;
uniform float lift_per_metre = 0.0025;
uniform float depth = 0.0;
uniform float gloss = 0.0;
uniform float edge_irregularity = 0.3;
uniform float tread_when_slipping = 0.0;

float hash21(vec2 p) {
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float value_noise(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash21(i), hash21(i + vec2(1.0, 0.0)), f.x), mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), f.x), f.y);
}

void vertex() {
	// Lift the ribbon off the ground a little more the farther it is from the camera, where depth precision is poor.
	float distance_to_camera = length((MODELVIEW_MATRIX * vec4(VERTEX, 1.0)).xyz);
	VERTEX += NORMAL * (lift + distance_to_camera * lift_per_metre);
}

void fragment() {
	float u = UV.x;
	// Uneven borders: the distance to the edge wobbles along the track.
	float wobble = (value_noise(vec2(UV.y * 7.0, u * 2.0 + 3.0)) - 0.5) + 0.5 * (value_noise(vec2(UV.y * 29.0, u * 4.0)) - 0.5);
	float edge = max(min(u, 1.0 - u) + wobble * edge_irregularity * 0.1, 0.0);
	vec4 tex = texture(albedo_tex, UV);
	float skid = COLOR.r;
	float raised = COLOR.g;
	float mean_alpha = textureLod(albedo_tex, UV, 5.0).a;
	float coverage;
	float power = 1.0;
	if (tread_when_slipping > 0.5) {
		// Rolling: a soft, smooth gray. Slipping: the tread shows, darker.
		coverage = mix(min(mean_alpha * 1.15, 1.0), tex.a, smoothstep(0.05, 0.45, skid));
		power = mix(0.8, 1.0, skid);
	} else {
		// A skid smears the tread: the coverage tends to the blurred mean of the texture.
		coverage = mix(tex.a, min(mean_alpha * 1.25, 1.0), skid);
	}
	float soft = smoothstep(0.0, max(edge_softness, 0.001), edge);
	float wall = clamp(edge / berm_width, 0.0, 1.0);
	float side = u < 0.5 ? 1.0 : -1.0;
	// Raised edge (mud, snow): a ridge at both sides.
	float ridge = 0.0;
	float slope = 0.0;
	if (raised > 0.001 && edge < berm_width) {
		ridge = sin(PI * wall);
		slope = PI * cos(PI * wall) / berm_width * side;
	}
	// Pressed in: the ground falls from the border to the floor of the track.
	float groove_slope = -depth * 6.0 * wall * (1.0 - wall) / berm_width * side;
	float wall_band = depth * sin(PI * wall) * (edge < berm_width ? 1.0 : 0.0);
	float body = coverage * soft;
	float band = max(raised * ridge * 0.45, wall_band * 0.5);
	float alpha = clamp((body + band * (1.0 - body)) * strength * power * COLOR.a * fade * tint.a, 0.0, 1.0);
	vec3 color = tex.rgb * tint.rgb;
	float darken = (1.0 - skid * skid_darkening) * (1.0 - wet * wet_darkening) * (1.0 - depth * 0.25 * soft);
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	// Compatibility works in sRGB: a factor on the colour acts as factor^2.2, and a dark layer of alpha a keeps (1 - a)^2.2 of the ground
	// instead of (1 - a). Bring both into linear terms (the darker the layer, the more of the alpha correction).
	darken = pow(darken, 1.0 / 2.2);
	float dark_alpha = 1.0 - pow(1.0 - alpha, 1.0 / 2.2);
	alpha = mix(alpha, dark_alpha, 1.0 - clamp(dot(color * darken, vec3(0.299, 0.587, 0.114)), 0.0, 1.0));
#endif
	ALBEDO = color * darken;
	ALPHA = alpha;
	vec4 orm = texture(orm_tex, UV);
	// Wet streaks: shiny patches that follow the track.
	float patch = smoothstep(0.35, 0.65, value_noise(vec2(UV.y * 2.5, u * 3.0 + 11.0)));
	float shine = max(wet * 0.5, gloss * mix(0.35, 1.0, patch));
	ROUGHNESS = mix(orm.g, 0.28, shine);
	METALLIC = orm.b;
	SPECULAR = mix(0.3, 0.4, shine);
	AO = orm.r * (1.0 - depth * 0.45 * (1.0 - smoothstep(0.0, berm_width * 1.6, edge)));
	AO_LIGHT_AFFECT = 0.5;
	vec3 nm = texture(normal_tex, UV).xyz * 2.0 - 1.0;
	nm.xy *= normal_strength;
	nm.x -= slope * raised * 0.55 + groove_slope * 0.9;
	NORMAL_MAP = normalize(nm) * 0.5 + 0.5;
}
"""

static var _shader: Shader


static func shader() -> Shader:
	if _shader == null:
		_shader = Shader.new()
		_shader.code = SHADER_CODE
	return _shader


## A material for [param style].
static func make(style: RibbonStyle) -> ShaderMaterial:
	var material := ShaderMaterial.new()
	material.shader = shader()
	apply_style(material, style)
	return material


## Set the parameters of [param material] from [param style] (also after the style was changed).
static func apply_style(material: ShaderMaterial, style: RibbonStyle) -> void:
	material.set_shader_parameter(&"albedo_tex", style.albedo)
	if style.normal != null:
		material.set_shader_parameter(&"normal_tex", style.normal)
	if style.orm != null:
		material.set_shader_parameter(&"orm_tex", style.orm)
	material.set_shader_parameter(&"tint", style.tint)
	material.set_shader_parameter(&"strength", style.strength)
	material.set_shader_parameter(&"normal_strength", style.normal_strength)
	material.set_shader_parameter(&"edge_softness", style.edge_softness)
	material.set_shader_parameter(&"berm_width", style.berm_width)
	material.set_shader_parameter(&"skid_darkening", style.skid_darkening)
	material.set_shader_parameter(&"wet_darkening", style.wet_darkening)
	material.set_shader_parameter(&"lift", style.lift)
	material.set_shader_parameter(&"depth", style.depth)
	material.set_shader_parameter(&"gloss", style.gloss)
	material.set_shader_parameter(&"edge_irregularity", style.edge_irregularity)
	material.set_shader_parameter(&"tread_when_slipping", 1.0 if style.tread_when_slipping else 0.0)
