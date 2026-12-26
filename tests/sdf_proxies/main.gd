extends Node3D

# A moving object (capsule, box or sphere that SDFGI does not bake) far from the camera, with and without
# an SDFShadowProxy3D on it. A reference run draws the real shadow with a shadow map that reaches that far.
# User arguments (after "--"):
#   --proxy=on|off     put an SDFShadowProxy3D on the object (default on)
#   --far=on|off       SDF far shadows on or off (default on)
#   --shape=capsule|box|sphere   the object and its proxy (default capsule)
#   --shadowmax=<m>    directional_shadow_max_distance (default 40); 900 gives the real shadow map as reference
#   --out=<file.png>   screenshot path
#   --frames=<n>       frames to wait (default 90)
#   --cam=high         look down on the plain
#   --move             move the object while waiting, to check that the proxy follows it
#   --proxies=off      project setting use_proxies off

func _ready() -> void:
	var proxy_on := true
	var far_on := true
	var shape := "capsule"
	var shadowmax := 40.0
	var out := "user://shot.png"
	var frames := 90
	var cam_high := false
	var move := false
	var use_proxies := true
	for a in OS.get_cmdline_user_args():
		if a == "--proxy=off":
			proxy_on = false
		elif a == "--far=off":
			far_on = false
		elif a.begins_with("--shape="):
			shape = a.substr(8)
		elif a.begins_with("--shadowmax="):
			shadowmax = float(a.substr(12))
		elif a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))
		elif a == "--cam=high":
			cam_high = true
		elif a == "--move":
			move = true
		elif a == "--proxies=off":
			use_proxies = false
	ProjectSettings.set_setting("rendering/lights_and_shadows/sdf_far_shadows/enabled", far_on)
	ProjectSettings.set_setting("rendering/lights_and_shadows/sdf_far_shadows/use_proxies", use_proxies)

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.5, 0.6, 0.8)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	env.reflected_light_source = Environment.REFLECTION_SOURCE_DISABLED
	env.sdfgi_enabled = true
	env.sdfgi_cascades = 6
	env.sdfgi_min_cell_size = 0.5
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-18, -35, 0)
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = shadowmax
	sun.directional_shadow_fade_start = 0.8
	sun.light_angular_distance = 0.5
	add_child(sun)

	var ground := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(4000, 4000)
	ground.mesh = plane
	var gm := StandardMaterial3D.new()
	gm.albedo_color = Color(0.45, 0.5, 0.38)
	ground.material_override = gm
	add_child(ground)

	# A static tower so that SDFGI has something to bake.
	var tm := StandardMaterial3D.new()
	tm.albedo_color = Color(0.75, 0.72, 0.68)
	var tower := MeshInstance3D.new()
	var tb := BoxMesh.new()
	tb.size = Vector3(20, 60, 20)
	tower.mesh = tb
	tower.material_override = tm
	tower.position = Vector3(-70, 30, -220)
	add_child(tower)

	# The "moving" object: SDFGI does not bake it (gi_mode disabled), like a character that is not static.
	var obj := MeshInstance3D.new()
	var proxy := SDFShadowProxy3D.new()
	match shape:
		"box":
			var m := BoxMesh.new()
			m.size = Vector3(10, 30, 10)
			obj.mesh = m
			proxy.shape = SDFShadowProxy3D.SHAPE_BOX
			proxy.box_size = Vector3(10, 30, 10)
		"sphere":
			var m := SphereMesh.new()
			m.radius = 9.0
			m.height = 18.0
			obj.mesh = m
			proxy.shape = SDFShadowProxy3D.SHAPE_SPHERE
			proxy.radius = 9.0
		_:
			var m := CapsuleMesh.new()
			m.radius = 5.0
			m.height = 30.0
			obj.mesh = m
			proxy.shape = SDFShadowProxy3D.SHAPE_CAPSULE
			proxy.radius = 5.0
			proxy.height = 30.0
	obj.material_override = tm
	obj.gi_mode = GeometryInstance3D.GI_MODE_DISABLED
	obj.position = Vector3(20, 15, -150)
	add_child(obj)
	if proxy_on:
		obj.add_child(proxy)

	var cam := Camera3D.new()
	cam.position = Vector3(0, 6, 8)
	cam.rotation_degrees = Vector3(-3, 0, 0)
	cam.far = 3000.0
	if cam_high:
		cam.position = Vector3(0, 300, -40)
		cam.rotation_degrees = Vector3(-70, 0, 0)
	cam.current = true
	add_child(cam)

	for i in frames:
		await get_tree().process_frame
		if move:
			obj.position.x = 20.0 + float(i) * 0.5
	var img := get_viewport().get_texture().get_image()
	img.save_png(out)
	print("SAVED ", out, " ", img.get_size())
	get_tree().quit()
