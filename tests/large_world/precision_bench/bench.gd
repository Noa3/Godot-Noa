extends Node3D

# Usage: godot --path <dir> --headless --fixed-fps 60 -- --case=math|memory|physics|jitter [--offset=100000] [--bodies=600]
# Prints "RESULT key=value" lines.

var case_name := "math"
var offset := 0.0
var bodies := 600
var frames := 0
var bodies_list: Array = []
var t_start := 0
var floor_body: StaticBody3D
var sample_y := []
var sample_x := []
var sample_v := []
var frame_times := PackedFloat64Array()
var last_us := 0
var slow_x0 := 0.0
var slow_x1 := 0.0


func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--case="):
			case_name = a.substr(7)
		elif a.begins_with("--offset="):
			offset = float(a.substr(9))
		elif a.begins_with("--bodies="):
			bodies = int(a.substr(9))
	print("RESULT build=", Engine.get_version_info().get("string", ""), " double=", OS.has_feature("double"))
	match case_name:
		"math":
			_math()
			get_tree().quit()
		"memory":
			_memory()
			get_tree().quit()
		"physics", "jitter":
			_setup_physics()
		"render":
			_render()
		"marshal":
			_marshal()
			get_tree().quit()
		_:
			print("unknown case")
			get_tree().quit()


func _grab() -> Image:
	await RenderingServer.frame_post_draw
	await RenderingServer.frame_post_draw
	return get_viewport().get_texture().get_image()


func _diff_px(a: Image, b: Image) -> int:
	var da := a.get_data()
	var db := b.get_data()
	var bytes := da.size() / (a.get_width() * a.get_height())
	var n := 0
	for i in range(0, da.size(), bytes):
		var d := 0
		for k in 3:
			d = maxi(d, absi(da[i + k] - db[i + k]))
		if d > 12:
			n += 1
	return n


func _mean(a: Image) -> float:
	var da := a.get_data()
	var bytes := da.size() / (a.get_width() * a.get_height())
	var sum := 0
	var n := 0
	for i in range(0, da.size(), bytes * 7):
		sum += da[i] + da[i + 1] + da[i + 2]
		n += 3
	return float(sum) / n


# Needs a window (Xvfb + lavapipe is enough). Does the fork's world-space shader pattern stay fixed to the world when the camera
# moves 1 m, and does the picture stay the same far from the origin? (A double precision renderer draws relative to the camera.)
func _render() -> void:
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	if ClassDB.class_exists("AtmosphereSkyMaterial"):
		var sky := Sky.new()
		sky.sky_material = ClassDB.instantiate("AtmosphereSkyMaterial")
		env.sky = sky
	else:
		env.background_mode = Environment.BG_COLOR
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var ground := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(400, 400)
	ground.mesh = pm
	var base_mat := StandardMaterial3D.new()
	base_mat.albedo_color = Color(0.6, 0.6, 0.6)
	ground.material_override = base_mat
	if ClassDB.class_exists("SurfaceLayerMaterial"):
		var layer = ClassDB.instantiate("SurfaceLayerMaterial")
		layer.albedo = Color(0.2, 0.9, 0.2)
		layer.world_space = true
		layer.direction = Vector3(1, 0, 0)
		layer.coverage = 0.5
		layer.height_blend = 0.0
		layer.sharpness = 2.0
		layer.noise_scale = 0.9
		layer.uv_scale = 1.0
		ground.material_overlay = layer
	ground.position = Vector3(offset, 0, 0)
	add_child(ground)
	var cam := Camera3D.new()
	add_child(cam)
	cam.current = true
	cam.position = Vector3(offset, 6, 0)
	cam.rotation_degrees = Vector3(-90, 0, 0)
	for i in 4:
		await get_tree().process_frame
	var a := await _grab()
	cam.position = Vector3(offset + 1.0, 6, 0)
	var b := await _grab()
	var out := ""
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--out="):
			out = arg.substr(6)
	if out != "":
		a.save_png(out + "_A.png")
		b.save_png(out + "_B.png")
	# If the pattern is fixed to the world, moving the camera 1 m moves the picture by 1 m (many pixels differ).
	# If it is fixed to the camera (camera relative world position in the shader), the picture hardly changes.
	print("RESULT render_offset=", offset, " mean_brightness=", snappedf(_mean(a), 0.1), " px_changed_by_1m_camera_move=", _diff_px(a, b), " of ", a.get_width() * a.get_height())
	get_tree().quit()


# Network and save data between a normal and a double precision build: prints the bytes of some values and decodes the bytes
# that the other build printed (--hex=...). Double builds write Vector3, Transform3D, ... with 64 bits; both builds read both.
func _marshal() -> void:
	var sample := [Vector3(1.5, 2.25, -3.125), Transform3D(Basis(), Vector3(100000.5, 2, 3)), PackedVector3Array([Vector3(1, 2, 3)]), 7.5, Vector2(0.5, 4.0)]
	var bytes := var_to_bytes(sample)
	print("RESULT marshal_bytes=", bytes.size(), " hex=", bytes.hex_encode())
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--hex="):
			var other := arg.substr(6).hex_decode()
			var back = bytes_to_var(other)
			var same := back is Array and (back as Array).size() == sample.size()
			if same:
				for i in sample.size():
					if str(back[i]) != str(sample[i]):
						same = false
			print("RESULT marshal_decoded_other_build=", same, " first=", back[0] if back is Array else back)


func _rss_mb() -> float:
	var f := FileAccess.open("/proc/self/status", FileAccess.READ)
	if f == null:
		return -1.0
	while not f.eof_reached():
		var l := f.get_line()
		if l.begins_with("VmRSS:"):
			return float(l.substr(6).strip_edges().split(" ")[0]) / 1024.0
	return -1.0


func _math() -> void:
	var n := 300000
	var t := Time.get_ticks_usec()
	var xf := Transform3D.IDENTITY
	var step := Transform3D(Basis(Vector3(0.3, 0.5, 0.2).normalized(), 0.01), Vector3(0.1, 0.0, 0.2))
	var acc := Vector3()
	for i in n:
		xf = (xf * step).orthonormalized()
		var v := xf * Vector3(1, 2, 3)
		acc += v.cross(Vector3(0.1, 0.2, 0.3)).normalized() * v.dot(Vector3.UP)
	var t_xf := (Time.get_ticks_usec() - t) / 1000.0
	print("RESULT math_transform_loop_ms=", snappedf(t_xf, 0.1), " check=", snappedf(acc.length(), 0.001))

	t = Time.get_ticks_usec()
	var arr := PackedVector3Array()
	arr.resize(2000000)
	for i in arr.size():
		arr[i] = Vector3(i, i * 0.5, i * 0.25)
	var sum := Vector3()
	for i in range(0, arr.size(), 4):
		sum += arr[i]
	var t_arr := (Time.get_ticks_usec() - t) / 1000.0
	print("RESULT math_packed_array_ms=", snappedf(t_arr, 0.1), " check=", snappedf(sum.x, 1.0))

	t = Time.get_ticks_usec()
	var aabb_count := 0
	for i in 200000:
		var a := AABB(Vector3(i, 0, 0), Vector3(2, 2, 2))
		var b := AABB(Vector3(i + 1, 1, 1), Vector3(2, 2, 2))
		if a.intersects(b):
			aabb_count += 1
		var q := Quaternion(Vector3.UP, i * 0.001)
		acc += q * Vector3.RIGHT
	var t_misc := (Time.get_ticks_usec() - t) / 1000.0
	print("RESULT math_aabb_quat_ms=", snappedf(t_misc, 0.1), " check=", aabb_count)


func _memory() -> void:
	var r0 := _rss_mb()
	var arr := PackedVector3Array()
	arr.resize(2000000)
	var r1 := _rss_mb()
	var ints := []
	ints.resize(1000000)
	for i in ints.size():
		ints[i] = i
	var r1b := _rss_mb()
	var xfs := []
	for i in 200000:
		xfs.append(Transform3D(Basis(), Vector3(i, 0, 0)))
	var r2 := _rss_mb()
	var variant_mb := r1b - r1
	var nodes := []
	for i in 20000:
		var n := Node3D.new()
		n.position = Vector3(i, 0, 0)
		add_child(n)
		nodes.append(n)
	var r3 := _rss_mb()
	var vm := OS.get_static_memory_usage() / 1048576.0
	print("RESULT mem_start_mb=", snappedf(r0, 0.1), " packed_vector3_2M_mb=", snappedf(r1 - r0, 0.1), " variant_array_1M_ints_mb=", snappedf(variant_mb, 0.1), " transform3d_variants_200k_mb=", snappedf(r2 - r1b, 0.1), " node3d_20k_mb=", snappedf(r3 - r2, 0.1), " static_mb=", snappedf(vm, 0.1))


func _setup_physics() -> void:
	var base := Vector3(offset, 0, 0)
	floor_body = StaticBody3D.new()
	var fs := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3(200, 2, 200)
	fs.shape = box
	floor_body.add_child(fs)
	add_child(floor_body)
	floor_body.global_position = base + Vector3(0, -1, 0)
	if case_name == "physics":
		var shapes := [BoxShape3D.new(), SphereShape3D.new()]
		(shapes[0] as BoxShape3D).size = Vector3(0.8, 0.8, 0.8)
		(shapes[1] as SphereShape3D).radius = 0.4
		var side := int(ceil(pow(bodies, 1.0 / 3.0)))
		for i in bodies:
			var b := RigidBody3D.new()
			b.can_sleep = false # keep every body in the simulation, so the whole run is the busy case
			var cs := CollisionShape3D.new()
			cs.shape = shapes[i % 2]
			b.add_child(cs)
			add_child(b)
			b.global_position = base + Vector3((i % side) * 1.0 - side * 0.5, 1.0 + (i / (side * side)) * 1.0, ((i / side) % side) * 1.0 - side * 0.5)
			bodies_list.append(b)
	else:
		# One box resting on the floor plus a stack of five boxes.
		var bs := BoxShape3D.new()
		bs.size = Vector3(1, 1, 1)
		for i in 6:
			var b := RigidBody3D.new()
			var cs := CollisionShape3D.new()
			cs.shape = bs
			b.add_child(cs)
			add_child(b)
			b.global_position = base + (Vector3(0, 0.5 + i * 1.001, 0) if i > 0 else Vector3(5, 0.5, 0))
			bodies_list.append(b)
		# A slow mover: no gravity, no damping, 0.2 m/s along x. It should travel exactly speed * time.
		var m := RigidBody3D.new()
		var ms := CollisionShape3D.new()
		ms.shape = bs
		m.add_child(ms)
		m.gravity_scale = 0.0
		m.linear_damp_mode = RigidBody3D.DAMP_MODE_REPLACE
		m.angular_damp_mode = RigidBody3D.DAMP_MODE_REPLACE
		m.linear_damp = 0.0
		m.collision_layer = 2
		m.collision_mask = 0
		add_child(m)
		m.global_position = base + Vector3(-20, 30, 0)
		m.linear_velocity = Vector3(0.2, 0, 0)
		bodies_list.append(m)
	last_us = Time.get_ticks_usec()


func _physics_process(_dt: float) -> void:
	frames += 1
	var now := Time.get_ticks_usec()
	frame_times.append((now - last_us) / 1000.0)
	last_us = now
	if case_name == "jitter" and frames > 300:
		var top: RigidBody3D = bodies_list[5]
		sample_y.append(top.global_position.y)
		sample_x.append(top.global_position.x - offset)
		sample_v.append(top.linear_velocity.length())
	if case_name == "jitter" and frames == 1:
		slow_x0 = (bodies_list[6] as RigidBody3D).global_position.x
	if case_name == "jitter" and frames == 700 - 1:
		slow_x1 = (bodies_list[6] as RigidBody3D).global_position.x
	var total := 700 if case_name == "jitter" else 400
	if frames >= total:
		_report()
		get_tree().quit()


func _report() -> void:
	if case_name == "physics":
		# Skip the first frames (setup, broadphase warm-up); the later frames are the busy ones.
		var s := 0.0
		var cnt := 0
		var worst := 0.0
		for i in range(100, frame_times.size()):
			s += frame_times[i]
			cnt += 1
			worst = maxf(worst, frame_times[i])
		var awake := 0
		for b in bodies_list:
			if not (b as RigidBody3D).sleeping:
				awake += 1
		print("RESULT physics_bodies=", bodies, " offset=", offset, " ms_per_tick_avg=", snappedf(s / cnt, 0.001), " ms_worst=", snappedf(worst, 0.1), " awake_at_end=", awake)
	else:
		var ymin := 1e30
		var ymax := -1e30
		var xmin := 1e30
		var xmax := -1e30
		var vmax := 0.0
		for i in sample_y.size():
			ymin = minf(ymin, sample_y[i])
			ymax = maxf(ymax, sample_y[i])
			xmin = minf(xmin, sample_x[i])
			xmax = maxf(xmax, sample_x[i])
			vmax = maxf(vmax, sample_v[i])
		print("RESULT jitter_offset=", offset, " top_box_y_range_mm=", snappedf((ymax - ymin) * 1000.0, 0.01), " x_range_mm=", snappedf((xmax - xmin) * 1000.0, 0.01), " max_speed_mm_s=", snappedf(vmax * 1000.0, 0.1), " top_y=", snappedf(ymax, 0.0001), " slow_mover_travel_mm=", snappedf((slow_x1 - slow_x0) * 1000.0, 1.0), " (expected ", snappedf(0.2 * 698.0 / 60.0 * 1000.0, 1.0), ")")
