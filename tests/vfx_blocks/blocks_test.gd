# Builds particle shaders from the VFX Graph block nodes and checks what the particles do.
#   godot --path tests/vfx_blocks -- [--out=/tmp/vfx_blocks.png]
extends Node3D

const LIFETIME := 1.5
var cases: Array = []
var frames := 0
var out_path := "/tmp/vfx_blocks.png"

func _make_case(shader: VisualShader, x: float, label: String) -> void:
	var p := GPUParticles3D.new()
	p.amount = 300
	p.lifetime = LIFETIME
	p.explosiveness = 0.0
	p.visibility_aabb = AABB(Vector3(-10, -10, -10), Vector3(20, 20, 20))
	var mat := ShaderMaterial.new()
	mat.shader = shader
	p.process_material = mat
	var mesh := QuadMesh.new()
	mesh.size = Vector2(0.12, 0.12)
	var dm := StandardMaterial3D.new()
	dm.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	dm.albedo_color = Color(1, 1, 0.3)
	mesh.material = dm
	p.draw_pass_1 = mesh
	p.position = Vector3(x, 0, 0)
	add_child(p)
	cases.append({"node": p, "label": label, "x": x})

func _new_shader() -> VisualShader:
	var s := VisualShader.new()
	s.mode = Shader.MODE_PARTICLES
	return s

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out_path = a.substr(6)
	# A: sphere position, spherical velocity.
	var sa := _new_shader()
	var sphere := VisualShaderNodeVFXSetPositionSphere.new()
	sa.add_node(VisualShader.TYPE_START, sphere, Vector2(-400, 0), 2)
	var vel := VisualShaderNodeVFXVelocityFromDirectionSpeedSpherical.new()
	sa.add_node(VisualShader.TYPE_START, vel, Vector2(-200, 0), 3)
	var o := sa.get_node(VisualShader.TYPE_START, 0) as VisualShaderNodeParticleOutput
	sa.connect_nodes(VisualShader.TYPE_START, 2, 0, 3, 0)
	sa.connect_nodes(VisualShader.TYPE_START, 2, 0, 0, 4)
	sa.connect_nodes(VisualShader.TYPE_START, 3, 0, 0, 1)
	sphere.set_input_port_default_value(1, 0.5)
	vel.set_input_port_default_value(2, 0.3)
	vel.set_input_port_default_value(3, 0.6)
	_make_case(sa, -4.5, "sphere + spherical velocity")

	# B: cone position and an upward velocity from its direction.
	var sb := _new_shader()
	var cone := VisualShaderNodeVFXSetPositionCone.new()
	sb.add_node(VisualShader.TYPE_START, cone, Vector2(-400, 0), 2)
	var up := VisualShaderNodeVec3Constant.new()
	up.constant = Vector3(0, 2, 0)
	sb.add_node(VisualShader.TYPE_START, up, Vector2(-400, 200), 3)
	var ob := sb.get_node(VisualShader.TYPE_START, 0) as VisualShaderNodeParticleOutput
	sb.connect_nodes(VisualShader.TYPE_START, 2, 0, 0, 4)
	sb.connect_nodes(VisualShader.TYPE_START, 3, 0, 0, 1)
	cone.set_input_port_default_value(1, 0.2)
	cone.set_input_port_default_value(2, 1.0)
	cone.set_input_port_default_value(3, 1.0)
	_make_case(sb, -1.5, "cone position, velocity up")

	# C: box position, falling, bouncing on a plane at y = -1.
	var sc := _new_shader()
	var box := VisualShaderNodeVFXSetPositionBox.new()
	sc.add_node(VisualShader.TYPE_START, box, Vector2(-400, 0), 2)
	var down := VisualShaderNodeVec3Constant.new()
	down.constant = Vector3(0, -3, 0)
	sc.add_node(VisualShader.TYPE_START, down, Vector2(-400, 200), 3)
	var oc := sc.get_node(VisualShader.TYPE_START, 0) as VisualShaderNodeParticleOutput
	sc.connect_nodes(VisualShader.TYPE_START, 2, 0, 0, 4)
	sc.connect_nodes(VisualShader.TYPE_START, 3, 0, 0, 1)
	box.set_input_port_default_value(1, Vector3(1.5, 0.2, 0.2))
	var plane := VisualShaderNodeVFXCollisionPlane.new()
	sc.add_node(VisualShader.TYPE_PROCESS, plane, Vector2(-400, 0), 2)
	var pc := sc.get_node(VisualShader.TYPE_PROCESS, 0) as VisualShaderNodeParticleOutput
	sc.connect_nodes(VisualShader.TYPE_PROCESS, 2, 0, 0, 1)
	plane.set_input_port_default_value(2, Vector3(0, -1, 0))
	plane.set_input_port_default_value(4, 0.8)
	_make_case(sc, 1.5, "plane collision at y=-1")
	if OS.get_cmdline_user_args().has("--dump"):
		print("SHADER C:\n", sc.code)

	# D: sphere velocity outward, killed outside a box of 1.5.
	var sd := _new_shader()
	var sph2 := VisualShaderNodeVFXSetPositionSphere.new()
	sd.add_node(VisualShader.TYPE_START, sph2, Vector2(-400, 0), 2)
	var vel2 := VisualShaderNodeVFXVelocityFromDirectionSpeedSpherical.new()
	sd.add_node(VisualShader.TYPE_START, vel2, Vector2(-200, 0), 3)
	var od := sd.get_node(VisualShader.TYPE_START, 0) as VisualShaderNodeParticleOutput
	sd.connect_nodes(VisualShader.TYPE_START, 2, 0, 3, 0)
	sd.connect_nodes(VisualShader.TYPE_START, 2, 0, 0, 4)
	sd.connect_nodes(VisualShader.TYPE_START, 3, 0, 0, 1)
	vel2.set_input_port_default_value(2, 2.0)
	vel2.set_input_port_default_value(3, 3.0)
	var kill := VisualShaderNodeVFXKillBox.new()
	sd.add_node(VisualShader.TYPE_PROCESS, kill, Vector2(-400, 0), 2)
	var pd := sd.get_node(VisualShader.TYPE_PROCESS, 0) as VisualShaderNodeParticleOutput
	sd.connect_nodes(VisualShader.TYPE_PROCESS, 2, 0, 0, 0)
	kill.set_input_port_default_value(1, Vector3(4.5, 0, 0)) # world space: the box sits where the emitter is
	kill.set_input_port_default_value(2, Vector3(2.0, 2.0, 2.0))
	kill.set_input_port_default_value(3, true)
	_make_case(sd, 4.5, "killed outside a 2 m box")

	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = 7.0
	cam.position = Vector3(0, 0, 10)
	add_child(cam)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.05, 0.05, 0.08)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

func _bounds(img: Image, x0: int, x1: int) -> Rect2i:
	var minx := 100000
	var miny := 100000
	var maxx := -1
	var maxy := -1
	var n := 0
	for y in img.get_height():
		for x in range(x0, x1):
			var c := img.get_pixel(x, y)
			if c.r > 0.5 and c.g > 0.5 and c.b < 0.6:
				n += 1
				minx = mini(minx, x)
				maxx = maxi(maxx, x)
				miny = mini(miny, y)
				maxy = maxi(maxy, y)
	print("   pixels=%d" % n)
	if n == 0:
		return Rect2i()
	return Rect2i(minx, miny, maxx - minx, maxy - miny)

var failures := 0
var results := {}

func _check(label: String, ok: bool) -> void:
	print(("  ok   " if ok else "  FAIL ") + label)
	if not ok:
		failures += 1

func _process(_delta: float) -> void:
	frames += 1
	if frames == 90:
		var img := get_viewport().get_texture().get_image()
		img.save_png(out_path)
		var w := img.get_width()
		var h := img.get_height()
		var ppu := float(h) / 7.0 # pixels per meter (orthographic size 7 = height)
		var centery := h / 2.0
		for i in cases.size():
			var cx: float = w / 2.0 + float(cases[i]["x"]) * ppu
			var r: Rect2i = _bounds(img, int(cx - 1.5 * ppu), int(cx + 1.5 * ppu))
			results[i] = {"w": r.size.x / ppu, "h": r.size.y / ppu, "top": (centery - r.position.y) / ppu, "bottom": (centery - (r.position.y + r.size.y)) / ppu}
			print("CASE ", cases[i]["label"], ": width_m=%.2f height_m=%.2f top_m=%.2f bottom_m=%.2f" % [r.size.x / ppu, r.size.y / ppu, (centery - r.position.y) / ppu, (centery - (r.position.y + r.size.y)) / ppu])
		_check("sphere cloud stays round and below 2 m", results[0].w > 1.0 and results[0].w < 2.0 and absf(results[0].w - results[0].h) < 0.6)
		_check("cone: particles rise above 1.5 m and start at the base", results[1].top > 1.5 and results[1].bottom > -0.2)
		_check("plane: nothing falls below the plane at y=-1", results[2].bottom > -1.15 and results[2].top < 1.2)
		_check("kill box: cloud is cut at the 2 m box", results[3].w > 1.5 and results[3].w < 2.2 and results[3].h < 2.2)
		print("VFX BLOCKS TEST ", "PASSED" if failures == 0 else "FAILED")
		get_tree().quit(failures)
