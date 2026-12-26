extends Node3D

# Draws rocks and a wall with and without SurfaceLayerMaterial overlays and saves a screenshot.
# User arguments (after "--"):
#   --off             do not set the overlays
#   --world           use world space mapping
#   --coverage=<0..1> moss coverage (default 0.5)
#   --out=<file.png>  where to save the screenshot
#   --frames=<n>      frames to wait before the screenshot (default 60)

func _ready() -> void:
	var off := false
	var world := false
	var coverage := 0.5
	var out := "user://shot.png"
	var frames := 60
	for a in OS.get_cmdline_user_args():
		if a == "--off":
			off = true
		elif a == "--world":
			world = true
		elif a.begins_with("--coverage="):
			coverage = float(a.substr(11))
		elif a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))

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
	sun.rotation_degrees = Vector3(-40, -30, 0)
	add_child(sun)

	# Textures for the layers, made here: a leafy albedo and a normal map from tiling value noise (no noise module needed).
	var size := 128
	var height := PackedFloat32Array()
	height.resize(size * size)
	for y in size:
		for x in size:
			var v := 0.0
			var amp := 0.5
			for o in 4:
				var cells := 8 << o
				var fx := float(x) / size * cells
				var fy := float(y) / size * cells
				var ix := int(floor(fx))
				var iy := int(floor(fy))
				var tx := fx - ix
				var ty := fy - iy
				tx = tx * tx * (3.0 - 2.0 * tx)
				ty = ty * ty * (3.0 - 2.0 * ty)
				var a0 := _hash(ix % cells, iy % cells, o)
				var b0 := _hash((ix + 1) % cells, iy % cells, o)
				var c0 := _hash(ix % cells, (iy + 1) % cells, o)
				var d0 := _hash((ix + 1) % cells, (iy + 1) % cells, o)
				v += amp * lerpf(lerpf(a0, b0, tx), lerpf(c0, d0, tx), ty)
				amp *= 0.5
			height[y * size + x] = v / 0.9375
	var albedo_img := Image.create(size, size, false, Image.FORMAT_RGB8)
	var normal_img := Image.create(size, size, false, Image.FORMAT_RGB8)
	for y in size:
		for x in size:
			var h := height[y * size + x]
			albedo_img.set_pixel(x, y, Color(0.05, 0.18, 0.03).lerp(Color(0.35, 0.55, 0.12), h))
			var hx := height[y * size + (x + 1) % size] - height[y * size + (x + size - 1) % size]
			var hy := height[((y + 1) % size) * size + x] - height[((y + size - 1) % size) * size + x]
			var n := Vector3(-hx * 12.0, -hy * 12.0, 1.0).normalized()
			normal_img.set_pixel(x, y, Color(n.x * 0.5 + 0.5, n.y * 0.5 + 0.5, n.z * 0.5 + 0.5))
	albedo_img.generate_mipmaps()
	normal_img.generate_mipmaps()
	var albedo_tex := ImageTexture.create_from_image(albedo_img)
	var normal_tex := ImageTexture.create_from_image(normal_img)

	var moss := SurfaceLayerMaterial.new()
	moss.albedo_texture = albedo_tex
	moss.normal_texture = normal_tex
	moss.roughness = 0.9
	moss.coverage = coverage
	moss.world_space = world
	moss.uv_scale = 1.0

	var dirt := SurfaceLayerMaterial.new()
	dirt.albedo = Color(0.25, 0.17, 0.1)
	dirt.direction = Vector3(0, 1, 0)
	dirt.coverage = 1.0
	dirt.noise_strength = 0.8
	dirt.height_mode = SurfaceLayerMaterial.HEIGHT_BELOW
	dirt.height_base = 0.1
	dirt.height_range = 0.9
	dirt.roughness = 1.0
	dirt.world_space = true

	var stone := StandardMaterial3D.new()
	stone.albedo_color = Color(0.5, 0.48, 0.45)
	stone.roughness = 0.85

	var ground := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(40, 40)
	ground.mesh = plane
	var gm := StandardMaterial3D.new()
	gm.albedo_color = Color(0.4, 0.37, 0.33)
	ground.material_override = gm
	add_child(ground)

	for i in 4:
		var rock := MeshInstance3D.new()
		var sphere := SphereMesh.new()
		sphere.radius = 0.7 + 0.15 * i
		sphere.height = sphere.radius * 1.7
		rock.mesh = sphere
		rock.material_override = stone
		rock.position = Vector3(-3.2 + i * 2.0, sphere.height * 0.4, -1.0)
		if not off:
			rock.material_overlay = moss
		add_child(rock)

	var wall := MeshInstance3D.new()
	var box := BoxMesh.new()
	box.size = Vector3(6, 2, 0.5)
	wall.mesh = box
	wall.material_override = stone
	wall.position = Vector3(0, 1.0, -3.2)
	if not off:
		wall.material_overlay = dirt
	add_child(wall)

	var cam := Camera3D.new()
	cam.position = Vector3(0, 2.2, 5.5)
	cam.rotation_degrees = Vector3(-14, 0, 0)
	add_child(cam)

	for i in frames:
		await get_tree().process_frame
	get_viewport().get_texture().get_image().save_png(out)
	print("Saved ", out)
	get_tree().quit()


func _hash(x: int, y: int, o: int) -> float:
	var h := (x * 374761393 + y * 668265263 + o * 2147483647) & 0x7fffffff
	h = ((h ^ (h >> 13)) * 1274126177) & 0x7fffffff
	return float(h & 0xffff) / 65535.0
