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

void vertex() {
	// Lift the ribbon off the ground a little more the farther it is from the camera, where depth precision is poor.
	float distance_to_camera = length((MODELVIEW_MATRIX * vec4(VERTEX, 1.0)).xyz);
	VERTEX += NORMAL * (lift + distance_to_camera * lift_per_metre);
}

void fragment() {
	float u = UV.x;
	float edge = min(u, 1.0 - u);
	vec4 tex = texture(albedo_tex, UV);
	float skid = COLOR.r;
	float raised = COLOR.g;
	// A skid smears the tread: the coverage tends to the blurred mean of the texture.
	float mean_alpha = textureLod(albedo_tex, UV, 5.0).a;
	float coverage = mix(tex.a, min(mean_alpha * 1.25, 1.0), skid);
	float soft = smoothstep(0.0, max(edge_softness, 0.001), edge);
	// Raised edge: a ridge at both sides, seen through the normal only and as a faint band.
	float ridge = 0.0;
	float slope = 0.0;
	if (raised > 0.001 && edge < berm_width) {
		float t = edge / berm_width;
		ridge = sin(PI * t);
		slope = PI * cos(PI * t) / berm_width * (u < 0.5 ? 1.0 : -1.0);
	}
	float body = coverage * soft;
	float band = raised * ridge * 0.45;
	float alpha = clamp((body + band * (1.0 - body)) * strength * COLOR.a * fade * tint.a, 0.0, 1.0);
	vec3 color = tex.rgb * tint.rgb;
	color *= 1.0 - skid * skid_darkening;
	color *= 1.0 - wet * wet_darkening;
	ALBEDO = color;
	ALPHA = alpha;
	vec4 orm = texture(orm_tex, UV);
	ROUGHNESS = mix(orm.g, 0.12, wet);
	METALLIC = orm.b;
	SPECULAR = 0.3;
	AO = orm.r;
	AO_LIGHT_AFFECT = 0.5;
	vec3 nm = texture(normal_tex, UV).xyz * 2.0 - 1.0;
	nm.xy *= normal_strength;
	nm.x -= slope * raised * 0.55;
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
