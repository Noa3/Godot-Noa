extends Node3D
## Demo of the LOD Kit: a forest of 4000 trees in two layers (detailed model and baked impostors) that
## fade into each other. The trees are made here from cards and a painted leaf, baked into impostors when
## the scene starts, and placed with a LodForest.
##
## Keys: W/S/A/D move, Q/E down/up, Shift faster, I shows where the impostors are drawn, Escape quits.
## Command line (after --): --shot=out.png (saves an image and quits), --tint (impostors in red),
## --cam=x,y,z --yaw=degrees, --switch=130 (distance where the impostors start, for a 25 m tree).

const TREES := 4000
const AREA := 1100.0
const VARIANTS := 3

var forest: LodForest
var camera: Camera3D
var label: Label
var shot_path := ""
var shot_wait := 0
var baked := false
var speed := 25.0
var yaw := 0.0


func _ready() -> void:
	var tint := false
	var cam_position := Vector3(0.0, 2.2, -150.0)
	var switch_start := 130.0
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--shot="):
			shot_path = arg.get_slice("=", 1)
		elif arg == "--tint":
			tint = true
		elif arg.begins_with("--cam="):
			var v := arg.get_slice("=", 1).split_floats(",")
			cam_position = Vector3(v[0], v[1], v[2])
		elif arg.begins_with("--yaw="):
			yaw = float(arg.get_slice("=", 1))
		elif arg.begins_with("--switch="):
			switch_start = float(arg.get_slice("=", 1))
	_environment()
	camera = Camera3D.new()
	camera.position = cam_position
	camera.rotation_degrees = Vector3(-1.0, yaw, 0.0)
	camera.far = 8000.0
	camera.fov = 65.0
	add_child(camera)
	label = Label.new()
	label.position = Vector2(14.0, 10.0)
	label.add_theme_color_override("font_outline_color", Color.BLACK)
	label.add_theme_constant_override("outline_size", 6)
	var layer := CanvasLayer.new()
	layer.add_child(label)
	add_child(layer)

	label.text = "Baking impostors ..."
	# 1. the trees as models, 2. baked into impostors, 3. one forest with both layers
	var rng := RandomNumberGenerator.new()
	rng.seed = 1506
	var leaf := _leaf_texture(rng)
	var roots: Array[Node3D] = []
	var meshes: Array[ArrayMesh] = []
	var heights: Array[float] = []
	for v in VARIANTS:
		var height := 9.0 + 3.5 * v
		var mesh := _tree_mesh(rng, height, leaf, [Color(0.55, 0.8, 0.35), Color(0.35, 0.7, 0.3), Color(0.7, 0.8, 0.3)][v])
		var root := Node3D.new()
		var instance := MeshInstance3D.new()
		instance.mesh = mesh
		root.add_child(instance)
		root.set_meta("lod_through", 0.6)
		roots.append(root)
		meshes.append(mesh)
		heights.append(height)
	var started := Time.get_ticks_msec()
	var atlas: ImpostorAtlas = await ImpostorBaker.bake(self, roots)
	print("baked %d variants in %d ms" % [VARIANTS, Time.get_ticks_msec() - started])
	for root in roots:
		root.free()

	forest = LodForest.new()
	forest.atlas = atlas
	forest.switch_start = switch_start
	forest.switch_end = switch_start + 20.0
	forest.far_start = 0.0
	forest.far_end = 0.0
	for v in VARIANTS:
		forest.near_meshes.append(LodForest.convert_mesh(meshes[v], heights[v]))
	forest.debug_tint = tint
	add_child(forest)
	var transforms: Array[Transform3D] = []
	var variants := PackedInt32Array()
	for i in TREES:
		var position := Vector3(rng.randf_range(-AREA, AREA) * 0.5, 0.0, rng.randf_range(-AREA * 0.15, AREA))
		var scale := rng.randf_range(0.8, 1.35)
		var basis := Basis(Vector3.UP, rng.randf() * TAU).scaled(Vector3.ONE * scale)
		transforms.append(Transform3D(basis, position))
		variants.append(rng.randi() % VARIANTS)
	forest.build(transforms, variants)
	baked = true
	shot_wait = 0


func _process(delta: float) -> void:
	if not baked:
		return
	var move := Vector3.ZERO
	if Input.is_key_pressed(KEY_W):
		move.z -= 1.0
	if Input.is_key_pressed(KEY_S):
		move.z += 1.0
	if Input.is_key_pressed(KEY_A):
		move.x -= 1.0
	if Input.is_key_pressed(KEY_D):
		move.x += 1.0
	if Input.is_key_pressed(KEY_E):
		move.y += 1.0
	if Input.is_key_pressed(KEY_Q):
		move.y -= 1.0
	var fast := 4.0 if Input.is_key_pressed(KEY_SHIFT) else 1.0
	camera.position += camera.global_transform.basis * move * speed * fast * delta
	if Input.is_key_pressed(KEY_LEFT):
		camera.rotation_degrees.y += 60.0 * delta
	if Input.is_key_pressed(KEY_RIGHT):
		camera.rotation_degrees.y -= 60.0 * delta
	label.text = "LOD Kit demo   %d trees in %d chunks   %d fps\nW/S/A/D/Q/E move, Shift faster, arrows turn, I shows the impostors" % [
			forest.get_instance_count(), forest.get_chunk_count(), Engine.get_frames_per_second()]
	if shot_path != "":
		shot_wait += 1
		if shot_wait == 45:
			get_viewport().get_texture().get_image().save_png(shot_path)
			get_tree().quit()


func _unhandled_key_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed:
		if event.keycode == KEY_I and forest != null:
			forest.debug_tint = not forest.debug_tint
		elif event.keycode == KEY_ESCAPE:
			get_tree().quit()


func _environment() -> void:
	var sky_material := ProceduralSkyMaterial.new()
	sky_material.sky_top_color = Color(0.28, 0.45, 0.78)
	sky_material.sky_horizon_color = Color(0.72, 0.8, 0.88)
	sky_material.ground_horizon_color = Color(0.6, 0.66, 0.6)
	var sky := Sky.new()
	sky.sky_material = sky_material
	var environment := Environment.new()
	environment.background_mode = Environment.BG_SKY
	environment.sky = sky
	environment.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	environment.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	environment.fog_enabled = true
	environment.fog_light_color = Color(0.72, 0.8, 0.88)
	environment.fog_density = 0.0004
	var world_environment := WorldEnvironment.new()
	world_environment.environment = environment
	add_child(world_environment)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-38.0, -35.0, 0.0)
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = 220.0
	add_child(sun)
	var ground := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(8000.0, 8000.0)
	var material := StandardMaterial3D.new()
	material.albedo_color = Color(0.28, 0.36, 0.14)
	material.roughness = 1.0
	plane.material = material
	ground.mesh = plane
	add_child(ground)


## A blob of leaf with a dark rim and a vein, on a transparent background.
func _leaf_texture(rng: RandomNumberGenerator) -> ImageTexture:
	var size := 64
	var image := Image.create_empty(size, size, true, Image.FORMAT_RGBA8)
	for y in size:
		for x in size:
			var u := (float(x) + 0.5) / size * 2.0 - 1.0
			var v := (float(y) + 0.5) / size * 2.0 - 1.0
			var d := Vector2(u * 1.0, v * 0.62).length()
			var rim := 0.82 + 0.1 * sin(atan2(v, u) * 5.0)
			if d < rim:
				var shade := 0.78 + 0.22 * (1.0 - d / rim) + rng.randf_range(-0.04, 0.04)
				if absf(u) < 0.04:
					shade *= 1.15
				image.set_pixel(x, y, Color(shade * 0.9, shade, shade * 0.75, 1.0))
			else:
				image.set_pixel(x, y, Color(0.4, 0.5, 0.3, 0.0))
	image.generate_mipmaps()
	return ImageTexture.create_from_image(image)


## A tree: a tapering trunk and a crown of leaf cards, as one mesh with two surfaces.
func _tree_mesh(rng: RandomNumberGenerator, height: float, leaf: Texture2D, tint: Color) -> ArrayMesh:
	var mesh := ArrayMesh.new()
	var trunk := CylinderMesh.new()
	trunk.top_radius = 0.08 * height / 10.0
	trunk.bottom_radius = 0.22 * height / 10.0
	trunk.height = height * 0.7
	trunk.radial_segments = 8
	trunk.rings = 4
	var trunk_arrays := trunk.surface_get_arrays(0)
	var vertices: PackedVector3Array = trunk_arrays[Mesh.ARRAY_VERTEX]
	for i in vertices.size():
		vertices[i].y += height * 0.35
	trunk_arrays[Mesh.ARRAY_VERTEX] = vertices
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, trunk_arrays)
	var trunk_material := StandardMaterial3D.new()
	trunk_material.albedo_color = Color(0.3, 0.21, 0.13)
	trunk_material.roughness = 1.0
	mesh.surface_set_material(0, trunk_material)

	var crown_center := Vector3(0.0, height * 0.66, 0.0)
	var crown_radius := Vector3(height * 0.3, height * 0.32, height * 0.3)
	var verts := PackedVector3Array()
	var norms := PackedVector3Array()
	var uvs := PackedVector2Array()
	var indices := PackedInt32Array()
	for n in 170:
		var p := Vector3(rng.randfn(), rng.randfn(), rng.randfn()).limit_length(1.0)
		var center := crown_center + p * crown_radius
		var normal := (p + Vector3(0.0, 0.3, 0.0)).normalized() if p.length() > 0.01 else Vector3.UP
		var right := normal.cross(Vector3(rng.randf_range(-1.0, 1.0), rng.randf_range(-1.0, 1.0), rng.randf_range(-1.0, 1.0))).normalized()
		var up := right.cross(normal)
		var half := rng.randf_range(0.7, 1.1) * height / 10.0
		var base := verts.size()
		for corner in [Vector2(-1, -1), Vector2(1, -1), Vector2(1, 1), Vector2(-1, 1)]:
			verts.append(center + right * corner.x * half + up * corner.y * half * 0.75)
			norms.append(normal)
			uvs.append(Vector2(corner.x * 0.5 + 0.5, 0.5 - corner.y * 0.5))
		indices.append_array([base, base + 1, base + 2, base, base + 2, base + 3])
	var crown_arrays := []
	crown_arrays.resize(Mesh.ARRAY_MAX)
	crown_arrays[Mesh.ARRAY_VERTEX] = verts
	crown_arrays[Mesh.ARRAY_NORMAL] = norms
	crown_arrays[Mesh.ARRAY_TEX_UV] = uvs
	crown_arrays[Mesh.ARRAY_INDEX] = indices
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, crown_arrays)
	var leaf_material := StandardMaterial3D.new()
	leaf_material.albedo_texture = leaf
	leaf_material.albedo_color = tint
	leaf_material.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR
	leaf_material.alpha_scissor_threshold = 0.5
	leaf_material.cull_mode = BaseMaterial3D.CULL_DISABLED
	leaf_material.roughness = 0.9
	mesh.surface_set_material(1, leaf_material)
	return mesh
