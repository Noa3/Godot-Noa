extends Node3D

# Draws a small scene (ground, rocks, a roof) and applies SurfaceWeather, then saves a screenshot.
# User arguments (after "--"):
#   --wet=<0..1>      wetness (default 0)
#   --snow=<0..1>     snow (default 0)
#   --off             do not add the SurfaceWeather node
#   --out=<file.png>  where to save the screenshot
#   --frames=<n>      frames to wait before the screenshot (default 60)
#   --time=<s>        advance animation time (ripples) by waiting this many seconds (default 0)
#   --layer           give the rocks a SurfaceLayerMaterial overlay first (needs the surface_layers module)
#   --reparent        remove the weather node with remove_child and add it again, then print how many meshes have the overlay
#   --shared          two meshes share one overlay material, only one is below the target: the shared material must stay untouched (prints SHARED ...)
#   --fade            use transition_to over 0.2 s instead of setting values directly

func _ready() -> void:
	var wet := 0.0
	var snow := 0.0
	var off := false
	var out := "user://shot.png"
	var frames := 60
	var fade := false
	var reparent := false
	var shared := false
	var layer := false
	var use_std := false
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--wet="):
			wet = float(a.substr(6))
		elif a.begins_with("--snow="):
			snow = float(a.substr(7))
		elif a == "--off":
			off = true
		elif a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))
		elif a == "--shared":
			shared = true
		elif a == "--reparent":
			reparent = true
		elif a == "--fade":
			fade = true
		elif a == "--layer":
			layer = true
		elif a == "--stdlayer":
			layer = true
			use_std = true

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
	sun.rotation_degrees = Vector3(-45, -30, 0)
	add_child(sun)

	var world := Node3D.new()
	world.name = "World"
	add_child(world)

	var stone := StandardMaterial3D.new()
	stone.albedo_color = Color(0.45, 0.4, 0.34)
	stone.roughness = 0.9
	var grass := StandardMaterial3D.new()
	grass.albedo_color = Color(0.28, 0.4, 0.18)
	grass.roughness = 0.95

	var ground := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(40, 40)
	ground.mesh = plane
	ground.material_override = stone
	world.add_child(ground)

	for i in 5:
		var rock := MeshInstance3D.new()
		var sphere := SphereMesh.new()
		sphere.radius = 0.6 + 0.2 * i
		sphere.height = sphere.radius * 1.6
		rock.mesh = sphere
		rock.material_override = grass if i % 2 == 0 else stone
		rock.position = Vector3(-4 + i * 2.2, sphere.height * 0.4, -3 - (i % 2) * 1.5)
		if layer:
			var moss = ClassDB.instantiate("SurfaceLayerMaterial") if not use_std else StandardMaterial3D.new()
			if use_std:
				moss.albedo_color = Color(0.2, 0.5, 0.1, 0.5)
				moss.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
			else:
				moss.albedo = Color(0.2, 0.5, 0.1)
				moss.coverage = 0.7
			rock.material_overlay = moss
		world.add_child(rock)

	var roof := MeshInstance3D.new()
	var box := BoxMesh.new()
	box.size = Vector3(4, 0.4, 3)
	roof.mesh = box
	roof.material_override = stone
	roof.position = Vector3(0, 1.6, 1.5)
	roof.rotation_degrees = Vector3(0, 0, 18)
	world.add_child(roof)
	var wall := MeshInstance3D.new()
	var wall_mesh := BoxMesh.new()
	wall_mesh.size = Vector3(0.4, 1.6, 3)
	wall.mesh = wall_mesh
	wall.material_override = stone
	wall.position = Vector3(-1.6, 0.8, 1.5)
	world.add_child(wall)

	var cam := Camera3D.new()
	cam.position = Vector3(0, 2.2, 6.5)
	cam.rotation_degrees = Vector3(-16, 0, 0)
	add_child(cam)

	var shared_overlay := StandardMaterial3D.new()
	var inside: MeshInstance3D
	var outside: MeshInstance3D
	if shared:
		shared_overlay.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
		shared_overlay.albedo_color = Color(1, 0, 0, 0.3)
		inside = MeshInstance3D.new()
		inside.mesh = SphereMesh.new()
		inside.position = Vector3(2, 0.5, 2)
		inside.material_overlay = shared_overlay
		world.add_child(inside)
		outside = MeshInstance3D.new()
		outside.mesh = SphereMesh.new()
		outside.position = Vector3(-2, 0.5, 2)
		outside.material_overlay = shared_overlay
		add_child(outside)

	if not off:
		var w = ClassDB.instantiate("SurfaceWeather")
		w.target = NodePath("../World")
		add_child(w)
		if fade:
			w.transition_to(wet, snow, 0.2)
		else:
			w.wetness = wet
			w.snow = snow

	if reparent and not off:
		var node := get_child(get_child_count() - 1)
		await get_tree().process_frame
		remove_child(node)
		await get_tree().process_frame
		var dry := 0
		for c in get_node("World").get_children():
			if c is MeshInstance3D and c.material_overlay:
				dry += 1
		add_child(node)
		await get_tree().process_frame
		var wet_n := 0
		var total := 0
		for c in get_node("World").get_children():
			if c is MeshInstance3D:
				total += 1
				if c.material_overlay:
					wet_n += 1
		print("REPARENT overlays while removed: ", dry, ", after add_child: ", wet_n, " of ", total)

	for i in frames:
		await get_tree().process_frame
	if shared:
		var ok := true
		ok = ok and outside.material_overlay == shared_overlay
		ok = ok and shared_overlay.next_pass == null
		ok = ok and inside.material_overlay != shared_overlay
		ok = ok and inside.material_overlay != null and inside.material_overlay.next_pass != null
		print("SHARED while wet: outside untouched=", outside.material_overlay == shared_overlay, " shared next_pass=", shared_overlay.next_pass, " inside has copy=", inside.material_overlay != shared_overlay, " ok=", ok)
		shared_overlay.albedo_color = Color(0, 1, 0, 0.3)
		await get_tree().process_frame
		print("SHARED copy follows the original: ", inside.material_overlay.albedo_color == Color(0, 1, 0, 0.3))
		var wn = get_child(get_child_count() - 1)
		for n in get_children():
			if n.get_class() == "SurfaceWeather":
				n.wetness = 0.0
				n.snow = 0.0
		await get_tree().process_frame
		print("SHARED dry again: inside has the original back=", inside.material_overlay == shared_overlay, " shared next_pass=", shared_overlay.next_pass)
	if layer:
		for c in get_node("World").get_children():
			if c is MeshInstance3D and c.material_overlay:
				print("overlay ", c.material_overlay, " next ", c.material_overlay.next_pass)
	get_viewport().get_texture().get_image().save_png(out)
	print("Saved ", out)
	get_tree().quit()
