extends Node3D
## Demo of the Spline Kit: hills with a river valley, a road that follows the ground with worn markings, curbs and
## soft shoulders, a wooden fence with posts, street lamps, rocks along the river, trees, skid marks, a river with
## flowing water. Roads, fences and water are all made from Path3D curves by the kit's nodes.
## Everything (textures too) is built here in code. Run it with F5, or take a picture:
##   godot --path . -- --shot=out.png --view=overview|road|fence|river|paint|car|top [--wet]

var _shot := ""
var _view := "overview"
var _terrain: DemoTerrain
var _road_path: Path3D
var _river_path: Path3D
var _road_mesh: SplineMesh3D
var _car: SplineFollower3D

const RIVER_XZ := [Vector2(-135, -30), Vector2(-90, -22), Vector2(-48, -36), Vector2(-5, -26), Vector2(38, -12), Vector2(80, -26), Vector2(135, -12)]
const ROAD_XZ := [Vector2(-125, 24), Vector2(-80, 14), Vector2(-38, 30), Vector2(8, 18), Vector2(48, 34), Vector2(90, 17), Vector2(125, 28)]


func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--shot="):
			_shot = a.substr(7)
		elif a.begins_with("--view="):
			_view = a.substr(7)
	_build_world()
	_build_terrain()
	_build_river()
	_build_road()
	_build_fence()
	_build_lamps_and_trees()
	_build_rocks()
	_build_car()
	_place_camera()
	if _shot != "":
		for i in 8:
			await get_tree().process_frame
		get_viewport().get_texture().get_image().save_png(_shot)
		print("saved ", _shot)
		get_tree().quit()


func _build_world() -> void:
	var sky_material := ProceduralSkyMaterial.new()
	sky_material.sky_top_color = Color(0.18, 0.38, 0.75)
	sky_material.sky_horizon_color = Color(0.62, 0.76, 0.9)
	sky_material.ground_horizon_color = Color(0.62, 0.72, 0.8)
	sky_material.ground_bottom_color = Color(0.3, 0.36, 0.3)
	sky_material.sun_angle_max = 25.0
	sky_material.sun_curve = 0.12
	var sky := Sky.new()
	sky.sky_material = sky_material
	var env := WorldEnvironment.new()
	env.environment = Environment.new()
	env.environment.background_mode = Environment.BG_SKY
	env.environment.sky = sky
	env.environment.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.environment.ambient_light_energy = 0.9
	env.environment.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.environment.tonemap_mode = Environment.TONE_MAPPER_ACES
	env.environment.tonemap_white = 6.0
	env.environment.fog_enabled = true
	env.environment.fog_light_color = Color(0.66, 0.77, 0.9)
	env.environment.fog_density = 0.0011
	env.environment.fog_sky_affect = 0.25
	env.environment.ssao_enabled = true
	env.environment.ssao_radius = 1.2
	env.environment.ssao_intensity = 1.6
	add_child(env)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-38, -58, 0)
	sun.light_energy = 1.35
	sun.light_color = Color(1.0, 0.95, 0.86)
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = 170.0
	sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_4_SPLITS
	sun.shadow_bias = 0.04
	sun.shadow_normal_bias = 1.2
	add_child(sun)


func _build_terrain() -> void:
	_terrain = DemoTerrain.new()
	_terrain.name = "Terrain"
	for p in RIVER_XZ:
		_terrain.river_points.push_back(p)
	var material := ShaderMaterial.new()
	material.shader = load("res://addons/spline_kit/demo/demo_terrain.gdshader")
	material.set_shader_parameter("grass_tex", DemoTextures.grass())
	material.set_shader_parameter("dirt_tex", DemoTextures.dirt())
	material.set_shader_parameter("rock_tex", DemoTextures.rock())
	material.set_shader_parameter("patch_tex", ImageTexture.create_from_image(DemoTextures.noise(Vector2i(256, 256), 81, 0.02, 3)))
	add_child(_terrain)
	_terrain.build(material)


# A smooth Path3D through the points. [param ground]: the points sit on the terrain.
func _path(points: Array, node_name: String, y := 0.0) -> Path3D:
	var path := Path3D.new()
	path.name = node_name
	path.curve = Curve3D.new()
	var count := points.size()
	for i in count:
		var p := Vector3(points[i].x, y, points[i].y)
		var prev := Vector3(points[maxi(i - 1, 0)].x, y, points[maxi(i - 1, 0)].y)
		var next := Vector3(points[mini(i + 1, count - 1)].x, y, points[mini(i + 1, count - 1)].y)
		var tangent := (next - prev) * 0.2
		path.curve.add_point(p, -tangent, tangent)
	add_child(path)
	return path


func _material(albedo: Texture2D, normal: Texture2D = null, roughness := 0.8, uv_scale := Vector3.ONE) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_texture = albedo
	if normal != null:
		m.normal_enabled = true
		m.normal_texture = normal
		m.normal_scale = 1.0
	m.roughness = roughness
	m.uv1_scale = uv_scale
	return m


func _build_road() -> void:
	_road_path = _path(ROAD_XZ.map(func(p): return p), "Road")
	var asphalt := DemoTextures.asphalt()
	var road_material := _material(asphalt["albedo"], asphalt["normal"], 1.0)
	road_material.roughness_texture = asphalt["roughness"]
	road_material.roughness_texture_channel = BaseMaterial3D.TEXTURE_CHANNEL_RED
	var concrete := DemoTextures.concrete()
	var curb_material := _material(concrete["albedo"], concrete["normal"], 0.9, Vector3(2, 2, 1))
	var verge_material := _material(DemoTextures.dirt(), null, 1.0, Vector3(1, 1, 1))
	verge_material.albedo_color = Color(0.82, 0.8, 0.72)
	verge_material.uv1_triplanar = true
	verge_material.uv1_scale = Vector3(0.3, 0.3, 0.3)
	var road := SplineMesh3D.new()
	road.name = "RoadMesh"
	road.profile = SplineProfile.road(6.4, 0.12, 0.35, 2.6)
	road.materials = [road_material, curb_material, verge_material]
	road.uv_length = 8.0
	road.segment_length = 0.8
	road.section_length = 40.0
	road.lod_distance = 110.0
	road.ground_mode = SplineGround.Mode.METHOD
	road.ground_node = _terrain.get_path()
	road.ground_offset = 0.08
	road.ground_cut = 0.0
	road.ground_smoothing = 6.0
	_road_path.add_child(road)
	_road_mesh = road
	# Skid marks: ribbons lying on the road. The road node knows where its surface is.
	var length := _road_path.curve.get_baked_length()
	for lane: float in [-1.05, 1.05]:
		var skid := RibbonLine3D.new()
		skid.alignment = RibbonLine3D.Alignment.LOCAL_Y
		skid.width_multiplier = 0.3
		skid.corner_vertices = 3
		skid.end_cap_vertices = 5
		skid.color_gradient = skid_gradient()
		skid.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		_road_path.add_child(skid)
		var points := PackedVector3Array()
		var o := length * 0.34 + 3.0
		while o < length * 0.34 + 26.0:
			var frame := road.sample_frame(o)
			points.push_back(frame.origin + frame.basis.x * (lane + sin(o * 0.3) * 0.3) + frame.basis.y * 0.012)
			o += 0.5
		skid.positions = points


## Dark rubber that fades in and out. A new Gradient has two points (black and white): set both ends first, then add the
## middle one, otherwise the white default stays at the end.
static func skid_gradient() -> Gradient:
	var fade := Gradient.new()
	fade.set_color(0, Color(0.03, 0.03, 0.03, 0.0))
	fade.set_color(1, Color(0.03, 0.03, 0.03, 0.0))
	fade.add_point(0.15, Color(0.03, 0.03, 0.03, 0.85))
	fade.add_point(0.85, Color(0.03, 0.03, 0.03, 0.85))
	return fade


func _build_fence() -> void:
	# The fence runs on the left of the road, 5.6 m from the center line.
	var curve := _road_path.curve
	var length := curve.get_baked_length()
	var points: Array = []
	var o := 0.0
	while o <= length:
		var frame := curve.sample_baked_with_rotation(minf(o, length - 0.001), true, true)
		var p := frame.origin - frame.basis.x * 5.6
		points.push_back(Vector2(p.x, p.z))
		o += 9.0
	var fence_path := _path(points, "Fence")
	var wood := DemoTextures.wood()
	var rail_material := _material(wood["albedo"], wood["normal"], 0.85, Vector3(1, 1, 1))
	for height: float in [0.5, 0.98]:
		var rail := SplineMesh3D.new()
		rail.profile = SplineProfile.box(0.07, 0.16, false)
		rail.materials = [rail_material]
		rail.uv_length = 2.0
		rail.segment_length = 0.5
		rail.ground_mode = SplineGround.Mode.METHOD
		rail.ground_node = _terrain.get_path()
		rail.ground_offset = height
		rail.ground_smoothing = 0.8
		fence_path.add_child(rail)
	var posts := SplineScatter3D.new()
	var piece := SplinePiece.new()
	piece.mesh = DemoProps.post(1.5, 0.14)
	piece.material = _material(wood["albedo"], wood["normal"], 0.85, Vector3(0.5, 2, 1))
	piece.offset = Vector3(0, 0.12, 0)
	posts.body = piece
	posts.spacing = 2.5
	posts.random_yaw_degrees = 6.0
	posts.ground_mode = SplineGround.Mode.METHOD
	posts.ground_node = _terrain.get_path()
	posts.height_offset = 0.45
	posts.view_distance = 200.0
	fence_path.add_child(posts)


func _build_lamps_and_trees() -> void:
	var metal := StandardMaterial3D.new()
	metal.albedo_color = Color(0.2, 0.22, 0.24)
	metal.metallic = 0.7
	metal.roughness = 0.4
	var lamps := SplineScatter3D.new()
	lamps.name = "Lamps"
	var lamp := SplinePiece.new()
	lamp.mesh = DemoProps.lamp()
	lamp.material = metal
	lamp.offset = Vector3(0, 3.0, 0)
	lamps.body = lamp
	lamps.side = SplineScatter3D.Side.RIGHT
	lamps.lateral_offset = 4.4
	lamps.spacing = 34.0
	lamps.start_distance = 10.0
	lamps.end_distance = 10.0
	lamps.face_curve = true
	lamps.ground_mode = SplineGround.Mode.METHOD
	lamps.ground_node = _terrain.get_path()
	lamps.align_to_ground = 0.0
	_road_path.add_child(lamps)

	var trees := SplineScatter3D.new()
	trees.name = "Trees"
	var tree := SplinePiece.new()
	tree.mesh = DemoProps.tree()
	var bark := StandardMaterial3D.new()
	bark.albedo_color = Color(0.25, 0.17, 0.11)
	bark.roughness = 1.0
	var needles := StandardMaterial3D.new()
	needles.albedo_color = Color(0.09, 0.22, 0.1)
	needles.roughness = 0.95
	tree.mesh.surface_set_material(0, bark)
	tree.mesh.surface_set_material(1, needles)
	trees.body = tree
	trees.side = SplineScatter3D.Side.RIGHT
	trees.lateral_offset = 24.0
	trees.lateral_jitter = 14.0
	trees.spacing = 8.0
	trees.spacing_jitter = 0.6
	trees.random_yaw_degrees = 180.0
	trees.scale_min = 0.8
	trees.scale_max = 1.6
	trees.height_offset = -0.1
	trees.align_to_curve = false
	trees.ground_mode = SplineGround.Mode.METHOD
	trees.ground_node = _terrain.get_path()
	trees.seed = 5
	_road_path.add_child(trees)


func _build_river() -> void:
	var water_level := -0.78
	_river_path = _path(RIVER_XZ, "River", water_level)
	var water_material := ShaderMaterial.new()
	water_material.shader = load("res://addons/spline_kit/spline_water.gdshader")
	water_material.set_shader_parameter("wave_normal_a", DemoTextures.water_normal(91, 0.02))
	water_material.set_shader_parameter("wave_normal_b", DemoTextures.water_normal(92, 0.045))
	water_material.set_shader_parameter("foam_texture", DemoTextures.foam())
	var water := SplineMesh3D.new()
	water.name = "Water"
	water.profile = SplineProfile.flat(17.0)
	water.materials = [water_material]
	water.segment_length = 2.0
	water.uv_length = 8.0
	water.uv_across = 2.0
	water.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	_river_path.add_child(water)


func _build_car() -> void:
	# A car that drives the road: the follower takes position and tilt from the road surface (ground included).
	_car = SplineFollower3D.new()
	_car.name = "CarFollower"
	_car.speed = 14.0
	_car.acceleration = 4.0
	_car.loop_mode = SplineFollower3D.LoopMode.LOOP
	_car.look_ahead = 3.0
	_car.rotation_smoothing = 12.0
	_car.lateral_offset = 1.6
	_car.autoplay = _shot == ""
	_road_path.add_child(_car)
	_car.surface = _car.get_path_to(_road_mesh)
	_car.add_child(DemoProps.car())
	_car.distance = _road_path.curve.get_baked_length() * 0.34 + 17.0
	# the road mesh is built after this node's first frame; place the car once more then
	_place_car_later.call_deferred()


func _place_car_later() -> void:
	await get_tree().process_frame
	_car.distance = _car.distance


func _build_rocks() -> void:
	var rocks := SplineScatter3D.new()
	rocks.name = "Rocks"
	var rock_material := StandardMaterial3D.new()
	rock_material.albedo_texture = DemoTextures.rock()
	rock_material.roughness = 0.95
	rock_material.uv1_scale = Vector3(1.5, 1.5, 1)
	for i in 3:
		var piece := SplinePiece.new()
		piece.mesh = DemoProps.rock(4 + i * 7)
		piece.material = rock_material
		if i == 0:
			rocks.body = piece
	rocks.side = SplineScatter3D.Side.BOTH
	rocks.lateral_offset = 5.2
	rocks.lateral_jitter = 3.0
	rocks.spacing = 6.0
	rocks.spacing_jitter = 0.5
	rocks.random_yaw_degrees = 180.0
	rocks.scale_min = 0.35
	rocks.scale_max = 1.5
	rocks.align_to_curve = false
	rocks.height_offset = 0.05
	rocks.slope_sink = 0.9
	rocks.ground_mode = SplineGround.Mode.METHOD
	rocks.ground_node = _terrain.get_path()
	rocks.seed = 17
	_river_path.add_child(rocks)


func _place_camera() -> void:
	var cam := Camera3D.new()
	add_child(cam)
	var road_curve := _road_path.curve
	var river_curve := _river_path.curve
	match _view:
		"road":
			var f := road_curve.sample_baked_with_rotation(road_curve.get_baked_length() * 0.34, true, true)
			var at := _road_path.global_transform * f.origin
			cam.global_position = at + Vector3(0, 1.4, 0) - (-f.basis.z) * 2.0 + f.basis.x * 1.0
			cam.global_position.y = _terrain.get_height_at(cam.global_position) + 1.5
			cam.look_at(at + (-f.basis.z) * 22.0 + Vector3(0, 0.2, 0))
		"fence":
			var f2 := road_curve.sample_baked_with_rotation(road_curve.get_baked_length() * 0.18, true, true)
			var at2 := _road_path.global_transform * f2.origin
			cam.global_position = at2 - f2.basis.x * 2.6 + (-f2.basis.z) * -4.0
			cam.global_position.y = _terrain.get_height_at(cam.global_position) + 1.4
			cam.look_at(at2 - f2.basis.x * 5.6 + (-f2.basis.z) * 20.0 + Vector3(0, 0.6, 0))
		"river":
			var f3 := river_curve.sample_baked_with_rotation(river_curve.get_baked_length() * 0.55, true, true)
			var at3 := _river_path.global_transform * f3.origin
			cam.global_position = at3 + f3.basis.x * 6.5 + Vector3(0, 2.4, 0) - (-f3.basis.z) * 8.0
			cam.global_position.y = _terrain.get_height_at(cam.global_position) + 2.0
			cam.look_at(at3 + (-f3.basis.z) * 14.0 - f3.basis.x * 1.0)
		"car":
			var f5 := road_curve.sample_baked_with_rotation(road_curve.get_baked_length() * 0.34 + 4.0, true, true)
			var at5 := _road_path.global_transform * f5.origin
			cam.global_position = at5 + Vector3(2.4, 1.5, 0) - (-f5.basis.z) * 1.0
			cam.global_position.y = _terrain.get_height_at(cam.global_position) + 1.7
			cam.look_at(at5 + (-f5.basis.z) * 13.0 + Vector3(0, 0.6, 0))
		"paint":
			_car.visible = false
			var f4 := road_curve.sample_baked_with_rotation(road_curve.get_baked_length() * 0.34 + 14.0, true, true)
			var at4 := _road_path.global_transform * f4.origin
			cam.global_position = at4 + Vector3(0, 9, 0)
			cam.look_at(at4, -f4.basis.z)
		"top":
			cam.position = Vector3(0, 220, 0.1)
			cam.look_at(Vector3(0, 0, 0))
		_:
			cam.position = Vector3(-96, 30, 74)
			cam.look_at(Vector3(18, 2, -2))
	cam.fov = 62
	cam.far = 700.0
	cam.current = true
