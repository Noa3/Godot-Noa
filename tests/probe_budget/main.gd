extends Node3D

# Realtime reflection probes under a time budget. Seven probes in a row, each with a chrome sphere that reflects a colored
# ceiling panel of its own probe box (all panels share one material). An orthographic camera looks at the row from the middle.
# The panel colour changes, and for every frame after that the number of spheres that show the new colour is printed.
# Without a budget all seven follow in one frame. With a tiny budget (one probe per frame) they follow one after the other,
# the probe nearest to the camera first.
# Prints "PROBEBUDGET <phase> frame=<n> updated=<count> order=<indices>" and "PROBEBUDGET done ok|FAIL".
# User arguments (after "--"): --max=<n> (most probes per frame), --budget=<ms> (default 0.001; its setup time is tiny in software rendering, use --max=1 there), --frames=<n> (warm-up frames, default 20), --bench (print mean frame times and stop), --pt (path tracing check, see below).

const COUNT := 7
const SPACING := 4.0

var panel_material: StandardMaterial3D
var spheres: Array[Vector3] = []
var cam: Camera3D
var failed := false

func _mat(col: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.albedo_color = col
	return m

# Index of the sphere whose pixel shows the colour, in the order they turned.
func _read(want: Color) -> Array:
	var img := get_viewport().get_texture().get_image()
	var turned := []
	for i in COUNT:
		var c := spheres[i]
		# Pixel 0.7 radii above the center: its normal is about (0, 0.7, 0.71), so the sphere reflects the ceiling panel.
		var p := cam.unproject_position(c + Vector3(0, 0.7 * 0.6, 0))
		var px := img.get_pixel(int(p.x), int(p.y))
		if absf(px.r - want.r) < 0.2 and absf(px.g - want.g) < 0.2 and absf(px.b - want.b) < 0.2:
			turned.append(i)
	return turned

func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	var budget := 0.001
	var warm := 20
	var max_count := 0
	for a in args:
		if a.begins_with("--max="):
			max_count = int(a.substr(6))
		if a.begins_with("--budget="):
			budget = float(a.substr(9))
		elif a.begins_with("--frames="):
			warm = int(a.substr(9))
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.2, 0.2, 0.2)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	panel_material = _mat(Color(0, 1, 0))
	var sphere_mat := StandardMaterial3D.new()
	sphere_mat.metallic = 1.0
	sphere_mat.roughness = 0.05
	sphere_mat.albedo_color = Color(1, 1, 1)
	for i in COUNT:
		var x := (i - (COUNT - 1) / 2.0) * SPACING
		var panel := MeshInstance3D.new()
		var box := BoxMesh.new()
		box.size = Vector3(3.4, 0.1, 3.4)
		panel.mesh = box
		panel.material_override = panel_material
		panel.position = Vector3(x, 1.6, 0)
		add_child(panel)
		var sphere := MeshInstance3D.new()
		var sm := SphereMesh.new()
		sm.radius = 0.6
		sm.height = 1.2
		sphere.mesh = sm
		sphere.material_override = sphere_mat
		sphere.position = Vector3(x, -0.6, 0)
		add_child(sphere)
		spheres.append(sphere.position)
		var probe := ReflectionProbe.new()
		probe.size = Vector3(3.6, 3.6, 3.6)
		probe.position = Vector3(x, 0, 0)
		probe.update_mode = ReflectionProbe.UPDATE_ALWAYS
		probe.ambient_mode = ReflectionProbe.AMBIENT_DISABLED
		probe.blend_distance = 0.0
		probe.interior = true
		add_child(probe)
	cam = Camera3D.new()
	# Far away with a narrow field of view instead of an orthographic camera: the shader derives the view direction from the
	# position, which is wrong for orthographic projection.
	cam.keep_aspect = Camera3D.KEEP_WIDTH
	cam.fov = rad_to_deg(2.0 * atan(COUNT * SPACING * 0.5 / 200.0))
	cam.far = 1000.0
	cam.position = Vector3(0, 0, 200)
	add_child(cam)

	ProjectSettings.set_setting("rendering/reflections/reflection_probe/realtime_budget_ms", 0.0)
	ProjectSettings.set_setting("rendering/reflections/reflection_probe/realtime_max_per_frame", 0)
	for i in warm:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	if "--out" in args:
		get_viewport().get_texture().get_image().save_png("/tmp/probe_budget.png")
		for i in COUNT:
			var p := cam.unproject_position(spheres[i] + Vector3(0, 0.7 * 0.6, 0))
			print("PROBEBUDGET pixel ", i, " ", p, " ", get_viewport().get_texture().get_image().get_pixel(int(p.x), int(p.y)))
	var t := _read(Color(0, 1, 0))
	print("PROBEBUDGET warm-up (green) updated=%d %s" % [t.size(), "ok" if t.size() == COUNT else "FAIL"])
	failed = failed or t.size() != COUNT

	if "--bench" in args:
		# Mean frame time with all probes every frame against one probe per frame (lower is better).
		for cfg in [[0.0, 0], [0.0, 2], [0.0, 1]]:
			ProjectSettings.set_setting("rendering/reflections/reflection_probe/realtime_budget_ms", cfg[0])
			ProjectSettings.set_setting("rendering/reflections/reflection_probe/realtime_max_per_frame", cfg[1])
			for i in 10:
				await get_tree().process_frame
			var t0 := Time.get_ticks_usec()
			for i in 40:
				await get_tree().process_frame
				await RenderingServer.frame_post_draw
			print("PROBEBUDGET bench max_per_frame=%d mean frame %.1f ms" % [cfg[1], (Time.get_ticks_usec() - t0) / 40000.0])
		get_tree().quit()
		return

	if "--pt" in args:
		# Needs `rendering/raytracing/enabled=true` in project.godot and a GPU with ray tracing pipelines. Path tracing draws the
		# whole picture itself, so realtime probes are not read: with pause_in_path_tracing they must not cost anything.
		# Prints the mean frame time with the pause off and on, then switches back to rasterizing and checks that all probes follow.
		for pause in [false, true]:
			ProjectSettings.set_setting("rendering/reflections/reflection_probe/pause_in_path_tracing", pause)
			RenderingServer.set_raytracing_mode(RenderingServer.RAYTRACING_MODE_PATHTRACED)
			for i in 30:
				await get_tree().process_frame
			var t0 := Time.get_ticks_usec()
			for i in 40:
				await get_tree().process_frame
				await RenderingServer.frame_post_draw
			print("PROBEBUDGET pt pause=%s mean frame %.1f ms" % [str(pause), (Time.get_ticks_usec() - t0) / 40000.0])
		RenderingServer.set_raytracing_mode(RenderingServer.RAYTRACING_MODE_OFF)
		panel_material.albedo_color = Color(1, 0, 0)
		for i in 4:
			await get_tree().process_frame
		await RenderingServer.frame_post_draw
		t = _read(Color(1, 0, 0))
		print("PROBEBUDGET back to raster updated=%d %s" % [t.size(), "ok" if t.size() == COUNT else "FAIL"])
		get_tree().quit()
		return

	# Phase A: no budget. All probes follow within two frames.
	panel_material.albedo_color = Color(1, 0, 0)
	for i in 3:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	t = _read(Color(1, 0, 0))
	print("PROBEBUDGET budget=0 updated=%d %s" % [t.size(), "ok" if t.size() == COUNT else "FAIL"])
	failed = failed or t.size() != COUNT

	# Phase B: a budget that allows one probe per frame.
	ProjectSettings.set_setting("rendering/reflections/reflection_probe/realtime_budget_ms", budget)
	ProjectSettings.set_setting("rendering/reflections/reflection_probe/realtime_max_per_frame", max_count)
	panel_material.albedo_color = Color(0, 0, 1)
	var seen := []
	var per_frame := []
	var first_set := [] # The probes of the first frame in which any probe followed.
	for f in COUNT + 6:
		await get_tree().process_frame
		await RenderingServer.frame_post_draw
		var now := _read(Color(0, 0, 1))
		for k in now:
			if not seen.has(k):
				seen.append(k)
		if first_set.is_empty() and not now.is_empty():
			first_set = now.duplicate()
		per_frame.append(now.size())
		print("PROBEBUDGET budget=%s frame=%d updated=%d order=%s" % [str(budget), f, now.size(), str(seen)])
	# The probe in the middle is the nearest one to the camera, so it has to be among the first to follow.
	var first_ok: bool = first_set.has((COUNT - 1) / 2)
	# What a budget may do depends on what it is. The count limit (--max) is exact: at most that many probes in the first frame (plus
	# one that was still on its way). A time limit alone (--max=0) lets through as many probes as fit into it on this machine,
	# which is anything from one to all seven (a fast GPU with --budget=0.1 lets 2 or 3 through), so only the end result counts then.
	var nondecreasing := true
	for i in range(1, per_frame.size()):
		if per_frame[i] < per_frame[i - 1]:
			nondecreasing = false
	var stepwise: bool = nondecreasing and per_frame[per_frame.size() - 1] == COUNT
	if max_count > 0:
		stepwise = stepwise and per_frame[0] <= max_count + 1
	print("PROBEBUDGET nearest first %s, %s %s" % ["ok" if first_ok else "FAIL", "stepwise (count limit obeyed)" if max_count > 0 else "complete (time limit only, any pace is fine)", "ok" if stepwise else "FAIL"])
	failed = failed or not first_ok or not stepwise
	print("PROBEBUDGET done %s" % ("FAIL" if failed else "ok"))
	get_tree().quit()
