extends Node3D

# The Foto-Raum scene for Godot: builds scene.json (the same file the Blender reference uses), renders it, saves a
# PNG and a small JSON file with frame times, and quits.
#
# User arguments (after "--"):
#   --mode=default|preset|pt   what to render; the project settings come from make_project.py, this only adds the
#                              Environment part (default: nothing, preset: the photo look environment, pt: path tracing)
#   --out=<file.png>           where to save (default user://photo_room.png); frame times go to <file>.json
#   --frames=<n>               at least this many frames before the picture (default 150; 600 for pt). The picture is taken
#                              only when the renderer is ready (no shader still compiling in the background, for pt also
#                              no ray tracing shader pending) for 30 frames in a row, so it never shows a placeholder look
#   --level=<1..4>             force RenderQuality.set_level() (Low..Ultra), to measure a level on any card
#   --look                     AgX tone mapping and glow, for the side-by-side picture (default: linear, for numbers)
#   --pt-samples=<n>           path tracing samples per pixel (default: the photo look environment's value)
#   --calibrate                white plane under the sun, no ambient light: the picture shows light energy 1

# The frame times and the picture come from the last frames, taken once the renderer has been ready for that many.
const MEASURED_FRAMES := 30
const MAX_FRAMES := 20000

const PRESET_PROPERTIES := [
	"sdfgi_enabled", "sdfgi_use_occlusion", "sdfgi_min_cell_size", "ssr_enabled",
	"ssao_enabled", "ssao_method", "ssao_radius", "ssao_intensity", "ssil_enabled",
	"pathtracing_samples_per_pixel", "pathtracing_max_bounces",
]

var mode := "default"
var out_path := "user://photo_room.png"
var total_frames := 150
var forced_level := 0
var look := false
var pt_samples := 0
var calibrate := false

var _scene: Dictionary
var _frame := 0
var _ready_frames := 0
var _gave_up := false
var _gpu_ms: Array[float] = []
var _wall_ms: Array[float] = []
var _viewport_rid: RID


func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--mode="):
			mode = a.substr(7)
		elif a.begins_with("--out="):
			out_path = a.substr(6)
		elif a.begins_with("--frames="):
			total_frames = int(a.substr(9))
		elif a.begins_with("--level="):
			forced_level = int(a.substr(8))
		elif a.begins_with("--pt-samples="):
			pt_samples = int(a.substr(13))
		elif a == "--look":
			look = true
		elif a == "--calibrate":
			calibrate = true
	var f := FileAccess.open("res://scene.json", FileAccess.READ)
	_scene = JSON.parse_string(f.get_as_text())
	if forced_level > 0 and Engine.has_singleton("RenderQuality"):
		Engine.get_singleton("RenderQuality").set_level(forced_level)
	if calibrate:
		_build_calibration()
	else:
		_build_scene()
	_viewport_rid = get_viewport().get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(_viewport_rid, true)


# scene.json holds linear colors (Blender takes them as they are). Godot reads a Color property as sRGB and converts it to linear
# itself (sky, albedo, light color), so the value is converted the other way first. Textures are sRGB in both engines.
func _c(a: Array) -> Color:
	return Color(a[0], a[1], a[2]).linear_to_srgb()


func _v(a: Array) -> Vector3:
	return Vector3(a[0], a[1], a[2])


func _make_environment() -> Environment:
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = _c(_scene["sky"]["color"])
	env.background_energy_multiplier = _scene["sky"]["energy"]
	env.ambient_light_source = Environment.AMBIENT_SOURCE_BG
	env.reflected_light_source = Environment.REFLECTION_SOURCE_BG
	env.tonemap_mode = Environment.TONE_MAPPER_AGX if look else Environment.TONE_MAPPER_LINEAR
	if mode == "preset" or mode == "pt":
		# The same properties the New Project dialog writes into default_env.tres (extract_photo_look.py reads them from the C++ source).
		var ref := load("res://photo_look_env.tres") as Environment
		if ref:
			for p in PRESET_PROPERTIES:
				env.set(p, ref.get(p))
		else:
			push_error("photo_look_env.tres is missing: run make_project.py")
	if look:
		env.glow_enabled = true
		env.glow_intensity = 0.35
		env.glow_bloom = 0.02
		env.glow_hdr_threshold = 1.1
	if mode == "pt":
		env.pathtracing_enabled = true
		# Samples and bounces come from the photo look environment, like in a new project; --pt-samples overrides the samples.
		if pt_samples > 0:
			env.pathtracing_samples_per_pixel = pt_samples
		env.pathtracing_denoiser = RenderingServer.PT_DENOISER_BUILTIN
		# Everything above is the same, the path tracer replaces SDFGI, SSAO and SSR.
		env.sdfgi_enabled = false
		env.ssao_enabled = false
		env.ssil_enabled = false
		env.ssr_enabled = false
	return env


func _load_texture(path: String) -> ImageTexture:
	var img := Image.load_from_file(path)
	if img == null:
		push_error("cannot load " + path)
		return null
	img.generate_mipmaps()
	return ImageTexture.create_from_image(img)


func _make_material(spec: Dictionary) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	if spec.has("poly_haven"):
		var asset: String = spec["poly_haven"]
		m.albedo_texture = _load_texture("res://assets/%s_diff_1k.jpg" % asset)
		m.albedo_color = _c(spec["tint"])
		m.roughness_texture = _load_texture("res://assets/%s_rough_1k.jpg" % asset)
		m.roughness_texture_channel = BaseMaterial3D.TEXTURE_CHANNEL_RED
		m.roughness = spec.get("roughness_scale", 1.0)
		m.uv1_triplanar = true
		m.uv1_world_triplanar = true
		var s := 1.0 / float(spec["tile_metres"])
		m.uv1_scale = Vector3(s, s, s)
		m.uv1_triplanar_sharpness = 32.0
		m.texture_filter = BaseMaterial3D.TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC
	else:
		m.albedo_color = _c(spec["color"])
		m.metallic = spec.get("metallic", 0.0)
		m.roughness = spec["roughness"]
	return m


func _build_scene() -> void:
	var we := WorldEnvironment.new()
	we.environment = _make_environment()
	add_child(we)

	var materials := {}
	for key in _scene["materials"]:
		materials[key] = _make_material(_scene["materials"][key])
	for b in _scene["boxes"]:
		var mi := MeshInstance3D.new()
		var mesh := BoxMesh.new()
		mesh.size = _v(b["size"])
		mi.mesh = mesh
		mi.material_override = materials[b["material"]]
		mi.position = _v(b["center"])
		mi.name = b["name"]
		add_child(mi)
	for s in _scene["spheres"]:
		var mi := MeshInstance3D.new()
		var mesh := SphereMesh.new()
		mesh.radius = s["radius"]
		mesh.height = 2.0 * s["radius"]
		mesh.radial_segments = 96
		mesh.rings = 48
		mi.mesh = mesh
		mi.material_override = materials[s["material"]]
		mi.position = _v(s["center"])
		mi.name = s["name"]
		add_child(mi)

	var sun_spec: Dictionary = _scene["sun"]
	var sun := DirectionalLight3D.new()
	sun.light_energy = sun_spec["energy"]
	sun.light_color = _c(sun_spec["color"])
	sun.light_angular_distance = sun_spec["angle_degrees"]
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = sun_spec["shadow_max_distance"]
	add_child(sun)
	sun.look_at_from_position(Vector3.ZERO, _v(sun_spec["direction"]))

	var cam_spec: Dictionary = _scene["camera"]
	var cam := Camera3D.new()
	cam.fov = cam_spec["fov_vertical_degrees"]
	cam.keep_aspect = Camera3D.KEEP_HEIGHT
	cam.near = 0.05
	cam.far = 5000.0
	add_child(cam)
	cam.look_at_from_position(_v(cam_spec["position"]), _v(cam_spec["look_at"]))
	cam.make_current()
	if mode == "pt":
		RenderingServer.set_raytracing_mode(RenderingServer.RAYTRACING_MODE_PATHTRACED)


func _build_calibration() -> void:
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color.BLACK
	env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	env.reflected_light_source = Environment.REFLECTION_SOURCE_DISABLED
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var mi := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(10, 10)
	mi.mesh = plane
	var m := StandardMaterial3D.new()
	m.albedo_color = Color.WHITE
	m.roughness = 1.0
	m.metallic_specular = 0.0
	mi.material_override = m
	add_child(mi)
	var sun := DirectionalLight3D.new()
	sun.light_energy = 1.0
	add_child(sun)
	sun.look_at_from_position(Vector3.ZERO, Vector3(0, -1, 0), Vector3(0, 0, 1))
	var cam := Camera3D.new()
	add_child(cam)
	cam.look_at_from_position(Vector3(0, 3, 0), Vector3.ZERO, Vector3(0, 0, -1))
	cam.make_current()


func _is_renderer_ready() -> bool:
	if RenderingServer.get_rendering_not_ready_reasons() != 0:
		return false
	# Ray tracing hit shaders compile in the background and until they are done a path traced picture shows the plain look.
	if RenderingServer.has_method("get_raytracing_pending_shader_count") and RenderingServer.get_raytracing_pending_shader_count() > 0:
		return false
	return true


func _process(delta: float) -> void:
	_frame += 1
	_wall_ms.append(delta * 1000.0)
	_gpu_ms.append(RenderingServer.viewport_get_measured_render_time_gpu(_viewport_rid))
	if _wall_ms.size() > MEASURED_FRAMES:
		_wall_ms.pop_front()
		_gpu_ms.pop_front()
	_ready_frames = _ready_frames + 1 if _is_renderer_ready() else 0
	if _frame >= total_frames and _ready_frames >= MEASURED_FRAMES:
		_finish()
	elif _frame >= MAX_FRAMES:
		_gave_up = true
		push_error("Photo room: the renderer was not ready after %d frames, the picture is not valid" % MAX_FRAMES)
		_finish()


func _mean(a: Array[float]) -> float:
	if a.is_empty():
		return 0.0
	var s := 0.0
	for x in a:
		s += x
	return s / a.size()


func _finish() -> void:
	set_process(false)
	var img := get_viewport().get_texture().get_image()
	img.save_png(out_path)
	if calibrate:
		var c := img.get_pixel(img.get_width() / 2, img.get_height() / 2)
		print("CALIBRATE light energy 1.0, white plane -> pixel sRGB %.4f, linear %.4f" % [c.r, c.srgb_to_linear().r])
	var stats := {
		"mode": mode,
		"frames": _frame,
		"valid": not _gave_up,
		"gpu_ms": snappedf(_mean(_gpu_ms), 0.001),
		"wall_ms": snappedf(_mean(_wall_ms), 0.001),
		"adapter": RenderingServer.get_video_adapter_name(),
		"renderer": RenderingServer.get_current_rendering_method(),
		"level": Engine.get_singleton("RenderQuality").get_level() if Engine.has_singleton("RenderQuality") else -1,
	}
	var f := FileAccess.open(out_path.get_basename() + ".json", FileAccess.WRITE)
	f.store_string(JSON.stringify(stats, "\t"))
	f.close()
	print("PHOTO-ROOM wrote ", out_path, " ", stats)
	get_tree().quit()
