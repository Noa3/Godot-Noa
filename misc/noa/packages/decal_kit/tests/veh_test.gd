extends Node3D
# VehicleBody3D with four VehicleWheel3D, each with a DecalRibbon3D. args: --out=png --nodecals --secs=N --bench
var body: VehicleBody3D
var wheels: Array[VehicleWheel3D] = []
var ribbons: Array[DecalRibbon3D] = []
var t := 0.0
var out := ""
var secs := 18.0
var nodecals := false
var cam: Camera3D
var contact_frames := 0
var frames := 0
var max_slip := 0.0
var slip_braking := 0.0
var min_y := 1e9
var max_y := -1e9
var ft := []
var bench := false
var gpu_sum := 0.0
var cpu_sum := 0.0
var proc_sum := 0.0
var phys_sum := 0.0
var nsamp := 0
var cycle_t := 0.0
func _h(x: float, z: float) -> float:
	return 0.5 * sin(x * 0.08) * cos(z * 0.06) * 3.0 + 0.0
func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="): out = a.substr(6)
		elif a.begins_with("--secs="): secs = float(a.substr(7))
		elif a == "--nodecals": nodecals = true
		elif a == "--bench": bench = true
	var mgr := DecalManager.new(); mgr.library = DecalExamples.library(); add_child(mgr)
	var env := WorldEnvironment.new(); env.environment = Environment.new(); env.environment.background_mode = Environment.BG_COLOR; env.environment.background_color = Color(0.55,0.65,0.78)
	env.environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR; env.environment.ambient_light_color = Color(0.65,0.68,0.75); add_child(env)
	var sun := DirectionalLight3D.new(); sun.rotation_degrees = Vector3(-42, 35, 0); add_child(sun)
	# heightmap ground 129x129, 1 m cells, hills of ~1.5 m
	var n := 129
	var data := PackedFloat32Array(); data.resize(n * n)
	for iz in n:
		for ix in n:
			data[iz * n + ix] = _h(ix - 64.0, iz - 64.0 + 0.0) * 0.5
	var hs := HeightMapShape3D.new(); hs.map_width = n; hs.map_depth = n; hs.map_data = data
	var ground := StaticBody3D.new(); ground.set_meta("decal_surface", &"dirt")
	var cs := CollisionShape3D.new(); cs.shape = hs; ground.add_child(cs)
	var mi := MeshInstance3D.new(); var pm := PlaneMesh.new(); pm.size = Vector2(n-1, n-1); pm.subdivide_width = 127; pm.subdivide_depth = 127
	var st := SurfaceTool.new(); st.create_from_arrays(pm.get_mesh_arrays())
	var am := ArrayMesh.new(); st.commit(am)
	var arr := am.surface_get_arrays(0); var vs: PackedVector3Array = arr[Mesh.ARRAY_VERTEX]
	for i in vs.size(): vs[i].y = _h(vs[i].x, vs[i].z) * 0.5
	arr[Mesh.ARRAY_VERTEX] = vs; var am2 := ArrayMesh.new(); am2.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr)
	var st2 := SurfaceTool.new(); st2.create_from_arrays(arr); st2.generate_normals(); mi.mesh = st2.commit()
	var gm := StandardMaterial3D.new(); gm.albedo_color = Color(0.7,0.55,0.38); mi.material_override = gm
	ground.add_child(mi); add_child(ground)
	body = VehicleBody3D.new(); body.mass = 800; body.position = Vector3(58, 1.5, 0); body.rotation.y = -PI/2
	var bm := MeshInstance3D.new(); var bx := BoxMesh.new(); bx.size = Vector3(1.6, 0.5, 3.4); bm.mesh = bx; body.add_child(bm)
	var bc := CollisionShape3D.new(); var bs := BoxShape3D.new(); bs.size = bx.size; bc.shape = bs; body.add_child(bc)
	for c in [Vector3(-0.8, -0.1, -1.3), Vector3(0.8, -0.1, -1.3), Vector3(-0.8, -0.1, 1.3), Vector3(0.8, -0.1, 1.3)]:
		var w := VehicleWheel3D.new(); w.position = c; w.use_as_traction = c.z > 0; w.use_as_steering = c.z < 0
		w.wheel_radius = 0.4; w.suspension_travel = 0.3; w.suspension_stiffness = 25.0; w.damping_compression = 0.8; w.damping_relaxation = 0.9; w.wheel_friction_slip = 4.0
		var wm := MeshInstance3D.new(); var cy := CylinderMesh.new(); cy.top_radius = 0.4; cy.bottom_radius = 0.4; cy.height = 0.3; wm.mesh = cy; wm.rotation.z = PI/2; w.add_child(wm)
		if not nodecals:
			var r := DecalRibbon3D.new(); w.add_child(r); ribbons.append(r)
		body.add_child(w); wheels.append(w)
	add_child(body)
	cam = Camera3D.new(); cam.fov = 55; add_child(cam); cam.current = true
	if bench: RenderingServer.viewport_set_measure_render_time(get_viewport().get_viewport_rid(), true)
func _process(_d: float) -> void:
	if bench and frames > 300:
		var vp := get_viewport().get_viewport_rid()
		gpu_sum += RenderingServer.viewport_get_measured_render_time_gpu(vp); cpu_sum += RenderingServer.viewport_get_measured_render_time_cpu(vp) + RenderingServer.get_frame_setup_time_cpu()
		proc_sum += Performance.get_monitor(Performance.TIME_PROCESS) * 1000.0; phys_sum += Performance.get_monitor(Performance.TIME_PHYSICS_PROCESS) * 1000.0; nsamp += 1
func _physics_process(delta: float) -> void:
	t += delta; frames += 1
	if bench:
		cycle_t += delta
		if cycle_t > 13.0:
			cycle_t = 0.0; t = 0.0; body.linear_velocity = Vector3.ZERO; body.angular_velocity = Vector3.ZERO; body.global_transform = Transform3D(Basis(Vector3.UP, -PI/2), Vector3(58, 1.5, 0))
			for r in ribbons: r.end_strand()
	# phases: 0-6 s accelerate and steer gently, 6-9 s steer harder, 9-12 s brake hard, after: coast
	var steer := 0.0; var eng := 0.0; var brk := 0.0
	if t < 6.0: eng = 420.0; steer = 0.15 * sin(t * 1.2)
	elif t < 9.0: eng = 420.0; steer = 0.35 * sin(t * 2.0)
	elif t < 12.0: brk = 40.0
	body.engine_force = eng; body.steering = steer; body.brake = brk
	var any := false
	for w in wheels:
		if w.is_in_contact(): contact_frames += 1; any = true
		var sk := 1.0 - w.get_skidinfo() if w.is_in_contact() else 0.0
		max_slip = maxf(max_slip, sk)
		if t >= 9.2 and t < 12.0: slip_braking = maxf(slip_braking, sk)
	min_y = minf(min_y, body.global_position.y); max_y = maxf(max_y, body.global_position.y)
	cam.look_at_from_position(body.global_position + Vector3(8, 14, 10), body.global_position + Vector3(-3, 0, 0), Vector3.UP)
	if bench and frames > secs * 60.0 or (not bench and t > secs):
		if bench: print('BENCH decals=%s n=%d gpu=%.3f ms cpu_render=%.3f ms process=%.3f ms physics=%.3f ms' % [not nodecals, nsamp, gpu_sum/nsamp, cpu_sum/nsamp, proc_sum/nsamp, phys_sum/nsamp])
		var tot := 0; var strands := 0
		for r in ribbons: tot += r.get_section_count(); strands += r.get_strand_count()
		print("VEH t=%.1f speed_end=%.1f m/s pos=%s contact_frac=%.3f max_slip=%.2f slip_while_braking=%.2f y_range=%.2f..%.2f strands=%d sections=%d" % [t, body.linear_velocity.length(), body.global_position, float(contact_frames) / (frames * 4.0), max_slip, slip_braking, min_y, max_y, strands, tot])
		if out != "":
			get_viewport().get_texture().get_image().save_png(out); print("SHOT ", out)
		get_tree().quit()
