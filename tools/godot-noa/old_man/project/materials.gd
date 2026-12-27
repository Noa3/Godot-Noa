class_name OldManMaterials
extends RefCounted
## Material factories. "std" uses StandardMaterial3D only (the path tracer understands it fully, and the raster
## renderer shows the same thing). "noa" uses the fork's SkinMaterial / EyeMaterial / HairMaterial.

var assets_dir: String
var skin_info := {}
var compress := false
var cloth_normal := true
var eyelids := false   # EyeMaterial lid shading / corner tint / wet edge / cornea refraction (PR 634), off unless --eyelids
var tex_dir: String

func _init(p_dir: String) -> void:
	assets_dir = p_dir
	tex_dir = assets_dir.path_join("tex")
	if not FileAccess.file_exists(tex_dir.path_join("skin_info.json")):
		tex_dir = assets_dir  # flat layout
	var f := FileAccess.open(tex_dir.path_join("skin_info.json"), FileAccess.READ)
	if f:
		skin_info = JSON.parse_string(f.get_as_text())

func tex(file: String, mips := true, normal := false, bcs := 1.0, as_rgb := false, soften := 0) -> Texture2D:
	var path := tex_dir.path_join(file)
	var img := Image.load_from_file(path)
	if img == null:
		push_error("missing texture " + path)
		return null
	if img.get_format() == Image.FORMAT_L8 or img.get_format() == Image.FORMAT_LA8 or img.get_format() == Image.FORMAT_RGB8:
		if img.get_format() != Image.FORMAT_L8:
			img.convert(Image.FORMAT_RGB8)
	if as_rgb and img.get_format() != Image.FORMAT_RGB8:   # grey colour textures (cloth_albedo.png is 8-bit grey): do not rely on the driver's R8 swizzle and sRGB handling
		img.convert(Image.FORMAT_RGB8)
	if soften > 0:   # blur by 2^soften texels (halve soften times, then scale back up bilinearly): used for weight masks with a hard polygon edge
		var full := img.get_size()
		for _i in soften:
			img.resize(maxi(img.get_width() / 2, 2), maxi(img.get_height() / 2, 2), Image.INTERPOLATE_BILINEAR)
		img.resize(full.x, full.y, Image.INTERPOLATE_BILINEAR)
	if bcs != 1.0:
		img.convert(Image.FORMAT_RGB8)
		img.adjust_bcs(bcs, 1.0, 1.0)
	if mips:
		img.generate_mipmaps(normal)
	if compress and img.get_format() == Image.FORMAT_RGB8:
		img.compress(Image.COMPRESS_BPTC, Image.COMPRESS_SOURCE_NORMAL if normal else Image.COMPRESS_SOURCE_GENERIC)
	return ImageTexture.create_from_image(img)

func skin_std(opts: Dictionary) -> BaseMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_texture = tex("skin_albedo.png")
	var sk: float = opts.get("skinscale", 1.0)
	var ti: Color = opts.get("skintint", Color(0.98, 0.96, 0.96))
	m.albedo_color = ti * sk  # the SSS blur washes the colour out; Cycles' red radius keeps it
	m.roughness = 1.0
	if not opts.get("norough", false):
		m.roughness_texture = tex("skin_roughness.png", true, false, opts.get("rscale", 1.0))
	else:
		m.roughness = 0.6
	m.roughness_texture_channel = BaseMaterial3D.TEXTURE_CHANNEL_RED
	m.metallic_specular = opts.get("spec", 0.5)
	m.normal_enabled = true
	m.normal_texture = tex("skin_normal.png", true, true)
	m.normal_scale = opts.get("nscale", 1.0)
	m.ao_enabled = not opts.get("noao", false)
	m.ao_texture = tex("skin_ao.png")
	m.ao_texture_channel = BaseMaterial3D.TEXTURE_CHANNEL_RED
	m.ao_light_affect = 0.35
	m.detail_enabled = true
	m.detail_blend_mode = BaseMaterial3D.BLEND_MODE_MUL
	m.detail_mask = tex("skin_pore_mask.png")
	m.detail_normal = tex("skin_detail_normal.png", true, true)
	m.detail_uv_layer = BaseMaterial3D.DETAIL_UV_2
	var ds: float = skin_info.get("detail_scale", 30.0)
	m.uv2_scale = Vector3(ds, ds, 1.0)
	m.subsurf_scatter_enabled = true
	m.subsurf_scatter_skin_mode = true
	m.subsurf_scatter_strength = opts.get("sss", 0.4)
	m.subsurf_scatter_transmittance_enabled = opts.get("trans", true)
	m.subsurf_scatter_transmittance_color = Color(0.85, 0.2, 0.12)
	m.subsurf_scatter_transmittance_depth = 0.012
	m.subsurf_scatter_transmittance_boost = 0.2
	m.rim_enabled = true
	m.rim = opts.get("rim", 0.0)
	m.rim_tint = 0.4
	return m

func skin_noa(opts: Dictionary) -> Material:
	var m = ClassDB.instantiate("SkinMaterial")
	if m == null:
		push_warning("SkinMaterial missing, falling back to std")
		return skin_std(opts)
	m.set_shader_parameter("albedo", Color(1, 1, 1))
	m.set_shader_parameter("albedo_texture", tex("skin_albedo.png"))
	m.set_shader_parameter("normal_texture", tex("skin_normal.png", true, true))
	m.set_shader_parameter("ao_texture", tex("skin_ao.png"))
	m.set_shader_parameter("ao_tint", Color(0.92, 0.80, 0.76))  # cavities only slightly darker/redder: no painted lines in the wrinkles
	m.set_shader_parameter("roughness", 0.5)
	m.set_shader_parameter("detail_normal_texture", tex("skin_detail_normal.png", true, true))
	m.set_shader_parameter("detail_scale", skin_info.get("detail_scale", 30.0))
	m.set_shader_parameter("detail_strength", opts.get("detail", 0.55))   # 0.8 read as tree bark on the PC (forehead, shadow side)
	m.set_shader_parameter("sss_strength", opts.get("sss", 0.4))
	m.set_shader_parameter("fuzz", opts.get("fuzz", 0.1))
	# SkinMaterial v2 layers (each is skipped when the asset folder is older and lacks the file)
	if has_tex("skin_detail_normal_nose.png") and has_tex("skin_region.png"):
		m.set_shader_parameter("detail_normal_nose", tex("skin_detail_normal_nose.png", true, true))
		m.set_shader_parameter("detail_normal_forehead", tex("skin_detail_normal_fore.png", true, true))
		m.set_shader_parameter("detail_region", tex("skin_region.png"))
		m.set_shader_parameter("use_detail_regions", true)
		m.set_shader_parameter("micro_strength", opts.get("micro", 0.22))
	m.set_shader_parameter("roughness_texture", tex("skin_roughness.png"))
	m.set_shader_parameter("roughness_texture_weight", 1.0)
	m.set_shader_parameter("oil_strength", opts.get("oil", 0.22))
	if has_tex("skin_veins.png"):
		m.set_shader_parameter("vein_texture", tex("skin_veins.png"))
		m.set_shader_parameter("vein_strength", opts.get("veins", 0.35))
		m.set_shader_parameter("vein_relief", 0.30)   # veins mostly as slight relief, the colour part is soft and bluish
		m.set_shader_parameter("vein_color", Color(0.74, 0.82, 0.90))
		m.set_shader_parameter("vein_smoothing", 0.1)
		m.set_shader_parameter("capillary_strength", opts.get("caps", 0.7))
	if has_tex("skin_sss.png"):
		m.set_shader_parameter("sss_mask", tex("skin_sss.png"))
	return m

func has_tex(file: String) -> bool:
	return FileAccess.file_exists(tex_dir.path_join(file))

func eye_std(clearcoat := true) -> BaseMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_texture = tex("eye_albedo.png")
	m.roughness = 0.18
	m.clearcoat_enabled = clearcoat
	m.clearcoat = 1.0
	m.clearcoat_roughness = 0.03
	m.metallic_specular = 0.6
	return m

var eye_cornea_roughness := 0.04

func eye_noa() -> Material:
	var m = ClassDB.instantiate("EyeMaterial")
	if m == null:
		return eye_std()
	m.set_shader_parameter("iris_radius", 0.2034)
	m.set_shader_parameter("iris_texture", tex("eye_iris.png"))
	m.set_shader_parameter("iris_texture_amount", 1.0)
	m.set_shader_parameter("sclera_texture", tex("eye_sclera.png"))
	m.set_shader_parameter("sclera_color", Color(1, 1, 1))
	m.set_shader_parameter("pupil_size", 0.3)
	m.set_shader_parameter("redness", 0.35)
	m.set_shader_parameter("cornea_roughness", eye_cornea_roughness)   # the catchlight is the reflection of the softbox: a rougher cornea softens its edges
	if has_tex("eye_sclera_shade.png"):   # PR 659: multiplier map for the sclera (corners, upper-lid shade, vessels); older builds only log a note
		var has_param := false
		if m.shader != null:
			for u in m.shader.get_shader_uniform_list():
				if String(u["name"]) == "sclera_shade_texture":
					has_param = true
		if has_param:
			m.set_shader_parameter("sclera_shade_texture", tex("eye_sclera_shade.png", true, false, 1.0, true))
			m.set_shader_parameter("sclera_shade_strength", 1.0)
		else:
			print("OLDMAN note: this build's EyeMaterial has no sclera_shade_texture (PR 659), eye_sclera_shade.png is not used")
	if eyelids:   # values suggested by the engine thread; eye_forward +Z and eye_center origin fit our eye meshes
		m.set_shader_parameter("lid_shadow_strength", 1.0)
		m.set_shader_parameter("corner_tint_amount", 0.5)
		m.set_shader_parameter("wet_edge", 0.5)
		m.set_shader_parameter("cornea_refraction_index", 1.336)
	return m

func hair_std(color: Color, rough := 0.45) -> BaseMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_color = color
	m.roughness = rough
	m.cull_mode = BaseMaterial3D.CULL_DISABLED
	m.metallic_specular = 0.35
	m.disable_receive_shadows = true  # strand-on-strand shadows from the shadow map just make the mass dark and noisy
	m.emission_enabled = true  # white hair scatters light between strands: lift the dark side
	m.emission = color
	m.emission_energy_multiplier = 0.02
	m.diffuse_mode = BaseMaterial3D.DIFFUSE_LAMBERT_WRAP  # ribbons facing away from the light must not go black
	m.backlight_enabled = true
	m.backlight = color * 0.5
	return m

func plain(color: Color, rough: float, spec := 0.5) -> BaseMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_color = color
	m.roughness = rough
	m.metallic_specular = spec
	return m

func cloth() -> BaseMaterial3D:
	# Dark linen/wool shirt: rough, with a little rim for the fibre fuzz; a plain-weave texture when the asset folder has one (UV in metres, 2 cm tile).
	var m := plain(Color(0.22, 0.195, 0.17).linear_to_srgb() if has_tex("cloth_albedo.png") else Color(0.075, 0.068, 0.06), 0.95, 0.2)   # the dark plain colour is only a fallback; main.gd stops before when the texture is missing (--allow_fallbacks)   # given in linear, calibrated on the PC against the Cycles shirt (0.17 there): 0.07 came out 6x too dark on the RTX
	m.cull_mode = BaseMaterial3D.CULL_DISABLED
	m.rim_enabled = true
	m.rim = 0.4
	m.rim_tint = 0.2
	if has_tex("cloth_albedo.png"):
		m.albedo_texture = tex("cloth_albedo.png", true, false, 1.0, true)
		m.normal_enabled = cloth_normal
		m.normal_texture = tex("cloth_normal.png", true, true)
		m.normal_scale = 0.8
		m.uv1_scale = Vector3(50, 50, 1)
	return m

func teeth() -> BaseMaterial3D:
	var m := plain(Color(0.72, 0.64, 0.48), 0.28, 0.6)
	m.subsurf_scatter_enabled = true
	m.subsurf_scatter_strength = 0.3
	return m

func caruncle() -> BaseMaterial3D:
	var m := plain(Color(0.50, 0.25, 0.23), 0.22, 0.5)
	m.clearcoat_enabled = true
	m.clearcoat = 0.5
	return m

func mucosa() -> BaseMaterial3D:
	var m := plain(Color(0.42, 0.10, 0.09), 0.22, 0.6)
	m.subsurf_scatter_enabled = true
	m.subsurf_scatter_strength = 0.5
	return m

func wet_rim() -> BaseMaterial3D:
	# Tear meniscus / wet lid margin: pale pink, very smooth, clear coat.
	var m := plain(Color(0.62, 0.40, 0.36), 0.30, 0.4)
	m.clearcoat_enabled = false
	m.clearcoat_roughness = 0.03
	return m
