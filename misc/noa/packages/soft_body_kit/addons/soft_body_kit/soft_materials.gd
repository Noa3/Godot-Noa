class_name SoftMaterials
extends RefCounted
## Makes the materials of a soft mesh: the material that the mesh had, extended with the vertex
## displacement of the soft regions.

const INCLUDE_PATH := "res://addons/soft_body_kit/shaders/soft_displace.gdshaderinc"
const SKIN_SHADER_PATH := "res://addons/soft_body_kit/shaders/soft_skin.gdshader"
const MARKER := "soft_atlas"


## Returns a ShaderMaterial for a surface whose material was [param source] (may be null): a
## StandardMaterial3D or ORMMaterial3D is converted with all its settings, a ShaderMaterial that
## already includes soft_displace.gdshaderinc is copied, anything else becomes the plain skin
## material of the kit. [param convert] = false always gives the plain skin material.
static func make(source: Material, convert := true) -> ShaderMaterial:
	if convert and source is BaseMaterial3D:
		var converted := _convert_base_material(source as BaseMaterial3D)
		if converted != null:
			return converted
	if convert and source is ShaderMaterial:
		var shader_material := source as ShaderMaterial
		if shader_material.shader != null and shader_material.shader.code.contains(MARKER):
			return shader_material.duplicate() as ShaderMaterial
	var material := ShaderMaterial.new()
	material.shader = load(SKIN_SHADER_PATH)
	if source is BaseMaterial3D:
		var base := source as BaseMaterial3D
		material.set_shader_parameter("albedo", base.albedo_color)
		if base.albedo_texture != null:
			material.set_shader_parameter("albedo_texture", base.albedo_texture)
		material.set_shader_parameter("roughness", base.roughness)
		material.set_shader_parameter("metallic", base.metallic)
	return material


## Sets the atlas of the displacement on a material made by [method make].
static func connect_atlas(material: ShaderMaterial, atlas: Texture3D, atlas_size: Vector3i) -> void:
	material.set_shader_parameter("soft_atlas", atlas)
	material.set_shader_parameter("soft_atlas_size", Vector3(atlas_size))
	material.set_shader_parameter("soft_amount", 1.0)


## Builds a shader from the common settings of a StandardMaterial3D or ORMMaterial3D: albedo (colour,
## texture), metallic, roughness (with texture channels), normal map, emission, ambient occlusion, UV
## scale and offset, cull mode, unshaded, alpha scissor and alpha blending. Settings that are not
## listed are ignored; for those, make the shader yourself and include soft_displace.gdshaderinc
## (the editor can turn a material into a ShaderMaterial with "Convert to ShaderMaterial").
static func _convert_base_material(source: BaseMaterial3D) -> ShaderMaterial:
	var include: ShaderInclude = load(INCLUDE_PATH)
	if include == null:
		return null
	var modes: PackedStringArray = ["diffuse_burley", "specular_schlick_ggx"]
	match source.cull_mode:
		BaseMaterial3D.CULL_DISABLED:
			modes.append("cull_disabled")
		BaseMaterial3D.CULL_FRONT:
			modes.append("cull_front")
		_:
			modes.append("cull_back")
	if source.shading_mode == BaseMaterial3D.SHADING_MODE_UNSHADED:
		modes.append("unshaded")
	if source.transparency == BaseMaterial3D.TRANSPARENCY_ALPHA:
		modes.append("blend_mix")
	var uniforms := PackedStringArray()
	var fragment := PackedStringArray()
	var values := {}
	uniforms.append("uniform vec4 albedo : source_color = vec4(1.0);")
	uniforms.append("uniform vec3 uv1_scale = vec3(1.0);")
	uniforms.append("uniform vec3 uv1_offset = vec3(0.0);")
	uniforms.append("uniform float metallic : hint_range(0.0, 1.0) = 0.0;")
	uniforms.append("uniform float roughness : hint_range(0.0, 1.0) = 1.0;")
	uniforms.append("uniform float specular : hint_range(0.0, 1.0) = 0.5;")
	values["albedo"] = source.albedo_color
	values["uv1_scale"] = source.uv1_scale
	values["uv1_offset"] = source.uv1_offset
	values["metallic"] = source.metallic
	values["roughness"] = source.roughness
	values["specular"] = source.metallic_specular
	fragment.append("\tvec2 uv = UV * uv1_scale.xy + uv1_offset.xy;")
	fragment.append("\tvec4 albedo_sample = albedo;")
	if source.albedo_texture != null:
		uniforms.append("uniform sampler2D albedo_texture : source_color, filter_linear_mipmap, repeat_enable;")
		values["albedo_texture"] = source.albedo_texture
		fragment.append("\talbedo_sample *= texture(albedo_texture, uv);")
	fragment.append("\tALBEDO = albedo_sample.rgb;")
	if source.transparency != BaseMaterial3D.TRANSPARENCY_DISABLED:
		fragment.append("\tALPHA = albedo_sample.a;")
		if source.transparency == BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR:
			uniforms.append("uniform float alpha_scissor_threshold : hint_range(0.0, 1.0) = 0.5;")
			values["alpha_scissor_threshold"] = source.alpha_scissor_threshold
			fragment.append("\tALPHA_SCISSOR_THRESHOLD = alpha_scissor_threshold;")
	var metallic_expression := "metallic"
	if source.metallic_texture != null:
		uniforms.append("uniform sampler2D metallic_texture : hint_default_white, filter_linear_mipmap, repeat_enable;")
		uniforms.append("uniform vec4 metallic_channel = vec4(1.0, 0.0, 0.0, 0.0);")
		values["metallic_texture"] = source.metallic_texture
		values["metallic_channel"] = _channel(source.metallic_texture_channel)
		metallic_expression = "metallic * dot(texture(metallic_texture, uv), metallic_channel)"
	var roughness_expression := "roughness"
	if source.roughness_texture != null:
		uniforms.append("uniform sampler2D roughness_texture : hint_roughness_r, filter_linear_mipmap, repeat_enable;")
		uniforms.append("uniform vec4 roughness_channel = vec4(1.0, 0.0, 0.0, 0.0);")
		values["roughness_texture"] = source.roughness_texture
		values["roughness_channel"] = _channel(source.roughness_texture_channel)
		roughness_expression = "roughness * dot(texture(roughness_texture, uv), roughness_channel)"
	fragment.append("\tMETALLIC = %s;" % metallic_expression)
	fragment.append("\tROUGHNESS = %s;" % roughness_expression)
	fragment.append("\tSPECULAR = specular;")
	if source.normal_enabled and source.normal_texture != null:
		uniforms.append("uniform sampler2D normal_texture : hint_roughness_normal, filter_linear_mipmap, repeat_enable;")
		uniforms.append("uniform float normal_scale : hint_range(-16.0, 16.0) = 1.0;")
		values["normal_texture"] = source.normal_texture
		values["normal_scale"] = source.normal_scale
		fragment.append("\tNORMAL_MAP = texture(normal_texture, uv).rgb;")
		fragment.append("\tNORMAL_MAP_DEPTH = normal_scale;")
	if source.emission_enabled:
		uniforms.append("uniform vec4 emission : source_color = vec4(0.0);")
		uniforms.append("uniform float emission_energy = 1.0;")
		values["emission"] = source.emission
		values["emission_energy"] = source.emission_energy_multiplier
		var emission_line := "\tEMISSION = emission.rgb * emission_energy"
		if source.emission_texture != null:
			uniforms.append("uniform sampler2D emission_texture : source_color, filter_linear_mipmap, repeat_enable;")
			values["emission_texture"] = source.emission_texture
			emission_line += " * texture(emission_texture, uv).rgb"
		fragment.append(emission_line + ";")
	if source.ao_enabled and source.ao_texture != null:
		uniforms.append("uniform sampler2D ao_texture : hint_default_white, filter_linear_mipmap, repeat_enable;")
		uniforms.append("uniform vec4 ao_channel = vec4(1.0, 0.0, 0.0, 0.0);")
		uniforms.append("uniform float ao_light_affect : hint_range(0.0, 1.0) = 0.0;")
		values["ao_texture"] = source.ao_texture
		values["ao_channel"] = _channel(source.ao_texture_channel)
		values["ao_light_affect"] = source.ao_light_affect
		fragment.append("\tAO = dot(texture(ao_texture, uv), ao_channel);")
		fragment.append("\tAO_LIGHT_AFFECT = ao_light_affect;")
	var code := "shader_type spatial;\nrender_mode %s;\n\n%s\n%s\n\nvoid vertex() {\n\tsoft_displace(VERTEX, NORMAL, CUSTOM0, CUSTOM1);\n}\n\nvoid fragment() {\n%s\n}\n" % [
			", ".join(modes), _without_includes(include.code), "\n".join(uniforms), "\n".join(fragment)]
	var shader := Shader.new()
	shader.code = code
	var material := ShaderMaterial.new()
	material.shader = shader
	for key: String in values:
		material.set_shader_parameter(key, values[key])
	material.render_priority = source.render_priority
	return material


static func _channel(channel: int) -> Color:
	match channel:
		BaseMaterial3D.TEXTURE_CHANNEL_GREEN:
			return Color(0, 1, 0, 0)
		BaseMaterial3D.TEXTURE_CHANNEL_BLUE:
			return Color(0, 0, 1, 0)
		BaseMaterial3D.TEXTURE_CHANNEL_ALPHA:
			return Color(0, 0, 0, 1)
		BaseMaterial3D.TEXTURE_CHANNEL_GRAYSCALE:
			return Color(0.299, 0.587, 0.114, 0)
		_:
			return Color(1, 0, 0, 0)


static func _without_includes(code: String) -> String:
	var lines := PackedStringArray()
	for line in code.split("\n"):
		if not line.strip_edges().begins_with("#include"):
			lines.append(line)
	return "\n".join(lines)
