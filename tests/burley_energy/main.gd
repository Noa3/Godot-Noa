extends Node3D

# White furnace for the direct diffuse light, measured on the screen: white, rough, non metallic quads (specular 0) are lit by ONE
# directional light at a time, from N directions spread evenly over the sphere (Fibonacci). For every quad the pixel values of all
# directions are summed with their solid angle: that is the directional albedo for the view of the camera. The sum of a Lambert quad
# with the same tilt (albedo exactly 1) is the unit, so the printed number is the albedo of the Burley term for that view:
#   <= 1 means no energy is created, 1.04 is the surplus at roughness 1 head-on, 1.38 at NdotV = 0.1.
# Prints "BURLEY roughness=<r> NdotV=<value>:<albedo> ..." and "BURLEY max=<largest albedo>".
#
# User arguments (after "--"):  --lights=<n> (default 600)  --rough=0.25,0.5,0.75,1.0  --nv=1.0,0.7,0.4,0.2,0.1,0.05  --lambert (use Lambert instead of Burley, must print 1)

var quads: Array = [] # {mesh, normal, roughness, nv, lambert (bool)}

func _make_quad(position: Vector3, normal: Vector3, roughness: float, lambert: bool) -> void:
	var q := QuadMesh.new()
	q.size = Vector2(0.8, 0.8)
	var mi := MeshInstance3D.new()
	mi.mesh = q
	var m := StandardMaterial3D.new()
	m.albedo_color = Color(1, 1, 1)
	m.roughness = roughness
	m.metallic_specular = 0.0
	m.diffuse_mode = BaseMaterial3D.DIFFUSE_LAMBERT if lambert else BaseMaterial3D.DIFFUSE_BURLEY
	m.cull_mode = BaseMaterial3D.CULL_DISABLED
	mi.material_override = m
	add_child(mi)
	# The quad faces +Z; turn it so that its normal is the given one.
	var axis := Vector3(0, 0, 1).cross(normal)
	if axis.length() > 0.0001:
		mi.basis = Basis(axis.normalized(), Vector3(0, 0, 1).angle_to(normal))
	mi.position = position
	quads.append({"normal": normal, "roughness": roughness, "lambert": lambert, "pos": position, "sum": 0.0})

func _ready() -> void:
	var lights := 600
	var rough := [0.25, 0.5, 0.75, 1.0]
	var nvs := [1.0, 0.7, 0.4, 0.2, 0.1, 0.05]
	var force_lambert := false
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--lights="):
			lights = int(arg.substr(9))
		elif arg.begins_with("--rough="):
			rough = []
			for s in arg.substr(8).split(","):
				rough.append(float(s))
		elif arg.begins_with("--nv="):
			nvs = []
			for s in arg.substr(5).split(","):
				nvs.append(float(s))
		elif arg == "--lambert":
			force_lambert = true

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0, 0, 0)
	env.reflected_light_source = Environment.REFLECTION_SOURCE_DISABLED
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	# Camera far away on +Z, narrow field of view: every quad is seen along the same direction (0, 0, 1).
	var cam := Camera3D.new()
	cam.fov = 2.0
	cam.far = 400.0
	add_child(cam)
	cam.look_at_from_position(Vector3(0, 0, 200), Vector3.ZERO, Vector3.UP)
	cam.current = true

	# One column per NdotV, one row per roughness, plus a Lambert row. The normal is tilted around the Y axis away from the camera.
	var cols := nvs.size()
	var rows := rough.size() + 1
	for c in cols:
		var nv: float = nvs[c]
		var angle := acos(nv)
		var normal := Vector3(sin(angle), 0.0, cos(angle))
		for rr in rows:
			var pos := Vector3((c - (cols - 1) * 0.5) * 1.05, ((rows - 1) * 0.5 - rr) * 0.95, 0.0)
			if rr == rows - 1:
				_make_quad(pos, normal, 1.0, true)
			else:
				_make_quad(pos, normal, rough[rr], force_lambert)

	var light := DirectionalLight3D.new()
	light.light_energy = 0.3
	light.shadow_enabled = false
	add_child(light)

	var golden := PI * (3.0 - sqrt(5.0))
	for i in lights:
		var y := 1.0 - 2.0 * (i + 0.5) / lights
		var rad := sqrt(1.0 - y * y)
		var l := Vector3(cos(golden * i) * rad, y, sin(golden * i) * rad) # direction towards the light
		light.basis = Basis.looking_at(-l, Vector3.UP if absf(l.y) < 0.99 else Vector3.RIGHT)
		await RenderingServer.frame_post_draw
		var img := get_viewport().get_texture().get_image()
		for q in quads:
			var cosl: float = q.normal.dot(l)
			if cosl <= 0.0:
				continue
			var p := cam.unproject_position(q.pos)
			var a := 0.0
			for dy in range(-3, 4):
				for dx in range(-3, 4):
					a += img.get_pixel(int(p.x) + dx, int(p.y) + dy).srgb_to_linear().r
			q.sum += a / 49.0 / light.light_energy * 4.0 * PI / lights

	var largest := 0.0
	for rr in rough.size():
		var line := "BURLEY roughness=%s" % rough[rr]
		for c in cols:
			var q: Dictionary = quads[c * rows + rr]
			var ref: Dictionary = quads[c * rows + rows - 1]
			var albedo: float = q.sum / maxf(ref.sum, 0.000001)
			largest = maxf(largest, albedo)
			line += " NdotV=%s:%.3f" % [nvs[c], albedo]
		print(line)
	print("BURLEY max=%.3f" % largest)
	get_tree().quit()
