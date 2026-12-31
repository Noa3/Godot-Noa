extends Node3D

# Builds a small bay (a sloping beach, a rock and a pole) with a BBWater and saves a screenshot.
# User arguments (after "--"):
#   --out=<file.png>   where to save the screenshot
#   --frames=<n>       frames to wait before the screenshot (default 30)
#   --cam=x,y,z        camera position (default 0,6,30)
#   --look=x,y,z       point the camera looks at (default 0,0,0)
#   --under            put the camera below the surface (checks the underwater fog)
#   --calm             no waves (amplitude 0), for checking the depth colors and the foam line
#   --time=<s>         set the wave time before the picture
#   --check            numbers: get_height_at against the wave formula, bounds, outside, underwater test
#   --nowater          leave the water out (reference picture)
#   --follow           follow_camera ocean (checks the grid snapping)

var out := "user://shot.png"

func _ready() -> void:
	var frames := 30
	var cam_pos := Vector3(0, 6, 30)
	var look := Vector3.ZERO
	var under := false
	var calm := false
	var wtime := -1.0
	var check := false
	var nowater := false
	var follow := false
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))
		elif a.begins_with("--cam="):
			var p := a.substr(6).split(",")
			cam_pos = Vector3(float(p[0]), float(p[1]), float(p[2]))
		elif a.begins_with("--look="):
			var p := a.substr(7).split(",")
			look = Vector3(float(p[0]), float(p[1]), float(p[2]))
		elif a == "--under":
			under = true
		elif a == "--calm":
			calm = true
		elif a.begins_with("--time="):
			wtime = float(a.substr(7))
		elif a == "--check":
			check = true
		elif a == "--nowater":
			nowater = true
		elif a == "--follow":
			follow = true

	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	env.sky = Sky.new()
	env.sky.sky_material = ProceduralSkyMaterial.new()
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-40, -35, 0)
	sun.shadow_enabled = true
	add_child(sun)

	# Sea floor: a beach that rises out of the water toward -z.
	var beach := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(120, 120)
	var sand := StandardMaterial3D.new()
	sand.albedo_color = Color(0.76, 0.68, 0.48)
	sand.roughness = 0.95
	pm.material = sand
	beach.mesh = pm
	beach.rotation_degrees = Vector3(7, 0, 0)
	beach.position = Vector3(0, -2.0, -25)
	add_child(beach)
	var rock := MeshInstance3D.new()
	var bm := BoxMesh.new()
	bm.size = Vector3(3, 4, 3)
	var rock_mat := StandardMaterial3D.new()
	rock_mat.albedo_color = Color(0.35, 0.33, 0.32)
	bm.material = rock_mat
	rock.mesh = bm
	rock.position = Vector3(8, 0.2, 2)
	add_child(rock)
	var pole := MeshInstance3D.new()
	var cm := CylinderMesh.new()
	cm.top_radius = 0.2
	cm.bottom_radius = 0.2
	cm.height = 5.0
	var pole_mat := StandardMaterial3D.new()
	pole_mat.albedo_color = Color(0.5, 0.3, 0.15)
	cm.material = pole_mat
	pole.mesh = cm
	pole.position = Vector3(-6, 0.5, 6)
	add_child(pole)

	var water: BBWater = null
	if not nowater:
		water = BBWater.new()
		water.name = "Water"
		water.size = Vector2(160, 160)
		water.subdivisions = 256
		water.follow_camera = follow
		if calm:
			water.wave_amplitude = 0.0
			water.detail_strength = 0.0
		add_child(water)
		if wtime >= 0.0:
			water.wave_time = wtime

	var cam := Camera3D.new()
	cam.far = 1000.0
	cam.fov = 70.0
	add_child(cam)
	cam.position = Vector3(cam_pos.x, -1.2, cam_pos.z) if under else cam_pos
	cam.look_at(look if not under else Vector3(look.x, 1.5, look.z))

	if check and water:
		_check(water)

	for i in frames:
		await get_tree().process_frame
	if water:
		print("WATER underwater camera: ", water.is_camera_underwater())
	var img := get_viewport().get_texture().get_image()
	img.save_png(out)
	get_tree().quit()

func _check(water: BBWater) -> void:
	var ok := true
	# One wave without steepness is a plain sine: height = A sin(k d.p) at time 0.
	water.wave_count = 1
	water.wave_steepness = 0.0
	water.wave_amplitude = 0.5
	water.wave_length = 10.0
	water.wave_direction = 0.0
	water.wave_time = 0.0
	var k := TAU / 10.0
	var worst := 0.0
	for i in 40:
		var x := -30.0 + i * 1.37
		var expect := 0.5 * sin(k * x)
		var got := water.get_height_at(Vector3(x, 0, 3.3))
		worst = maxf(worst, absf(expect - got))
	print("WATER check sine: worst error ", worst)
	ok = ok and worst < 0.001

	# With steepness the waves move sideways; heights stay inside the amplitude and the surface is continuous.
	water.wave_count = 4
	water.wave_steepness = 0.8
	water.wave_amplitude = 0.6
	var amp_sum := 0.6 * (1.0 + 0.55 + 0.3 + 0.15)
	var lo := 1e9
	var hi := -1e9
	var max_step := 0.0
	var prev := water.get_height_at(Vector3(-40, 0, 0))
	for i in range(1, 800):
		var h := water.get_height_at(Vector3(-40.0 + i * 0.1, 0, 0))
		lo = minf(lo, h)
		hi = maxf(hi, h)
		max_step = maxf(max_step, absf(h - prev))
		prev = h
	print("WATER check range: ", lo, " .. ", hi, " (amplitude sum ", amp_sum, ") max step per 0.1 m: ", max_step)
	ok = ok and hi <= amp_sum + 0.001 and lo >= -amp_sum - 0.001 and max_step < 0.2

	# Time moves the waves, outside of the water there is no height.
	var h0 := water.get_height_at(Vector3(1, 0, 1))
	water.wave_time = 2.5
	var h1 := water.get_height_at(Vector3(1, 0, 1))
	print("WATER check time: ", h0, " -> ", h1)
	ok = ok and absf(h0 - h1) > 0.001
	var outside := water.get_height_at(Vector3(500, 0, 0))
	print("WATER check outside: ", outside)
	ok = ok and is_nan(outside)
	ok = ok and water.is_point_underwater(Vector3(1, -5, 1)) and not water.is_point_underwater(Vector3(1, 5, 1))
	water.follow_camera = true
	ok = ok and not is_nan(water.get_height_at(Vector3(500, 0, 0)))
	water.follow_camera = false
	water.wave_count = 4
	water.wave_steepness = 0.6
	water.wave_amplitude = 0.35
	print("WATER check ", "ok" if ok else "FAILED")
