# Builds particle shaders from the VFX Graph block nodes and checks what the particles do.
#   godot --path tests/vfx_blocks -- [--out=/tmp/vfx_blocks.png]
#
# The scene is drawn into its own SubViewport of a fixed size, so the window size does not matter. Every check is a bound
# that holds at any frame rate: the extent of a cloud is collected over a time window (union of all frames in it), and
# the limits come from the numbers of the case (speed, lifetime, size of the box), not from one measured picture.
extends Node3D

const VIEW_SIZE := Vector2i(1440, 540)
const VIEW_HEIGHT_M := 7.0 # orthographic camera size: meters from the top to the bottom of the picture
const WINDOW_FROM := 2.0 # seconds after the start, when every lifetime has run through once
const WINDOW_TO := 3.5
var sv: SubViewport
var start_ms := 0

const LIFETIME := 1.5
var cases: Array = []
var out_path := "/tmp/vfx_blocks.png"

func _make_case(shader: VisualShader, x: float, label: String, fixed_fps := 60) -> void:
	var p := GPUParticles3D.new()
	p.fixed_fps = fixed_fps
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
	sv.add_child(p)
	cases.append({"node": p, "label": label, "x": x, "rect": Rect2(), "seen": false})

func _new_shader() -> VisualShader:
	var s := VisualShader.new()
	s.mode = Shader.MODE_PARTICLES
	return s

func _plane_shader() -> VisualShader:
	var sc := _new_shader()
	var box := VisualShaderNodeVFXSetPositionBox.new()
	sc.add_node(VisualShader.TYPE_START, box, Vector2(-400, 0), 2)
	var down := VisualShaderNodeVec3Constant.new()
	down.constant = Vector3(0, -3, 0)
	sc.add_node(VisualShader.TYPE_START, down, Vector2(-400, 200), 3)
	sc.connect_nodes(VisualShader.TYPE_START, 2, 0, 0, 4)
	sc.connect_nodes(VisualShader.TYPE_START, 3, 0, 0, 1)
	box.set_input_port_default_value(1, Vector3(1.5, 0.2, 0.2))
	var plane := VisualShaderNodeVFXCollisionPlane.new()
	sc.add_node(VisualShader.TYPE_PROCESS, plane, Vector2(-400, 0), 2)
	sc.connect_nodes(VisualShader.TYPE_PROCESS, 2, 0, 0, 1)
	plane.set_input_port_default_value(2, Vector3(0, -1, 0))
	plane.set_input_port_default_value(4, 0.8)
	return sc

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out_path = a.substr(6)
	sv = SubViewport.new()
	sv.size = VIEW_SIZE
	sv.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	add_child(sv)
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

	# C: box position, falling, bouncing on a plane at y = -1 (frames of 1/60 s).
	_make_case(_plane_shader(), 1.5, "plane collision at y=-1")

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

	# E: the plane again with a particle step of 0.25 s (fixed_fps 4), like a very long frame. The particle must not get below the plane.
	_make_case(_plane_shader(), 7.5, "plane collision, 0.25 s steps", 4)

	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = VIEW_HEIGHT_M
	cam.position = Vector3(0, 0, 10)
	cam.current = true
	sv.add_child(cam)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.05, 0.05, 0.08)
	var we := WorldEnvironment.new()
	we.environment = env
	sv.add_child(we)
	start_ms = Time.get_ticks_msec()

# Bounds of the lit pixels between two columns, in pixels (position and size), or an empty rect.
func _bounds(img: Image, x0: int, x1: int) -> Rect2i:
	x0 = clampi(x0, 0, img.get_width())
	x1 = clampi(x1, 0, img.get_width())
	var minx := 100000
	var miny := 100000
	var maxx := -1
	var maxy := -1
	for y in img.get_height():
		for x in range(x0, x1):
			var c := img.get_pixel(x, y)
			if c.r > 0.5 and c.g > 0.5 and c.b < 0.6:
				minx = mini(minx, x)
				maxx = maxi(maxx, x)
				miny = mini(miny, y)
				maxy = maxi(maxy, y)
	if maxx < 0:
		return Rect2i()
	return Rect2i(minx, miny, maxx - minx, maxy - miny)

var failures := 0
var results := {}

func _check(label: String, ok: bool) -> void:
	print(("  ok   " if ok else "  FAIL ") + label)
	if not ok:
		failures += 1

func _process(_delta: float) -> void:
	var t := (Time.get_ticks_msec() - start_ms) / 1000.0
	if t < WINDOW_FROM:
		return
	var img := sv.get_texture().get_image()
	var ppu := float(img.get_height()) / VIEW_HEIGHT_M
	var centerx := img.get_width() / 2.0
	var centery := img.get_height() / 2.0
	if t <= WINDOW_TO:
		for c in cases:
			var cx: float = centerx + float(c["x"]) * ppu
			var r := _bounds(img, int(cx - 1.5 * ppu), int(cx + 1.5 * ppu))
			if r.size.x == 0 and r.size.y == 0:
				continue
			# In meters: x from the center of the case, y up from the middle of the picture.
			var m := Rect2((r.position.x - cx) / ppu, (centery - r.position.y - r.size.y) / ppu, r.size.x / ppu, r.size.y / ppu)
			c["rect"] = m if not c["seen"] else (c["rect"] as Rect2).merge(m)
			c["seen"] = true
		return
	img.save_png(out_path)
	var res := []
	for c in cases:
		var r: Rect2 = c["rect"]
		res.append({"w": r.size.x, "h": r.size.y, "top": r.position.y + r.size.y, "bottom": r.position.y, "seen": c["seen"]})
		print("CASE ", c["label"], ": width_m=%.2f height_m=%.2f top_m=%.2f bottom_m=%.2f" % [r.size.x, r.size.y, r.position.y + r.size.y, r.position.y])
	# The limits follow from the numbers of the cases (quads of 0.12 m, so 0.06 m is added around each point).
	_check("sphere: particles seen; cloud reaches past the start radius and stays within 0.5 + 0.6 * 1.5 m", res[0].seen and res[0].w > 1.2 and res[0].w < 3.0 and res[0].h > 1.2 and res[0].h < 3.0)
	_check("cone: particles rise above 1.5 m (2 m/s) and start at the base", res[1].seen and res[1].top > 1.5 and res[1].bottom > -0.2)
	_check("plane: nothing below the plane at y=-1, and particles come back up", res[2].seen and res[2].bottom > -1.1 and res[2].top > 0.5 and res[2].top < 2.2)
	_check("kill box: cloud is cut at the 2 m box (plus one step of 0.1 m)", res[3].seen and res[3].w > 1.5 and res[3].w < 2.4 and res[3].h < 2.4)
	_check("plane with 0.25 s steps: still nothing below the plane", res[4].seen and res[4].bottom > -1.1)
	print("VFX BLOCKS TEST ", "PASSED" if failures == 0 else "FAILED")
	set_process(false)
	get_tree().quit(failures)
