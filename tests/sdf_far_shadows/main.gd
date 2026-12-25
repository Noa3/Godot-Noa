extends Node3D

# Builds a flat plain with towers far from the camera and saves a screenshot.
# User arguments (after "--"):
#   --far=on|off      turn SDF far shadows on or off (default on)
#   --out=<file.png>  where to save the screenshot (default user://shot.png)
#   --frames=<n>      frames to wait before the screenshot (default 90)
#   --nosdfgi         do not enable SDFGI (far shadows must then do nothing)
#   --softness=<deg>  far shadow softness in degrees (default: project setting)
#   --cam=high        look down on the plain from above to see the shadow shapes

func _ready() -> void:
	var far_on := true
	var out := "user://shot.png"
	var frames := 90
	var sdfgi := true
	var cam_high := false
	var softness := -1.0
	for a in OS.get_cmdline_user_args():
		if a == "--far=off":
			far_on = false
		elif a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))
		elif a == "--nosdfgi":
			sdfgi = false
		elif a.begins_with("--softness="):
			softness = float(a.substr(11))
		elif a == "--cam=high":
			cam_high = true
	ProjectSettings.set_setting("rendering/lights_and_shadows/sdf_far_shadows/enabled", far_on)
	if softness > 0.0:
		ProjectSettings.set_setting("rendering/lights_and_shadows/sdf_far_shadows/softness", softness)

	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	var sky := Sky.new()
	var sky_mat := ProceduralSkyMaterial.new()
	sky.sky_material = sky_mat
	env.sky = sky
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	if sdfgi:
		env.sdfgi_enabled = true
		env.sdfgi_cascades = 6
		env.sdfgi_min_cell_size = 0.5
		env.sdfgi_use_occlusion = true
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-18, -35, 0)
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = 40.0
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

	var tm := StandardMaterial3D.new()
	tm.albedo_color = Color(0.75, 0.72, 0.68)
	# Towers: distance, x, width, height
	for t in [[120, -40, 14, 60], [180, 30, 20, 90], [260, -80, 30, 140], [350, 90, 40, 120], [450, -10, 60, 200]]:
		var m := MeshInstance3D.new()
		var b := BoxMesh.new()
		b.size = Vector3(t[2], t[3], t[2])
		m.mesh = b
		m.material_override = tm
		m.position = Vector3(t[1], t[3] * 0.5, -t[0])
		add_child(m)
	# One tower near the camera, inside the normal shadow range, for reference.
	var near := MeshInstance3D.new()
	var nb := BoxMesh.new()
	nb.size = Vector3(3, 6, 3)
	near.mesh = nb
	near.material_override = tm
	near.position = Vector3(6, 3, -14)
	add_child(near)

	var cam := Camera3D.new()
	cam.position = Vector3(0, 6, 8)
	cam.rotation_degrees = Vector3(-3, 0, 0)
	cam.far = 3000.0
	if cam_high:
		cam.position = Vector3(0, 420, 120)
		cam.rotation_degrees = Vector3(-50, 0, 0)
	cam.current = true
	add_child(cam)

	for i in frames:
		await get_tree().process_frame
	var img := get_viewport().get_texture().get_image()
	img.save_png(out)
	print("SAVED ", out, " ", img.get_size())
	get_tree().quit()
