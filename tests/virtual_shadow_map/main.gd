extends Node3D

# The sun's virtual shadow map against the cascades, in Forward+.
#
# Near view: a row of thin slats stands on the ground and the sun lays their shadows down as stripes in front of the camera.
# The stripes are finer than a texel of the first cascade, so the contrast of the stripes ("modulation") tells how fine the
# shadow is: 0 = no stripes, 1 = black and white. Far view: houses and a long wall up to 80 m, to see the clip levels in the distance.
#
#   godot --path tests/virtual_shadow_map --rendering-method forward_plus -- --vsm=1 --view=near --out=/tmp/vsm_near
#
# User arguments (after "--"):
#   --vsm=0|1         use the virtual shadow map (default 0)
#   --view=near|far   (default near)
#   --pool=<MB>       size of the page pool (default 64)
#   --marking=0|1     find the pages in the depth buffer (default 1)
#   --layer=0|1       keep the still casters of pages that also hold moving ones (default 1)
#   --frames=<n>      frames to wait before the measurement (default 90)
#   --move=<m>        the camera walks this far sideways per frame (default 0)
#   --mover=0|1       a box moves through the near view all the time (default 0)
#   --slat=<mm>       width of a slat; the gap between slats is the same (default 8)
#   --out=<prefix>    save <prefix>.png
# Prints "VSM_TEST view=.. vsm=.. modulation=.. median_ms=.. draw_calls=.. tex_mem_mb=..".

var vsm := false
var view := "near"
var pool_mb := 64
var marking := true
var layer := true
var frames := 90
var move := 0.0
var mover := false
var slat_mm := 8.0
var out := ""

var sun: DirectionalLight3D
var cam: Camera3D
var mover_node: MeshInstance3D

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--vsm="):
			vsm = a.substr(6) == "1"
		elif a.begins_with("--view="):
			view = a.substr(7)
		elif a.begins_with("--pool="):
			pool_mb = int(a.substr(7))
		elif a.begins_with("--marking="):
			marking = a.substr(10) == "1"
		elif a.begins_with("--layer="):
			layer = a.substr(8) == "1"
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))
		elif a.begins_with("--move="):
			move = float(a.substr(7))
		elif a.begins_with("--mover="):
			mover = a.substr(8) == "1"
		elif a.begins_with("--slat="):
			slat_mm = float(a.substr(7))
		elif a.begins_with("--out="):
			out = a.substr(6)
	ProjectSettings.set_setting("rendering/lights_and_shadows/directional_shadow/virtual/enabled", vsm)
	ProjectSettings.set_setting("rendering/lights_and_shadows/directional_shadow/virtual/pool_size_mb", pool_mb)
	ProjectSettings.set_setting("rendering/lights_and_shadows/directional_shadow/virtual/depth_marking", marking)
	ProjectSettings.set_setting("rendering/lights_and_shadows/directional_shadow/virtual/static_layer", layer)
	_build()
	await _run()
	get_tree().quit()

func _box(size: Vector3, pos: Vector3, color: Color) -> MeshInstance3D:
	var m := MeshInstance3D.new()
	var b := BoxMesh.new()
	b.size = size
	m.mesh = b
	var mat := StandardMaterial3D.new()
	mat.albedo_color = color
	m.material_override = mat
	m.position = pos
	add_child(m)
	return m

func _build() -> void:
	var env := WorldEnvironment.new()
	env.environment = Environment.new()
	env.environment.background_mode = Environment.BG_COLOR
	env.environment.background_color = Color(0.5, 0.6, 0.8)
	env.environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.environment.ambient_light_color = Color(0.5, 0.6, 0.8)
	env.environment.ambient_light_energy = 0.15
	add_child(env)

	sun = DirectionalLight3D.new()
	sun.shadow_enabled = true
	sun.light_energy = 1.2
	add_child(sun)
	sun.look_at_from_position(Vector3(0, 10, -10), Vector3.ZERO) # Shines along +z, 45 degrees down.

	_box(Vector3(600, 0.2, 600), Vector3(0, -0.1, 0), Color(0.8, 0.8, 0.8))

	cam = Camera3D.new()
	cam.far = 500.0
	add_child(cam)
	cam.current = true

	if view == "near":
		var width := slat_mm / 1000.0
		for i in range(-40, 41):
			_box(Vector3(width, 0.3, 0.05), Vector3(i * width * 2.0, 0.15, 0.0), Color(0.3, 0.3, 0.3))
		cam.position = Vector3(0, 0.45, 0.75)
		cam.look_at(Vector3(0, 0, 0.15))
	else:
		for i in 12:
			_box(Vector3(6, 4 + (i % 3) * 2, 6), Vector3(-30 + i * 6, 3 + (i % 3), -10 - i * 6.5), Color(0.7, 0.5, 0.4))
		_box(Vector3(80, 3, 0.4), Vector3(0, 1.5, -85), Color(0.5, 0.5, 0.6))
		for i in 30:
			_box(Vector3(0.1, 1.2, 0.1), Vector3(-3 + (i % 6) * 1.0, 0.6, 3 - (i / 6) * 1.0), Color(0.3, 0.2, 0.2))
		cam.position = Vector3(0, 2.0, 8)
		cam.look_at(Vector3(0, 1.5, -40))

	if mover:
		mover_node = _box(Vector3(0.08, 0.25, 0.08), Vector3(-0.3, 0.125, 0.05), Color(0.8, 0.2, 0.2))

func _luma(c: Color) -> float:
	return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b

# The contrast of the stripes: along a line on the ground across the slats' shadows.
func _modulation(img: Image) -> float:
	var vp_size := Vector2(img.get_size())
	var values: Array[float] = []
	var half := 0.4
	var steps := 400
	for i in steps:
		var p := Vector3(-half + 2.0 * half * float(i) / float(steps - 1), 0.0, 0.12)
		if cam.is_position_behind(p):
			continue
		var s := cam.unproject_position(p)
		if s.x < 1 or s.y < 1 or s.x > vp_size.x - 2 or s.y > vp_size.y - 2:
			continue
		values.append(_luma(img.get_pixelv(Vector2i(s))))
	if values.size() < 20:
		return -1.0
	var lo := 1e9
	var hi := -1e9
	for v in values:
		lo = minf(lo, v)
		hi = maxf(hi, v)
	return (hi - lo) / maxf(hi + lo, 1e-6)

func _run() -> void:
	var vp := get_viewport().get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(vp, true)
	var times: Array[float] = []
	var calls := 0
	for f in frames:
		if move != 0.0:
			cam.position.x += move
		if mover_node != null:
			mover_node.position.x = sin(f * 0.15) * 0.3
		var t := Time.get_ticks_usec()
		await RenderingServer.frame_post_draw
		if f >= 30:
			times.append((Time.get_ticks_usec() - t) / 1000.0)
		calls = int(RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME))
	var img := get_viewport().get_texture().get_image()
	if out != "":
		img.save_png(out + ".png")
	times.sort()
	var rd := RenderingServer.get_rendering_device()
	var tex_mb := (rd.get_memory_usage(RenderingDevice.MEMORY_TEXTURES) / 1048576.0) if rd else 0.0
	var modulation := _modulation(img) if view == "near" else -1.0
	print("VSM_TEST view=%s vsm=%d modulation=%.3f median_ms=%.2f draw_calls=%d tex_mem_mb=%.1f" % [view, int(vsm), modulation, times[times.size() / 2], calls, tex_mb])
