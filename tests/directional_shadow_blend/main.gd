extends Node3D

# Measures how sharp soft directional light shadows are at different distances.
# A row of posts casts shadows to the side. For every post the script samples the floor along the shadow's far tip and prints
# the width of the shadow edge (10 % to 90 % of the step between shadow and light) in centimeters. Small = sharp.
# Soft shadows with "blend splits" in Forward+ used to blend the whole of every shadow split into the next one, which
# made the edges of everything but the first meters of each split as soft as in the next, coarser split.
#
# User arguments (after "--"):
#   --out=<file.png>   save a screenshot
#   --frames=<n>       frames to wait (default 20)
#   --noblend          turn blend splits off (for comparison)
#
# Prints "BLEND <setting> <distance>:<edge width cm> ..." for posts at 4 to 40 m from the camera.

const SPLITS := [0.1, 0.2, 0.5] # split offsets as fractions of the shadow distance
const MAX_DISTANCE := 60.0     # splits end at 6, 12, 30 and 60 m

func _ready() -> void:
	var out := ""
	var frames := 20
	var blend := true
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))
		elif a == "--noblend":
			blend = false

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.4, 0.5, 0.7)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	env.ambient_light_energy = 0.15
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-35.0, -90.0, 0.0) # shines along +x, a bit down
	sun.light_energy = 1.0
	sun.light_angular_distance = 0.3
	sun.shadow_enabled = true
	sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_4_SPLITS
	sun.directional_shadow_split_1 = SPLITS[0]
	sun.directional_shadow_split_2 = SPLITS[1]
	sun.directional_shadow_split_3 = SPLITS[2]
	sun.directional_shadow_max_distance = MAX_DISTANCE
	sun.directional_shadow_blend_splits = blend
	add_child(sun)

	var floor_mesh := PlaneMesh.new()
	floor_mesh.size = Vector2(300, 300)
	var floor_mat := StandardMaterial3D.new()
	floor_mat.albedo_color = Color(0.8, 0.8, 0.8)
	floor_mat.roughness = 1.0
	var floor_instance := MeshInstance3D.new()
	floor_instance.mesh = floor_mesh
	floor_instance.material_override = floor_mat
	add_child(floor_instance)

	var cam := Camera3D.new()
	cam.position = Vector3(-4.0, 8.0, 3.0)
	cam.rotation_degrees = Vector3(-30.0, 0.0, 0.0)
	cam.fov = 60.0
	cam.far = 200.0
	add_child(cam)

	# Posts at these distances from the camera, measured along its view direction (this is what the shadow splits use).
	var distances := [4.0, 5.0, 5.5, 8.0, 10.0, 11.0, 20.0, 27.0, 40.0]
	var forward := -cam.basis.z
	var zs := PackedFloat32Array()
	var box := BoxMesh.new()
	box.size = Vector3(0.4, 2.0, 0.4)
	for d in distances:
		var z: float = cam.position.z + (d - (0.0 - cam.position.x) * forward.x - (0.0 - cam.position.y) * forward.y) / forward.z
		zs.append(z)
		var post := MeshInstance3D.new()
		post.mesh = box
		post.position = Vector3(0, 1.0, z)
		add_child(post)

	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	if out != "":
		img.save_png(out)

	var result := PackedStringArray()
	for di in distances.size():
		var d: float = distances[di]
		var zp := zs[di]
		# Floor brightness along x at the post's depth. The shadow runs from the post (x = 0) to the tip (about 2.9 m).
		var xs := PackedFloat32Array()
		var vals := PackedFloat32Array()
		var x := 1.5
		while x < 5.0:
			var screen := cam.unproject_position(Vector3(x, 0.0, zp))
			var c := img.get_pixel(clampi(int(screen.x), 0, img.get_width() - 1), clampi(int(screen.y), 0, img.get_height() - 1))
			xs.append(x)
			vals.append((c.r + c.g + c.b) / 3.0)
			x += 0.01
		# Find the tip edge: last big step from dark to bright.
		var lo := 1.0
		var hi := 0.0
		for v in vals:
			lo = minf(lo, v)
			hi = maxf(hi, v)
		var edge_start := -1
		var edge_end := -1
		var t10 := lo + (hi - lo) * 0.1
		var t90 := lo + (hi - lo) * 0.9
		# Walk from the far end back to the shadow.
		var k := vals.size() - 1
		while k > 0 and vals[k] < t90:
			k -= 1
		edge_end = k
		while k > 0 and vals[k] > t10:
			k -= 1
		edge_start = k
		var width_cm := (xs[edge_end] - xs[edge_start]) * 100.0
		result.append("%d:%.0f" % [int(d), width_cm])
	var setting := bool(ProjectSettings.get_setting("rendering/lights_and_shadows/directional_shadow/narrow_split_blend", false))
	print("BLEND narrow=", setting, " blend_splits=", blend, " ", " ".join(result))
	get_tree().quit()
