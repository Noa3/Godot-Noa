extends Node3D

# Draws the atmosphere sky with the sun at a given height and saves a screenshot.
# User arguments (after "--"):
#   --sun=<deg>       sun elevation in degrees above the horizon (default 40)
#   --pitch=<deg>     camera pitch (default 8)
#   --yaw=<deg>       camera yaw relative to the sun direction (default 0 = looking towards the sun)
#   --scene           add towers, fog with aerial perspective and sunlight tinted by the atmosphere
#   --proc            use ProceduralSkyMaterial instead, for comparison
#   --debugsky        show light values the sky shader receives (R: energy/4, G: enabled, B: sun height)
#   --linear          use the linear tone mapper (to compare renderers)
#   --old             use PhysicalSkyMaterial instead, for comparison
#   --nosky           print numbers only (CPU sky colors), no screenshot
#   --out=<file.png>  screenshot file (default user://shot.png)
#   --frames=<n>      frames to wait (default 20)

func _ready() -> void:
	var sun_deg := 40.0
	var pitch := 8.0
	var yaw := 0.0
	var old := false
	var proc := false
	var debugsky := false
	var linear := false
	var debuglut := false
	var scene := false
	var out := "user://shot.png"
	var frames := 20
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--sun="):
			sun_deg = float(a.substr(6))
		elif a.begins_with("--pitch="):
			pitch = float(a.substr(8))
		elif a.begins_with("--yaw="):
			yaw = float(a.substr(6))
		elif a == "--scene":
			scene = true
		elif a == "--linear":
			linear = true
		elif a == "--debuglut":
			debuglut = true
		elif a == "--debugsky":
			debugsky = true
		elif a == "--proc":
			proc = true
		elif a == "--old":
			old = true
		elif a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))

	var sky := Sky.new()
	var atm: AtmosphereSkyMaterial
	if debuglut:
		var img := Image.create_empty(4, 4, false, Image.FORMAT_RGBAH)
		img.fill(Color(0.5, 0.25, 0.125, 1.0))
		var tex := ImageTexture.create_from_image(img)
		var sh2 := Shader.new()
		sh2.code = "shader_type sky;\nuniform sampler2D lut : filter_linear, repeat_disable, hint_default_white;\nvoid sky() { COLOR = texture(lut, vec2(0.5)).rgb; }"
		var shm2 := ShaderMaterial.new()
		shm2.shader = sh2
		shm2.set_shader_parameter("lut", tex)
		sky.sky_material = shm2
	elif debugsky:
		var sh := Shader.new()
		sh.code = "shader_type sky;\nvoid sky() { COLOR = vec3(LIGHT0_ENERGY * 0.25, LIGHT0_ENABLED ? 1.0 : 0.0, LIGHT0_DIRECTION.y); }"
		var shm := ShaderMaterial.new()
		shm.shader = sh
		sky.sky_material = shm
	elif proc:
		sky.sky_material = ProceduralSkyMaterial.new()
	elif old:
		sky.sky_material = PhysicalSkyMaterial.new()
	else:
		atm = AtmosphereSkyMaterial.new()
		sky.sky_material = atm
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR if linear else Environment.TONE_MAPPER_FILMIC
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var sun := DirectionalLight3D.new()
	# The sun looks along -Z of its basis; point it down from the given height, towards -Z.
	sun.rotation_degrees = Vector3(-sun_deg, 0, 0)
	sun.shadow_enabled = false
	add_child(sun)
	var sun_dir := sun.global_transform.basis.z # Points to the sun.

	if atm:
		var t := atm.get_sun_transmittance(sun_dir)
		print("SUN transmittance ", t)
		print("SKY zenith ", atm.get_sky_color(Vector3.UP, sun_dir))
		print("SKY horizon towards sun ", atm.get_sky_color(Vector3(0, 0.02, -1).normalized(), sun_dir))
		print("SKY horizon away from sun ", atm.get_sky_color(Vector3(0, 0.02, 1).normalized(), sun_dir))
		print("SKY ground ", atm.get_sky_color(Vector3.DOWN, sun_dir))

	if scene:
		# Sunlight loses blue on its way through the air. The material tells how much.
		if atm:
			# The sky then uses its own sun, and the light gets what is left of it at the ground.
			atm.use_light_color = false
			atm.apply_to_light(sun, 1.2)
		sun.shadow_enabled = true
		sun.directional_shadow_max_distance = 400.0
		env.fog_enabled = true
		env.fog_mode = Environment.FOG_MODE_EXPONENTIAL
		env.fog_density = 0.0008
		env.fog_aerial_perspective = 1.0
		env.fog_sky_affect = 0.0
		var tm := StandardMaterial3D.new()
		tm.albedo_color = Color(0.8, 0.78, 0.74)
		for t in [[30, -8, 6, 14], [60, 10, 10, 30], [120, -30, 14, 40], [250, 40, 30, 90], [450, -60, 50, 150], [800, 20, 90, 220], [1400, -100, 160, 300]]:
			var m := MeshInstance3D.new()
			var b := BoxMesh.new()
			b.size = Vector3(t[2], t[3], t[2])
			m.mesh = b
			m.material_override = tm
			m.position = Vector3(t[1], t[3] * 0.5 - 1.0, -t[0])
			add_child(m)

	# Ground so the horizon reads like a scene.
	var ground := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(4000, 4000)
	ground.mesh = plane
	var gm := StandardMaterial3D.new()
	gm.albedo_color = Color(0.3, 0.33, 0.25)
	ground.material_override = gm
	ground.position.y = -1.0
	add_child(ground)

	var cam := Camera3D.new()
	cam.fov = 80.0
	cam.current = true
	add_child(cam)
	# The camera looks along -Z by default and the sun is on the +Z side, so turn around: yaw 0 looks at the sun.
	cam.rotation_degrees = Vector3(pitch, 180.0 + yaw, 0)

	for i in frames:
		await get_tree().process_frame
	var img := get_viewport().get_texture().get_image()
	img.save_png(out)
	print("SAVED ", out)
	get_tree().quit()
