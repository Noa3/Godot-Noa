extends Node3D
## Demo of the Water Flow Kit: a brook of 120 m that runs gently, falls down a steep cascade, runs gently again and ends in a
## level pool, narrowing on the way. The stripes run at the speed the model gives for each stretch, the water is white where it
## breaks (Froude number), and the small spheres drift with VelocityAt(). Numbers of three places are shown.
##
## After --: --shot=out.png (saves an image after a few seconds and quits), --discharge=<m3/s>, --rough=<n>.

const SEGMENT_LENGTH := 4.0
const REPEAT_LENGTH := 4.0

var river: FlowPath3D
var floaters: Array[MeshInstance3D] = []
var floater_offsets: Array[float] = []
var label: Label
var shot_path := ""
var elapsed := 0.0
var camera: Camera3D


func _ready() -> void:
	var discharge := 0.5
	var rough := WaterFlow.BROOK
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--shot="):
			shot_path = arg.get_slice("=", 1)
		elif arg.begins_with("--discharge="):
			discharge = float(arg.get_slice("=", 1))
		elif arg.begins_with("--rough="):
			rough = float(arg.get_slice("=", 1))
	_environment()
	river = FlowPath3D.new()
	river.name = "River"
	river.discharge_m3s = discharge * 1.6
	river.roughness = rough
	river.width_m = 5.0
	river.max_depth_m = 0.6
	var curve := Curve3D.new()
	# from the spring down: x along, y height, z a gentle bend
	var heights := [0.0, -0.2, -0.4, -0.55, -0.65, -3.5, -4.6, -4.75, -4.95, -5.1, -5.2, -5.2]
	var xs := [0.0, 20.0, 40.0, 52.0, 58.0, 64.0, 72.0, 90.0, 104.0, 112.0, 118.0, 124.0]
	for i in heights.size():
		curve.add_point(Vector3(xs[i] - 62.0, heights[i] + 5.0, sin(xs[i] * 0.05) * 6.0))
	river.curve = curve
	var narrowing := Curve.new()
	narrowing.add_point(Vector2(0.0, 1.0))
	narrowing.add_point(Vector2(0.55, 1.0))
	narrowing.add_point(Vector2(0.6, 0.55))
	narrowing.add_point(Vector2(0.75, 0.6))
	narrowing.add_point(Vector2(0.85, 1.4))
	narrowing.add_point(Vector2(1.0, 1.6))
	river.width_profile = narrowing
	add_child(river)
	_build_water()
	_build_banks()
	_build_floaters()
	camera = Camera3D.new()
	camera.fov = 75.0
	add_child(camera)
	camera.look_at_from_position(Vector3(0.0, 26.0, 16.0), Vector3(0.0, 0.0, 0.0), Vector3.UP)
	label = Label.new()
	label.position = Vector2(14.0, 10.0)
	label.add_theme_color_override("font_outline_color", Color.BLACK)
	label.add_theme_constant_override("outline_size", 6)
	var canvas := CanvasLayer.new()
	canvas.add_child(label)
	add_child(canvas)
	var text := "Water Flow Kit demo   discharge %.2f m3/s   roughness %.3f   length %.0f m   travel time %.0f s\n" % [river.discharge_m3s, river.roughness, river.get_length(), river.travel_time()]
	for place in [["gentle upper reach", 20.0], ["cascade", 66.0], ["narrow lower reach", 100.0], ["pool", 140.0]]:
		var s := river.sample_at_offset(minf(place[1], river.get_length() - 0.1))
		text += "%-20s %.2f m/s   %.2f m deep   slope %.1f %%   Froude %.2f\n" % [place[0], s["speed"], s["depth"], s["slope"] * 100.0, s["froude"]]
	label.text = text


func _environment() -> void:
	var sky_material := ProceduralSkyMaterial.new()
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
	sun.rotation_degrees = Vector3(-50.0, -30.0, 0.0)
	add_child(sun)


func _build_water() -> void:
	var shader := load("res://addons/water_flow_kit/demo/flow_stripes.gdshader") as Shader
	var profile := river.get_profile()
	var from_offset := 0.0
	while from_offset < profile.length - 0.01:
		var to_offset := minf(from_offset + SEGMENT_LENGTH, profile.length)
		var surface := SurfaceTool.new()
		surface.begin(Mesh.PRIMITIVE_TRIANGLE_STRIP)
		var steps := maxi(2, int(ceil((to_offset - from_offset) / 1.0)) + 1)
		for k in steps:
			var o := lerpf(from_offset, to_offset, float(k) / float(steps - 1))
			var s := profile.sample(o)
			var direction: Vector3 = s["direction"]
			var side := direction.cross(Vector3.UP).normalized() * float(s["width"]) * 0.5
			var p: Vector3 = river.to_global(s["position"])
			for edge in [-1.0, 1.0]:
				surface.set_uv(Vector2(0.5 + 0.5 * edge, o / REPEAT_LENGTH))
				surface.set_normal(Vector3.UP)
				surface.add_vertex(p + side * edge)
		var instance := MeshInstance3D.new()
		instance.mesh = surface.commit()
		var material := ShaderMaterial.new()
		material.shader = shader
		# the stripes of this stretch run at the speed of the water there
		river.apply_to_material(material, from_offset, to_offset, REPEAT_LENGTH, &"flow_speed", &"foam")
		instance.material_override = material
		add_child(instance)
		from_offset = to_offset


func _build_banks() -> void:
	var profile := river.get_profile()
	var ground := StandardMaterial3D.new()
	ground.albedo_color = Color(0.3, 0.27, 0.2)
	ground.roughness = 1.0
	ground.cull_mode = BaseMaterial3D.CULL_DISABLED
	for side in [-1.0, 1.0]:
		var surface := SurfaceTool.new()
		surface.begin(Mesh.PRIMITIVE_TRIANGLE_STRIP)
		var o := 0.0
		while o <= profile.length:
			var s := profile.sample(o)
			var direction: Vector3 = s["direction"]
			var across: Vector3 = direction.cross(Vector3.UP).normalized()
			var p: Vector3 = river.to_global(s["position"])
			var edge: Vector3 = p + across * side * float(s["width"]) * 0.5
			var inner: Vector3 = edge - Vector3(0.0, 0.03, 0.0)
			var outer: Vector3 = edge + across * side * 14.0 - Vector3(0.0, 0.03, 0.0)
			for corner in ([inner, outer] if side < 0.0 else [outer, inner]):
				surface.set_normal(Vector3.UP)
				surface.add_vertex(corner)
			o += 2.0
		var instance := MeshInstance3D.new()
		instance.mesh = surface.commit()
		instance.material_override = ground
		add_child(instance)


func _build_floaters() -> void:
	var mesh := SphereMesh.new()
	mesh.radius = 0.16
	mesh.height = 0.32
	var material := StandardMaterial3D.new()
	material.albedo_color = Color(0.95, 0.5, 0.15)
	mesh.material = material
	for i in 14:
		var floater := MeshInstance3D.new()
		floater.mesh = mesh
		add_child(floater)
		floaters.append(floater)
		floater_offsets.append(float(i) * river.get_length() / 14.0)
		# start on the water, a little to one side
		floater.global_position = river.to_global(river.sample_at_offset(floater_offsets[i])["position"])


func _process(delta: float) -> void:
	elapsed += delta
	var profile := river.get_profile()
	for i in floaters.size():
		var floater := floaters[i]
		var info := river.flow_info_at(floater.global_position)
		if info.is_empty() or float(info["offset"]) > profile.length - 0.5:
			# arrived: back to the spring, to a random place across the stream
			var across := Vector3(0.0, 0.0, 0.0)
			var s := profile.sample(0.2)
			var side: Vector3 = (s["direction"] as Vector3).cross(Vector3.UP).normalized()
			floater.global_position = river.to_global(s["position"]) + side * (fmod(float(i) * 0.37, 1.0) - 0.5) * float(s["width"]) * 0.8 + Vector3(0.0, 0.1, 0.0)
			continue
		floater.global_position += river.velocity_at(floater.global_position) * delta
		# stay on the surface
		var surface := profile.sample(float(info["offset"]))
		floater.global_position.y = river.to_global(surface["position"]).y + 0.1
	if shot_path != "" and elapsed > 3.0:
		await RenderingServer.frame_post_draw
		get_viewport().get_texture().get_image().save_png(shot_path)
		get_tree().quit()
