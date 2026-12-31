extends Node3D

# Test of the SkinSweat node and of SkinMaterial.sweat_enabled: a 48 mm patch of a sphere (radius 100 mm) with UV2 = UV.
# Prints "SWEATNODE ..." lines: bead and drop counts after 4 and 10 seconds, the same again after reset() (the run must repeat exactly
# with the same seed), the share of wet texels, and whether the rendered patch differs from the dry one (the shader variant is in use).
# User arguments (after "--"): --size=1024 --amount=0.7 --seed=3

func _patch(n: int, half_mm: float, radius_mm: float) -> ArrayMesh:
	var verts := PackedVector3Array()
	var uvs := PackedVector2Array()
	var nors := PackedVector3Array()
	var tans := PackedFloat32Array()
	var idx := PackedInt32Array()
	for j in n + 1:
		for i in n + 1:
			var fx := float(i) / n
			var fy := float(j) / n
			var x := (fx * 2.0 - 1.0) * half_mm
			var y := (1.0 - fy * 2.0) * half_mm
			var z := sqrt(radius_mm * radius_mm - x * x - y * y) - radius_mm
			verts.append(Vector3(x, y, z) * 0.001)
			uvs.append(Vector2(fx, fy))
			var nn := Vector3(x, y, z + radius_mm) / radius_mm
			nors.append(nn)
			var tt := Vector3(1, 0, -x / (z + radius_mm)).normalized()
			tans.append_array([tt.x, tt.y, tt.z, 1.0])
	for j in n:
		for i in n:
			var a := j * (n + 1) + i
			var b := a + 1
			var c := a + n + 1
			var d := c + 1
			idx.append_array([a, b, c, b, d, c])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = verts
	arrays[Mesh.ARRAY_NORMAL] = nors
	arrays[Mesh.ARRAY_TANGENT] = tans
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_TEX_UV2] = uvs
	arrays[Mesh.ARRAY_INDEX] = idx
	var m := ArrayMesh.new()
	m.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return m


func _wet_share(tex: Texture2D) -> float:
	var img := tex.get_image()
	var wet := 0
	var n := 0
	for y in range(0, img.get_height(), 4):
		for x in range(0, img.get_width(), 4):
			n += 1
			if img.get_pixel(x, y).a > 0.5:
				wet += 1
	return float(wet) / n

func _grab() -> Image:
	await get_tree().process_frame
	await get_tree().process_frame
	await RenderingServer.frame_post_draw
	return get_viewport().get_texture().get_image()

func _ready() -> void:
	var args := {}
	for a in OS.get_cmdline_user_args():
		var kv: PackedStringArray = a.trim_prefix("--").split("=")
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	var size := int(args.get("size", 1024))
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.03, 0.03, 0.035)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.6, 0.65, 0.75)
	env.ambient_light_energy = 0.25
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, 0.16)
	cam.fov = 15.0
	add_child(cam)
	cam.current = true
	var key := DirectionalLight3D.new()
	key.rotation_degrees = Vector3(-30, -35, 0)
	add_child(key)
	var node := MeshInstance3D.new()
	node.name = "Patch"
	node.mesh = _patch(64, 24.0, 100.0)
	var mat := SkinMaterial.new()
	node.material_override = mat
	add_child(node)
	var dry := await _grab()

	var sweat := SkinSweat.new()
	sweat.target = NodePath("../Patch")
	sweat.map_size = SkinSweat.MAP_SIZE_1024 if size <= 1024 else SkinSweat.MAP_SIZE_2048
	sweat.amount = float(args.get("amount", 0.7))
	sweat.random_seed = int(args.get("seed", 3))
	sweat.running = false
	add_child(sweat)
	sweat.simulate(4.0)
	var s4 := sweat.get_statistics()
	print("SWEATNODE t=4 beads=%d drops=%d largest_drop_mm=%.2f" % [s4.beads, s4.drops, s4.largest_drop_radius_mm])
	sweat.simulate(6.0)
	var s10 := sweat.get_statistics()
	print("SWEATNODE t=10 beads=%d drops=%d largest_drop_mm=%.2f wet_share=%.3f" % [s10.beads, s10.drops, s10.largest_drop_radius_mm, _wet_share(sweat.get_sweat_texture())])
	var wet := await _grab()
	var diff := 0.0
	for y in range(0, dry.get_height(), 3):
		for x in range(0, dry.get_width(), 3):
			diff += absf(dry.get_pixel(x, y).get_luminance() - wet.get_pixel(x, y).get_luminance())
	print("SWEATNODE shader_variant=%s picture_changed=%s" % [str(mat.sweat_enabled), str(diff > 1.0)])
	sweat.reset()
	sweat.simulate(4.0)
	var r4 := sweat.get_statistics()
	print("SWEATNODE repeat beads=%d drops=%d same=%s" % [r4.beads, r4.drops, str(r4.beads == s4.beads and r4.drops == s4.drops)])
	get_tree().quit()
