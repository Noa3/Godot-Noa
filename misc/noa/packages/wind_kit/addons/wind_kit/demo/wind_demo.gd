extends Node3D
## Demo of the Wind Kit: a meadow of grass, a few trees and the wind that moves them.
##
## Keys: 1 calm, 2 fair weather, 3 rain front, 4 storm; Left / Right turn the wind; Space freezes it.
## Command line (after --): --storm=0.9 --bearing=270 --shot=out.png (saves an image and quits).

const GRASS_SHADER := preload("res://addons/wind_kit/wind_grass.gdshader")
const TREE_SHADER := preload("res://addons/wind_kit/wind_tree.gdshader")
const MEADOW_SIZE := 44.0
const TUFTS := 20000

var wind: WindSystem
var label: Label
var shot_path := ""
var shot_frames := 0


func _ready() -> void:
	wind = WindSystem.new()
	wind.name = "WindSystem"
	add_child(wind)
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--storm="):
			wind.storminess = float(arg.get_slice("=", 1))
		elif arg.begins_with("--bearing="):
			wind.bearing_from = float(arg.get_slice("=", 1))
		elif arg.begins_with("--shot="):
			shot_path = arg.get_slice("=", 1)
	wind.snap()

	_build_environment()
	_build_ground()
	_build_grass()
	_build_trees()
	_build_hud()


func _process(_delta: float) -> void:
	var s := wind.state
	label.text = "Wind Kit demo\nstorminess %.2f   from %d deg   strength %.1f   gust bands %.0f m\n1 calm   2 fair   3 rain front   4 storm   Left/Right turn   Space freeze" % [
			wind.storminess, int(wind.bearing_from), s.strength, s.gust_wavelength]
	if shot_path != "":
		shot_frames += 1
		if shot_frames == 90:
			get_viewport().get_texture().get_image().save_png(shot_path)
			get_tree().quit()


func _unhandled_key_input(event: InputEvent) -> void:
	if not (event is InputEventKey and event.pressed):
		return
	match event.keycode:
		KEY_1: wind.storminess = 0.0
		KEY_2: wind.storminess = 0.18
		KEY_3: wind.storminess = 0.5
		KEY_4: wind.storminess = 0.9
		KEY_LEFT: wind.bearing_from -= 30.0
		KEY_RIGHT: wind.bearing_from += 30.0
		KEY_SPACE: wind.time_scale = 0.0 if wind.time_scale > 0.0 else 1.0


func _build_environment() -> void:
	var sky_material := ProceduralSkyMaterial.new()
	sky_material.sky_top_color = Color(0.25, 0.42, 0.75)
	sky_material.sky_horizon_color = Color(0.68, 0.78, 0.88)
	sky_material.ground_horizon_color = Color(0.55, 0.6, 0.55)
	var sky := Sky.new()
	sky.sky_material = sky_material
	var environment := Environment.new()
	environment.background_mode = Environment.BG_SKY
	environment.sky = sky
	environment.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	environment.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var world_environment := WorldEnvironment.new()
	world_environment.environment = environment
	add_child(world_environment)

	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-42.0, -35.0, 0.0)
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = 60.0
	add_child(sun)

	var camera := Camera3D.new()
	camera.position = Vector3(0.0, 1.7, 17.0)
	camera.rotation_degrees = Vector3(-6.0, 0.0, 0.0)
	camera.fov = 70.0
	camera.current = true
	add_child(camera)


func _build_ground() -> void:
	var mesh := PlaneMesh.new()
	mesh.size = Vector2(MEADOW_SIZE * 3.0, MEADOW_SIZE * 3.0)
	var material := StandardMaterial3D.new()
	material.albedo_color = Color(0.20, 0.17, 0.08)
	material.roughness = 1.0
	mesh.material = material
	var ground := MeshInstance3D.new()
	ground.mesh = mesh
	add_child(ground)


## One tuft: three crossed, tapering quads, 0.6 m tall, standing on y = 0.
func _tuft_mesh() -> ArrayMesh:
	var vertices := PackedVector3Array()
	var normals := PackedVector3Array()
	var indices := PackedInt32Array()
	var height := 0.6
	for i in 3:
		var a := PI * float(i) / 3.0
		var along := Vector3(cos(a), 0.0, sin(a))
		var base := vertices.size()
		var half_width := 0.07
		var tip_width := 0.004
		vertices.append_array([
			-along * half_width, along * half_width,
			-along * half_width * 0.6 + Vector3.UP * height * 0.5, along * half_width * 0.6 + Vector3.UP * height * 0.5,
			-along * tip_width + Vector3.UP * height, along * tip_width + Vector3.UP * height,
		])
		for v in 6:
			normals.append(Vector3.UP)
		indices.append_array([base, base + 1, base + 2, base + 1, base + 3, base + 2,
				base + 2, base + 3, base + 4, base + 3, base + 5, base + 4])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_INDEX] = indices
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return mesh


func _build_grass() -> void:
	var material := ShaderMaterial.new()
	material.shader = GRASS_SHADER
	material.set_shader_parameter("blade_height", 0.6)
	material.set_shader_parameter("amplitude", 0.07)
	var multimesh := MultiMesh.new()
	multimesh.transform_format = MultiMesh.TRANSFORM_3D
	multimesh.mesh = _tuft_mesh()
	multimesh.instance_count = TUFTS
	var rng := RandomNumberGenerator.new()
	rng.seed = 1506
	for i in TUFTS:
		var position := Vector3(rng.randf_range(-MEADOW_SIZE, MEADOW_SIZE) * 0.5, 0.0,
				rng.randf_range(-MEADOW_SIZE, MEADOW_SIZE) * 0.5 - 4.0)
		var basis := Basis(Vector3.UP, rng.randf() * TAU).scaled(Vector3.ONE * rng.randf_range(0.7, 1.4))
		multimesh.set_instance_transform(i, Transform3D(basis, position))
	var instance := MultiMeshInstance3D.new()
	instance.multimesh = multimesh
	instance.material_override = material
	instance.custom_aabb = AABB(Vector3(-MEADOW_SIZE, -1.0, -MEADOW_SIZE), Vector3(MEADOW_SIZE * 2.0, 4.0, MEADOW_SIZE * 2.0))
	add_child(instance)


func _build_trees() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 42
	var trunk_material := ShaderMaterial.new()
	trunk_material.shader = TREE_SHADER
	trunk_material.set_shader_parameter("albedo", Color(0.28, 0.20, 0.12))
	trunk_material.set_shader_parameter("tree_height", 6.0)
	trunk_material.set_shader_parameter("flutter", 0.0)
	var crown_material := ShaderMaterial.new()
	crown_material.shader = TREE_SHADER
	crown_material.set_shader_parameter("tree_height", 6.0)
	var spots := [Vector2(-9.0, -6.0), Vector2(-3.5, -12.0), Vector2(5.0, -9.0), Vector2(10.5, -3.0), Vector2(-12.0, 2.0), Vector2(1.5, -17.0)]
	for spot in spots:
		var tree := Node3D.new()
		tree.position = Vector3(spot.x, 0.0, spot.y)
		tree.scale = Vector3.ONE * rng.randf_range(0.85, 1.25)
		var trunk_mesh := CylinderMesh.new()
		trunk_mesh.top_radius = 0.12
		trunk_mesh.bottom_radius = 0.2
		trunk_mesh.height = 3.4
		trunk_mesh.radial_segments = 8
		trunk_mesh.rings = 8
		var trunk := MeshInstance3D.new()
		trunk.mesh = trunk_mesh
		trunk.material_override = trunk_material
		trunk.position.y = 1.7
		tree.add_child(trunk)
		var crown_mesh := SphereMesh.new()
		crown_mesh.radius = 1.9
		crown_mesh.height = 3.8
		crown_mesh.radial_segments = 24
		crown_mesh.rings = 16
		var crown := MeshInstance3D.new()
		crown.mesh = crown_mesh
		crown.material_override = crown_material
		crown.position.y = 4.4
		tree.add_child(crown)
		add_child(tree)


func _build_hud() -> void:
	var layer := CanvasLayer.new()
	label = Label.new()
	label.position = Vector2(14.0, 10.0)
	label.add_theme_color_override("font_color", Color.WHITE)
	label.add_theme_color_override("font_outline_color", Color.BLACK)
	label.add_theme_constant_override("outline_size", 6)
	layer.add_child(label)
	add_child(layer)
