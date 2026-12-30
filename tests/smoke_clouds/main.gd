extends Node3D

# A room (24 x 6 x 16 m) with a wall in it that has a doorway, a smoke cloud on one side of the wall, and muzzle flashes.
# User arguments (after "--"):
#   --seconds=<s>         how long the smoke spreads before the picture (default 4)
#   --volume=<m3>         volume of the cloud (default 400)
#   --color=gray|red|green  colour of the smoke (default gray)
#   --flash=none|in|out|both  a short flash (omni light): inside the smoke, outside it, or both (default none)
#   --appear=0|1          1 = the flash light is created on the very last frame (it must show at once)
#   --sun=<x>             energy of the sun (default 0.15, the room is dark)
#   --lamp=0|1            a lamp hanging in the room at the far side (default 0)
#   --sun_dir=x,y,z       direction towards the sun in the day scene (default 0.55,0.6,0.35)
#   --scene=room|day      the room, or an open place in daylight with a sun that casts shadows (default room)
#   --camera=front|top|inside|door   where the camera is (default front)
#   --walls=0|1           the divider wall and its doorway exist (default 1)
#   --self=<n>            self shadow steps (default 3)
#   --shadows=0|1         shadow maps of the lights cut shadows into the smoke (default 1)
#   --density=<x>, --erosion=<x>   override the look of the smoke
#   --rough=<x>, --spread=<x>, --surf=<x>   edge_roughness, base_spread, surface_shadow (0 = the old look)
#   --probe               print the density along a column and a row
#   --hole                make a hole in the smoke after the spread (a shot)
#   --steps=<n>           ray-march steps (default 32)
#   --scale=<0.5..1>      render scale of the 3D view
#   --time=<n>            print the frame time of n frames
#   --out=<file.png>      where to save the screenshot

func _box(pos: Vector3, size: Vector3, mat: Material, solid := true) -> void:
	var body := StaticBody3D.new()
	body.position = pos
	var mi := MeshInstance3D.new()
	var bm := BoxMesh.new()
	bm.size = size
	mi.mesh = bm
	mi.material_override = mat
	body.add_child(mi)
	if solid:
		var cs := CollisionShape3D.new()
		var sh := BoxShape3D.new()
		sh.size = size
		cs.shape = sh
		body.add_child(cs)
	add_child(body)

func _ready() -> void:
	var seconds := 4.0
	var volume := 400.0
	var color_name := "gray"
	var flash := "none"
	var appear := false
	var sun_energy := 0.15
	var lamp := false
	var camera_name := "front"
	var walls := true
	var self_steps := 3
	var shadows := true
	var hole := false
	var probe := false
	var scene_name := "room"
	var sun_dir := Vector3(0.55, 0.6, 0.35)
	var density := -1.0
	var erosion := -1.0
	var rough := -1.0
	var spread := -1.0
	var surf := -1.0
	var steps := 32
	var scale := 1.0
	var timing := 0
	var out := "user://shot.png"
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--seconds="):
			seconds = float(a.substr(10))
		elif a.begins_with("--volume="):
			volume = float(a.substr(9))
		elif a.begins_with("--color="):
			color_name = a.substr(8)
		elif a.begins_with("--flash="):
			flash = a.substr(8)
		elif a.begins_with("--appear="):
			appear = int(a.substr(9)) != 0
		elif a.begins_with("--sun="):
			sun_energy = float(a.substr(6))
		elif a.begins_with("--lamp="):
			lamp = int(a.substr(7)) != 0
		elif a.begins_with("--camera="):
			camera_name = a.substr(9)
		elif a.begins_with("--walls="):
			walls = int(a.substr(8)) != 0
		elif a.begins_with("--self="):
			self_steps = int(a.substr(7))
		elif a.begins_with("--shadows="):
			shadows = int(a.substr(10)) != 0
		elif a.begins_with("--sun_dir="):
			var p := a.substr(10).split(",")
			sun_dir = Vector3(float(p[0]), float(p[1]), float(p[2]))
		elif a.begins_with("--scene="):
			scene_name = a.substr(8)
		elif a.begins_with("--density="):
			density = float(a.substr(10))
		elif a.begins_with("--rough="):
			rough = float(a.substr(8))
		elif a.begins_with("--spread="):
			spread = float(a.substr(9))
		elif a.begins_with("--surf="):
			surf = float(a.substr(7))
		elif a.begins_with("--erosion="):
			erosion = float(a.substr(10))
		elif a == "--probe":
			probe = true
		elif a == "--hole":
			hole = true
		elif a.begins_with("--steps="):
			steps = int(a.substr(8))
		elif a.begins_with("--scale="):
			scale = float(a.substr(8))
		elif a.begins_with("--time="):
			timing = int(a.substr(7))
		elif a.begins_with("--out="):
			out = a.substr(6)

	var env := Environment.new()
	if scene_name == "day":
		var sky_material := ProceduralSkyMaterial.new()
		sky_material.sky_top_color = Color(0.25, 0.45, 0.85)
		sky_material.sky_horizon_color = Color(0.7, 0.78, 0.88)
		var sky := Sky.new()
		sky.sky_material = sky_material
		env.background_mode = Environment.BG_SKY
		env.sky = sky
		env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
		sun_energy = max(sun_energy, 1.3) if sun_energy < 0.5 else sun_energy
	else:
		env.background_mode = Environment.BG_COLOR
		env.background_color = Color(0.02, 0.02, 0.03)
		env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
		env.ambient_light_color = Color(0.5, 0.55, 0.65)
		env.ambient_light_energy = 0.12
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var sun := DirectionalLight3D.new()
	sun.shadow_enabled = true
	sun.light_energy = sun_energy
	sun.light_color = Color(1.0, 0.92, 0.8)
	add_child(sun)
	sun.global_transform = Transform3D(Basis.looking_at(-Vector3(0.3, 0.9, 0.4).normalized()), Vector3.ZERO)
	if scene_name == "day":
		sun.global_transform = Transform3D(Basis.looking_at(-sun_dir.normalized()), Vector3.ZERO)

	var wall := StandardMaterial3D.new()
	wall.albedo_color = Color(0.55, 0.5, 0.45)
	var floor_mat := StandardMaterial3D.new()
	floor_mat.albedo_color = Color(0.32, 0.3, 0.28)
	if scene_name == "day":
		floor_mat.albedo_color = Color(0.36, 0.42, 0.28)
		_box(Vector3(0, -0.2, 0), Vector3(160, 0.4, 160), floor_mat)
		# A few ruined walls behind the smoke, to see it against something and to give the sun shadows.
		_box(Vector3(-6, 1.6, -9), Vector3(7, 3.2, 0.6), wall)
		_box(Vector3(6, 1.0, -10), Vector3(5, 2.0, 0.6), wall)
		_box(Vector3(11, 2.2, -4), Vector3(0.6, 4.4, 7), wall)
	else:
		_box(Vector3(0, -0.2, 0), Vector3(24, 0.4, 16), floor_mat)
		_box(Vector3(0, 6.2, 0), Vector3(24, 0.4, 16), wall, true) if camera_name != "top" else null
		_box(Vector3(-12.2, 3, 0), Vector3(0.4, 6, 16), wall)
		_box(Vector3(12.2, 3, 0), Vector3(0.4, 6, 16), wall)
		_box(Vector3(0, 3, -8.2), Vector3(24, 6, 0.4), wall)
		_box(Vector3(0, 3, 8.2), Vector3(24, 6, 0.4), wall) if camera_name != "front" and camera_name != "door" and camera_name != "inside" else null
		if walls:
			# The divider at x = 4 with a doorway 2 m wide and 3 m high.
			_box(Vector3(4, 3, -4.5), Vector3(0.3, 6, 7), wall)
			_box(Vector3(4, 3, 4.5), Vector3(0.3, 6, 7), wall)
			_box(Vector3(4, 4.5, 0), Vector3(0.3, 3, 2), wall)
	# A table and a crate to stand in the smoke.
	var wood := StandardMaterial3D.new()
	wood.albedo_color = Color(0.45, 0.3, 0.18)
	_box(Vector3(-2.5, 0.5, -2.2), Vector3(1.2, 1.0, 1.2), wood)
	_box(Vector3(1.5, 0.75, 2.4), Vector3(0.8, 1.5, 0.8), wood)

	var smoke := SmokeCloud3D.new()
	smoke.position = Vector3(0, 1.2, 0)
	smoke.size = Vector3(20, 8, 14) if scene_name == "day" else Vector3(20, 6, 14)
	smoke.volume = volume
	smoke.auto_start = false
	smoke.lifetime = 0.0
	smoke.self_shadow_steps = self_steps
	smoke.receive_shadows = shadows
	smoke.steps = steps
	if density >= 0.0:
		smoke.density = density
	if erosion >= 0.0:
		smoke.erosion = erosion
	if rough >= 0.0:
		smoke.edge_roughness = rough
	if spread >= 0.0:
		smoke.base_spread = spread
	if surf >= 0.0:
		smoke.surface_shadow = surf
	match color_name:
		"red":
			smoke.color = Color(0.85, 0.42, 0.36)
		"green":
			smoke.color = Color(0.3, 0.75, 0.35)
	add_child(smoke)

	if lamp:
		var l := OmniLight3D.new()
		l.position = Vector3(-9.0, 3.5, 4.0)
		l.omni_range = 16.0
		l.light_energy = 1.5
		l.light_color = Color(1.0, 0.9, 0.7)
		l.shadow_enabled = true
		add_child(l)

	var cam := Camera3D.new()
	cam.fov = 70.0
	match camera_name:
		_ when scene_name == "day" and camera_name == "front":
			cam.position = Vector3(-9.0, 1.8, 11.0)
			cam.look_at_from_position(cam.position, Vector3(0.5, 2.0, -2.0))
		"top":
			cam.position = Vector3(0, 19, 0.0)
			cam.look_at_from_position(cam.position, Vector3(2, 0, 0), Vector3(0, 0, -1))
		"inside":
			cam.position = Vector3(-1.0, 1.6, 0.5)
			cam.look_at_from_position(cam.position, Vector3(6, 1.6, -1.5))
		"door":
			cam.position = Vector3(10.5, 1.7, 0.0)
			cam.look_at_from_position(cam.position, Vector3(-3, 1.4, 0.0))
		_:
			cam.position = Vector3(-11.0, 1.7, 6.0)
			cam.look_at_from_position(cam.position, Vector3(1.0, 1.6, -1.0))
	add_child(cam)
	cam.current = true
	get_viewport().scaling_3d_scale = scale

	# The flashes: bright, warm, short.
	var flash_lights: Array[OmniLight3D] = []
	var flash_spots := []
	if flash == "in" or flash == "both":
		flash_spots.append(Vector3(1.0, 1.6, -1.0))
	if flash == "out" or flash == "both":
		flash_spots.append(Vector3(-4.6, 1.8, 0.8))
	var make_flashes := func() -> void:
		for p in flash_spots:
			var f := OmniLight3D.new()
			f.position = p
			f.omni_range = 9.0
			f.light_energy = 6.0
			f.light_color = Color(1.0, 0.7, 0.35)
			f.shadow_enabled = true
			add_child(f)
			flash_lights.append(f)
	if not appear:
		make_flashes.call()

	smoke.start()
	var ticks := int(seconds * Engine.physics_ticks_per_second)
	for i in ticks:
		await get_tree().physics_frame
	if probe:
		var line := ""
		for yy in range(0, 20):
			line += "%.2f " % smoke.get_density_at(Vector3(0, 0.1 + yy * 0.25, 0))
		print("COLUMN ", line)
		line = ""
		for xx in range(-10, 11):
			line += "%.2f " % smoke.get_density_at(Vector3(xx * 0.5 - 0.0, 0.6, 0))
		print("ROW ", line)
	if hole:
		smoke.add_hole(Vector3(-2.0, 1.3, 1.8), 1.5)
	for i in 4:
		await get_tree().process_frame
	if appear:
		make_flashes.call()
		# The picture is taken on the very next frame: a light that appeared just now has to show.
	await RenderingServer.frame_post_draw
	if timing > 0:
		var t0 := Time.get_ticks_usec()
		for i in timing:
			await RenderingServer.frame_post_draw
		print("FRAME_MS ", float(Time.get_ticks_usec() - t0) / 1000.0 / timing)
	var image := get_viewport().get_texture().get_image()
	image.save_png(out)
	print("SAVED ", out)
	get_tree().quit()
