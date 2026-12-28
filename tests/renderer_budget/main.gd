extends Node3D

# Builds a synthetic 3D scene and prints one line of numbers about how much work the renderer does and how long it takes.
# The same scene runs in Forward+, Mobile and Compatibility, so the lines can be compared.
#
# Start (any renderer):  godot --rendering-method forward_plus --path tests/renderer_budget -- --scenario=many_meshes --count=4000
# Or all renderers and scenarios:  tools/godot-noa/renderer_budget.sh <godot-binary>
#
# User arguments (after "--"):
#   --scenario=<name>   many_meshes (default), same_mesh, lights, lights_moving, shadow_lights, transparent, multimesh, moving, mixed, materials
#   --count=<n>         number of objects or lights (default 2000)
#   --frames=<n>        frames to measure (default 120)
#   --warmup=<n>        frames to skip before measuring (default 90, shaders and pipelines compile there)
#   --size=<WxH>        window size (default 1280x720)
#   --sun-shadows       one directional light with 4 shadow cascades (default on, --no-sun-shadows to turn off)
#   --materials=<k>     for "materials": number of different materials, all with the same shader (default 1)
#   --textures=<t>      for "materials": textures per material, 0 to 3, each material gets its own (default 0)
#   --move=<percent>    percent of the objects that move every frame (default 0, "moving" uses 100)
#   --out=<file.png>    save a screenshot at the end
# Output: one line "BUDGET key=value ...". Times are milliseconds per frame. On a software Vulkan device (lavapipe) only the
# counts (objects, draw calls, primitives) and the CPU times mean something, not the GPU time.

var scenario := "many_meshes"
var count := 2000
var frames := 120
var warmup := 90
var sun_shadows := true
var move_percent := 0.0
var out := ""
var material_count := 1
var texture_count := 0
var camera: Camera3D
var movers: Array[Node3D] = []
var frame_index := 0
var cpu_sum := 0.0
var gpu_sum := 0.0
var setup_sum := 0.0
var wall_sum := 0.0
var draws_sum := 0.0
var objs_sum := 0.0
var prims_sum := 0.0
var sdraws_sum := 0.0
var sobjs_sum := 0.0
var cpu_max := 0.0
var vp: RID
var rng := RandomNumberGenerator.new()


func _ready() -> void:
	rng.seed = 12345
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--scenario="):
			scenario = a.substr(11)
		elif a.begins_with("--count="):
			count = int(a.substr(8))
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))
		elif a.begins_with("--warmup="):
			warmup = int(a.substr(9))
		elif a.begins_with("--move="):
			move_percent = float(a.substr(7))
		elif a == "--no-sun-shadows":
			sun_shadows = false
		elif a.begins_with("--materials="):
			material_count = int(a.substr(12))
		elif a.begins_with("--textures="):
			texture_count = int(a.substr(11))
		elif a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--size="):
			var p := a.substr(7).split("x")
			if p.size() == 2:
				get_window().size = Vector2i(int(p[0]), int(p[1]))
	if (scenario == "moving" or scenario == "lights_moving") and move_percent == 0.0:
		move_percent = 100.0
	_build_world()
	vp = get_viewport().get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(vp, true)


func _make_materials(n: int, transparent: bool) -> Array[Material]:
	var mats: Array[Material] = []
	for i in n:
		var m := StandardMaterial3D.new()
		m.albedo_color = Color.from_hsv(float(i) / n, 0.5, 0.85, 0.5 if transparent else 1.0)
		m.roughness = 0.3 + 0.7 * float(i % 4) / 4.0
		m.metallic = 0.5 if i % 3 == 0 else 0.0
		if transparent:
			m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
		mats.append(m)
	return mats


func _build_world() -> void:
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.5, 0.6, 0.7)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.4, 0.4, 0.45)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	camera = Camera3D.new()
	camera.far = 500.0
	camera.current = true
	add_child(camera)

	var ground := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(400, 400)
	ground.mesh = plane
	add_child(ground)

	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	sun.shadow_enabled = sun_shadows
	sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_4_SPLITS
	sun.directional_shadow_max_distance = 120.0
	add_child(sun)

	match scenario:
		"many_meshes":
			_scatter(count, 4, 8, false, true)
		"same_mesh":
			_scatter(count, 1, 1, false, true)
		"moving":
			_scatter(count, 4, 8, false, true)
		"transparent":
			_scatter(count, 2, 6, true, false)
		"multimesh":
			_multimesh(count)
		"materials":
			_materials(count)
		"mixed":
			_mixed(count)
		"lights", "lights_moving":
			_scatter(500, 4, 8, false, true)
			_lights(count, false)
		"shadow_lights":
			_scatter(500, 4, 8, false, true)
			_lights(count, true)
		_:
			push_error("unknown scenario " + scenario)
			get_tree().quit(2)


func _meshes() -> Array[Mesh]:
	var list: Array[Mesh] = []
	var s := SphereMesh.new()
	s.radius = 0.6
	s.height = 1.2
	s.radial_segments = 24
	s.rings = 12
	list.append(s)
	var b := BoxMesh.new()
	b.size = Vector3(1, 1.4, 1)
	list.append(b)
	var c := CylinderMesh.new()
	c.top_radius = 0.4
	c.bottom_radius = 0.6
	c.height = 1.4
	list.append(c)
	var t := TorusMesh.new()
	t.inner_radius = 0.3
	t.outer_radius = 0.7
	list.append(t)
	return list


func _scatter(n: int, mesh_kinds: int, material_kinds: int, transparent: bool, casts_shadow: bool) -> void:
	var meshes := _meshes()
	var mats := _make_materials(material_kinds, transparent)
	var side := int(ceil(sqrt(float(n))))
	var spacing := 2.2
	for i in n:
		var mi := MeshInstance3D.new()
		mi.mesh = meshes[i % mesh_kinds]
		mi.material_override = mats[(i / 3) % material_kinds]
		var x := (i % side - side / 2.0) * spacing
		var z := (i / side - side / 2.0) * spacing
		mi.position = Vector3(x, 0.7, z)
		mi.rotation.y = rng.randf() * TAU
		mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_ON if casts_shadow else GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		add_child(mi)
		if rng.randf() * 100.0 < move_percent:
			movers.append(mi)


func _multimesh(n: int) -> void:
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.mesh = _meshes()[0]
	mm.instance_count = n
	var side := int(ceil(sqrt(float(n))))
	for i in n:
		var x := (i % side - side / 2.0) * 1.6
		var z := (i / side - side / 2.0) * 1.6
		mm.set_instance_transform(i, Transform3D(Basis(), Vector3(x, 0.6, z)))
	var inst := MultiMeshInstance3D.new()
	inst.multimesh = mm
	inst.material_override = _make_materials(1, false)[0]
	add_child(inst)


func _lights(n: int, shadows: bool) -> void:
	var side := int(ceil(sqrt(float(n))))
	var spacing := 40.0 / side
	for i in n:
		var l := OmniLight3D.new()
		l.omni_range = 6.0
		l.light_color = Color.from_hsv(rng.randf(), 0.5, 1.0)
		l.light_energy = 1.5
		l.shadow_enabled = shadows
		l.position = Vector3((i % side - side / 2.0) * spacing, 2.0, (i / side - side / 2.0) * spacing)
		add_child(l)


func _process(delta: float) -> void:
	# Game time counted in frames, so two runs show the same picture and screenshots can be compared.
	var t := frame_index / 60.0
	var orbit := 0.15 * t
	camera.position = Vector3(sin(orbit) * 30.0, 14.0, cos(orbit) * 30.0)
	camera.look_at(Vector3(0, 0, 0))
	if not movers.is_empty():
		for m in movers:
			m.position.y = 0.7 + 0.4 * sin(t * 2.0 + m.position.x)
	frame_index += 1
	if frame_index <= warmup:
		return
	var cpu := RenderingServer.viewport_get_measured_render_time_cpu(vp)
	cpu_sum += cpu
	cpu_max = max(cpu_max, cpu)
	gpu_sum += RenderingServer.viewport_get_measured_render_time_gpu(vp)
	setup_sum += RenderingServer.get_frame_setup_time_cpu()
	wall_sum += delta * 1000.0
	var v := get_viewport()
	draws_sum += v.get_render_info(Viewport.RENDER_INFO_TYPE_VISIBLE, Viewport.RENDER_INFO_DRAW_CALLS_IN_FRAME)
	objs_sum += v.get_render_info(Viewport.RENDER_INFO_TYPE_VISIBLE, Viewport.RENDER_INFO_OBJECTS_IN_FRAME)
	prims_sum += v.get_render_info(Viewport.RENDER_INFO_TYPE_VISIBLE, Viewport.RENDER_INFO_PRIMITIVES_IN_FRAME)
	sdraws_sum += v.get_render_info(Viewport.RENDER_INFO_TYPE_SHADOW, Viewport.RENDER_INFO_DRAW_CALLS_IN_FRAME)
	sobjs_sum += v.get_render_info(Viewport.RENDER_INFO_TYPE_SHADOW, Viewport.RENDER_INFO_OBJECTS_IN_FRAME)
	if frame_index == warmup + frames:
		_finish()


func _finish() -> void:
	var n := float(frames)
	print("BUDGET renderer=%s scenario=%s count=%d frames=%d wall_ms=%.2f cpu_ms=%.2f cpu_max_ms=%.2f setup_ms=%.2f gpu_ms=%.2f draws=%d objects=%d prims=%d shadow_draws=%d shadow_objects=%d" % [
		RenderingServer.get_current_rendering_method(), scenario, count, frames, wall_sum / n, cpu_sum / n, cpu_max, setup_sum / n, gpu_sum / n,
		draws_sum / n, objs_sum / n, prims_sum / n, sdraws_sum / n, sobjs_sum / n])
	if out != "":
		get_viewport().get_texture().get_image().save_png(out)
	get_tree().quit()


# A scene with everything that can stop two objects from sharing a draw call: several meshes and materials, mirrored
# (negative scale) copies, alpha blending, omni and spot lights with and without shadows, so two renderer variants or
# settings can be compared picture by picture (--out=<file.png>).
func _mixed(n: int) -> void:
	var meshes := _meshes()
	var opaque := _make_materials(6, false)
	var alpha := _make_materials(3, true)
	var side := int(ceil(sqrt(float(n))))
	var spacing := 2.4
	for i in n:
		var mi := MeshInstance3D.new()
		mi.mesh = meshes[i % 4]
		var transparent := i % 7 == 0
		mi.material_override = alpha[(i / 5) % 3] if transparent else opaque[(i / 3) % 6]
		var x := (i % side - side / 2.0) * spacing
		var z := (i / side - side / 2.0) * spacing
		var b := Basis(Vector3.UP, float(i % 11) * 0.5)
		if i % 9 == 0:
			b = b.scaled(Vector3(-1, 1, 1))
		mi.transform = Transform3D(b, Vector3(x, 0.7, z))
		add_child(mi)
	for i in 24:
		var l: Light3D
		if i % 3 == 0:
			var sp := SpotLight3D.new()
			sp.spot_range = 9.0
			sp.spot_angle = 40.0
			sp.rotation_degrees = Vector3(-90, 0, 0)
			l = sp
		else:
			var om := OmniLight3D.new()
			om.omni_range = 7.0
			l = om
		l.light_color = Color.from_hsv(float(i) / 24.0, 0.6, 1.0)
		l.light_energy = 2.0
		l.shadow_enabled = i % 6 == 0
		l.position = Vector3((i % 6 - 2.5) * 6.0, 3.0, (i / 6 - 1.5) * 6.0)
		add_child(l)


# Many small objects of one mesh and one shader, spread over --materials different materials (and --textures own textures
# each). With one material equal objects can be drawn together; with many materials every draw binds another material.
# This is the case Unity's SRP Batcher is made for (same shader, different material data).
func _materials(n: int) -> void:
	var mesh := BoxMesh.new()
	mesh.size = Vector3(0.5, 0.5, 0.5)
	var mats: Array[Material] = []
	for k in material_count:
		var m := StandardMaterial3D.new()
		m.albedo_color = Color.from_hsv(float(k % 64) / 64.0, 0.6, 0.9)
		m.roughness = 0.2 + 0.6 * float(k % 5) / 5.0
		if texture_count > 0:
			m.albedo_texture = _tiny_texture(k, 0)
		if texture_count > 1:
			m.normal_enabled = true
			m.normal_texture = _tiny_texture(k, 1)
		if texture_count > 2:
			m.roughness_texture = _tiny_texture(k, 2)
		mats.append(m)
	var side := int(ceil(sqrt(float(n))))
	for i in n:
		var mi := MeshInstance3D.new()
		mi.mesh = mesh
		mi.material_override = mats[i % material_count]
		mi.position = Vector3((i % side - side / 2.0) * 0.8, 0.3, (i / side - side / 2.0) * 0.8)
		mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		add_child(mi)


func _tiny_texture(k: int, channel: int) -> ImageTexture:
	var img := Image.create(4, 4, false, Image.FORMAT_RGBA8)
	img.fill(Color.from_hsv(fposmod(float(k) * 0.37 + float(channel) * 0.2, 1.0), 0.5, 0.8))
	return ImageTexture.create_from_image(img)
