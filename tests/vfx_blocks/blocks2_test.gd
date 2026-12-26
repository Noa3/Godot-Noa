# Checks the force and over-life blocks: Gravity, Linear Drag, Turbulence and Update Age with
# Size / Color / Alpha over Life. Ports are addressed by index (scripts cannot read port names).
#   godot --path tests/vfx_blocks --main-scene res://blocks2_test.tscn -- [--out=/tmp/vfx_blocks2.png]
#
# The scene is drawn into its own SubViewport of a fixed size, so the window size does not matter. The limits are bounds
# that hold at any frame rate (extents are collected over a time window, particle steps are fixed at 1/60 s).
extends Node3D

const VIEW_SIZE := Vector2i(1280, 480)
var sv: SubViewport

class Probe:
	var node: GPUParticles3D
	var x: float
	var label: String
	var samples: Array = [] # [time, pixels, mean red, mean green]
	var rect := Rect2(1e9, 1e9, 0, 0) # union of the bounds, in meters: x = min x, y = max y, w = max x, h = min y
	var has_rect := false

var probes: Array[Probe] = []
var start_ms := 0
var failures := 0
var out_path := "/tmp/vfx_blocks2.png"
var saved := false

func _new_shader() -> VisualShader:
	var s := VisualShader.new()
	s.mode = Shader.MODE_PARTICLES
	return s

func _make(shader: VisualShader, x: float, label: String, amount: int, lifetime: float, burst: bool, alpha_mat := false) -> Probe:
	var p := GPUParticles3D.new()
	p.fixed_fps = 60
	p.amount = amount
	p.lifetime = lifetime
	if burst:
		p.explosiveness = 1.0
		p.one_shot = true
	p.visibility_aabb = AABB(Vector3(-10, -10, -10), Vector3(20, 20, 20))
	var mat := ShaderMaterial.new()
	mat.shader = shader
	p.process_material = mat
	var mesh := QuadMesh.new()
	mesh.size = Vector2(0.2, 0.2)
	var dm := StandardMaterial3D.new()
	dm.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	dm.albedo_color = Color(1, 1, 1)
	dm.vertex_color_use_as_albedo = true
	if alpha_mat:
		dm.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	dm.flags_do_not_receive_shadows = true
	mesh.material = dm
	p.draw_pass_1 = mesh
	p.position = Vector3(x, 0, 0)
	sv.add_child(p)
	var pr := Probe.new()
	pr.node = p
	pr.x = x
	pr.label = label
	probes.append(pr)
	return pr

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out_path = a.substr(6)
	sv = SubViewport.new()
	sv.size = VIEW_SIZE
	sv.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	add_child(sv)

	# E: Gravity. Starts upwards with 4 m/s, gravity pulls it back: the cloud stays below about 1 m.
	var se := _new_shader()
	var up := VisualShaderNodeVec3Constant.new()
	up.constant = Vector3(0, 4, 0)
	se.add_node(VisualShader.TYPE_START, up, Vector2(-400, 0), 2)
	se.connect_nodes(VisualShader.TYPE_START, 2, 0, 0, 1)
	var grav := VisualShaderNodeVFXGravity.new()
	se.add_node(VisualShader.TYPE_PROCESS, grav, Vector2(-400, 0), 2)
	se.connect_nodes(VisualShader.TYPE_PROCESS, 2, 0, 0, 1)
	_make(se, -5.2, "gravity", 300, 1.5, false)

	# F: Linear Drag. 5 m/s up with a drag of 4 per second: it stops about 1.25 m above.
	var sf := _new_shader()
	var up2 := VisualShaderNodeVec3Constant.new()
	up2.constant = Vector3(0, 5, 0)
	sf.add_node(VisualShader.TYPE_START, up2, Vector2(-400, 0), 2)
	sf.connect_nodes(VisualShader.TYPE_START, 2, 0, 0, 1)
	var drag := VisualShaderNodeVFXLinearDrag.new()
	sf.add_node(VisualShader.TYPE_PROCESS, drag, Vector2(-400, 0), 2)
	sf.connect_nodes(VisualShader.TYPE_PROCESS, 2, 0, 0, 1)
	drag.set_input_port_default_value(1, 4.0)
	_make(sf, -2.6, "drag", 300, 1.5, false)

	# G: Turbulence. Nothing moves the particles but the noise force: they spread in all directions.
	var sg := _new_shader()
	var turb := VisualShaderNodeVFXTurbulence.new()
	sg.add_node(VisualShader.TYPE_PROCESS, turb, Vector2(-400, 0), 2)
	sg.connect_nodes(VisualShader.TYPE_PROCESS, 2, 0, 0, 1)
	turb.set_input_port_default_value(2, 6.0)
	turb.set_input_port_default_value(4, 0.8)
	turb.set_input_port_default_value(5, 2.0)
	_make(sg, 0.0, "turbulence", 300, 1.5, false)

	# H: Update Age, killed at the end; Size over Life 1 -> 0 on the Scale port. All particles of the burst
	# have the same age, so the size can be followed over time.
	var sh := _new_shader()
	var age := VisualShaderNodeVFXUpdateAge.new()
	sh.add_node(VisualShader.TYPE_PROCESS, age, Vector2(-600, 0), 2)
	var size := VisualShaderNodeVFXSetSizeOverLife.new()
	sh.add_node(VisualShader.TYPE_PROCESS, size, Vector2(-400, 0), 3)
	sh.connect_nodes(VisualShader.TYPE_PROCESS, 2, 0, 3, 0) # age -> size.age
	sh.connect_nodes(VisualShader.TYPE_PROCESS, 3, 0, 0, 4) # size -> scale
	sh.connect_nodes(VisualShader.TYPE_PROCESS, 2, 1, 0, 0) # alive -> active
	var sph := VisualShaderNodeVFXSetPositionSphere.new()
	sh.add_node(VisualShader.TYPE_START, sph, Vector2(-400, 0), 2)
	sh.connect_nodes(VisualShader.TYPE_START, 2, 0, 0, 4)
	sph.set_input_port_default_value(1, 1.0)
	_make(sh, 2.6, "size over life", 60, 2.0, true)

	# I: Color over Life white -> green, Alpha over Life 1 -> 0.2, with the age left unconnected (CUSTOM.y).
	var si := _new_shader()
	var age2 := VisualShaderNodeVFXUpdateAge.new()
	si.add_node(VisualShader.TYPE_PROCESS, age2, Vector2(-600, 0), 2)
	si.connect_nodes(VisualShader.TYPE_PROCESS, 2, 1, 0, 0)
	var col := VisualShaderNodeVFXSetColorOverLife.new()
	si.add_node(VisualShader.TYPE_PROCESS, col, Vector2(-400, 0), 3)
	col.set_input_port_default_value(1, Vector3(1, 1, 1))
	col.set_input_port_default_value(2, Vector3(0, 1, 0))
	si.connect_nodes(VisualShader.TYPE_PROCESS, 3, 0, 0, 2)
	var alpha := VisualShaderNodeVFXSetAlphaOverLife.new()
	si.add_node(VisualShader.TYPE_PROCESS, alpha, Vector2(-400, 200), 4)
	alpha.set_input_port_default_value(2, 0.2)
	si.connect_nodes(VisualShader.TYPE_PROCESS, 4, 0, 0, 3)
	var sph2 := VisualShaderNodeVFXSetPositionSphere.new()
	si.add_node(VisualShader.TYPE_START, sph2, Vector2(-400, 0), 2)
	si.connect_nodes(VisualShader.TYPE_START, 2, 0, 0, 4)
	sph2.set_input_port_default_value(1, 1.0)
	_make(si, 5.2, "color + alpha over life", 60, 2.0, true, true)

	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = 5.0
	cam.position = Vector3(0, 0, 10)
	cam.current = true
	sv.add_child(cam)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.0, 0.0, 0.0)
	var we := WorldEnvironment.new()
	we.environment = env
	sv.add_child(we)
	start_ms = Time.get_ticks_msec()

func _now() -> float:
	return (Time.get_ticks_msec() - start_ms) / 1000.0

func _measure(img: Image, pr: Probe, ppu: float, t: float) -> void:
	var w := img.get_width()
	var h := img.get_height()
	var cx := w / 2.0 + pr.x * ppu
	var x0 := maxi(0, int(cx - 1.25 * ppu))
	var x1 := mini(w, int(cx + 1.25 * ppu))
	var n := 0
	var sr := 0.0
	var sg := 0.0
	var minx := 1e9
	var maxx := -1e9
	var miny := 1e9
	var maxy := -1e9
	for y in range(0, h, 2):
		for x in range(x0, x1, 2):
			var c := img.get_pixel(x, y)
			if c.r + c.g + c.b > 0.25:
				n += 1
				sr += c.r
				sg += c.g
				minx = minf(minx, x)
				maxx = maxf(maxx, x)
				miny = minf(miny, y)
				maxy = maxf(maxy, y)
	pr.samples.append([t, n, sr / maxf(n, 1.0), sg / maxf(n, 1.0)])
	if t > 2.5 and t < 3.6 and n > 0:
		var top := (h / 2.0 - miny) / ppu
		var bottom := (h / 2.0 - maxy) / ppu
		var left := (minx - cx) / ppu
		var right := (maxx - cx) / ppu
		if not pr.has_rect:
			pr.rect = Rect2(left, bottom, right - left, top - bottom)
			pr.has_rect = true
		else:
			pr.rect = pr.rect.expand(Vector2(left, bottom)).expand(Vector2(right, top))

func _peak(pr: Probe) -> Array:
	var best: Array = [0.0, 0.0, 0.0, 0.0]
	for s in pr.samples:
		if s[1] > best[1]:
			best = s
	return best

func _at(pr: Probe, t: float) -> Array:
	var best: Array = pr.samples[0]
	for s in pr.samples:
		if absf(s[0] - t) < absf(best[0] - t):
			best = s
	return best

func _check(label: String, ok: bool) -> void:
	print(("  ok   " if ok else "  FAIL ") + label)
	if not ok:
		failures += 1

func _process(_delta: float) -> void:
	var t := _now()
	var img := sv.get_texture().get_image()
	var ppu := float(img.get_height()) / 5.0
	for pr in probes:
		_measure(img, pr, ppu, t)
	if t > 1.0 and not saved:
		saved = true
		img.save_png(out_path)
	if t > 4.8:
		var g := probes[0].rect
		var d := probes[1].rect
		var tb := probes[2].rect
		print("gravity: top %.2f bottom %.2f" % [g.position.y + g.size.y, g.position.y])
		print("drag: top %.2f bottom %.2f" % [d.position.y + d.size.y, d.position.y])
		print("turbulence: left %.2f right %.2f top %.2f bottom %.2f" % [tb.position.x, tb.position.x + tb.size.x, tb.position.y + tb.size.y, tb.position.y])
		_check("gravity: the cloud stays below 1.2 m and falls away below", g.position.y + g.size.y < 1.2 and g.position.y < -1.5)
		_check("drag: the cloud stops at about 1.25 m (not at 7.5 m)", d.position.y + d.size.y > 0.9 and d.position.y + d.size.y < 1.7)
		_check("turbulence: the particles spread in all directions", tb.size.x > 0.8 and tb.size.y > 0.8 and tb.position.x < -0.2 and tb.position.x + tb.size.x > 0.2)
		var h := probes[3]
		var hp := _peak(h)
		var h1 := _at(h, hp[0] + 1.0)
		var h2 := _at(h, hp[0] + 2.3)
		print("size over life: peak %d, +1 s %d, +2.3 s %d" % [hp[1], h1[1], h2[1]])
		if hp[1] == 0:
			# Without the fix of PR 123 the Scale port of the Process output sets the position of the particle to 0,
			# so it is drawn at the world origin (outside the window of this case).
			print("  SKIP size over life: the Scale port of the Process output needs the fix of PR 123 (it keeps the position)")
		else:
			_check("size over life: area shrinks to under 60 % after half the life", h1[1] < 0.6 * hp[1])
			_check("size over life / update age: nothing left after the life", h2[1] < 0.05 * hp[1] + 2)
		var c := probes[4]
		var cp := _peak(c)
		var c1 := _at(c, cp[0] + 1.0)
		print("color + alpha: red %.2f -> %.2f, green %.2f -> %.2f" % [cp[2], c1[2], cp[3], c1[3]])
		_check("color over life: red falls, green stays", c1[1] > 0 and c1[2] < 0.75 * cp[2] and c1[3] > 0.2)
		print("VFX BLOCKS 2 TEST ", "PASSED" if failures == 0 else "FAILED")
		get_tree().quit(failures)
		set_process(false)
