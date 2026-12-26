# Hair light transport check: the same white ribbon strands in Godot (raster and path tracing) and in Cycles.
# Isolates how much light the strands return, without any hair-specific shading: every ribbon is a plain white diffuse surface.
#
#   godot --path <project with rendering/raytracing/enabled=true> -s res://hair_compare.gd -- --out=/tmp/hair_compare
#
# Writes <out>/strands.obj (read by blender_hair.py), <out>/godot_*.png and prints the mean linear luminance of the hair
# region relative to a white reference card in the same picture. Then:
#
#   blender -b -P blender_hair.py -- <out>
#
# prints the same number for Cycles. If Godot path tracing with 3-8 bounces is far below Cycles, the missing light is
# multiple scattering between strands (or the ribbon coverage), not the hair shader.
extends SceneTree

const STRANDS := 2500
const LENGTH := 0.12
const WIDTH := 0.0025
const HEAD_RADIUS := 0.1
const SIZE := 640
var out_dir := "/tmp/hair_compare"
var step := 0
const MODES := [["raster", 0, 0], ["pt1", 2, 1], ["pt3", 2, 3], ["pt8", 2, 8]]
var results := {}
var env_node: WorldEnvironment

func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out_dir = a.substr(6)
	DirAccess.make_dir_recursive_absolute(out_dir)
	root.size = Vector2i(SIZE, SIZE)
	var white := StandardMaterial3D.new()
	white.albedo_color = Color(0.8, 0.8, 0.8)
	white.roughness = 1.0
	white.metallic_specular = 0.0
	white.cull_mode = BaseMaterial3D.CULL_DISABLED
	# Head
	var head := MeshInstance3D.new()
	var sph := SphereMesh.new()
	sph.radius = HEAD_RADIUS
	sph.height = HEAD_RADIUS * 2.0
	head.mesh = sph
	var skin := StandardMaterial3D.new()
	skin.albedo_color = Color(0.5, 0.35, 0.3)
	skin.roughness = 1.0
	skin.metallic_specular = 0.0
	head.material_override = skin
	root.add_child(head)
	# Reference card next to the head
	var card := MeshInstance3D.new()
	var q := QuadMesh.new()
	q.size = Vector2(0.12, 0.12)
	card.mesh = q
	card.position = Vector3(0.22, -0.1, 0.05)
	card.rotation_degrees = Vector3(0, -30, 0)
	card.material_override = white
	root.add_child(card)
	# Strands
	var rng := RandomNumberGenerator.new()
	rng.seed = 1234
	var verts := PackedVector3Array()
	var norms := PackedVector3Array()
	var idx := PackedInt32Array()
	for s in STRANDS:
		var dir := Vector3(rng.randf_range(-1, 1), rng.randf_range(0.1, 1), rng.randf_range(-1, 1)).normalized()
		var root_p := dir * HEAD_RADIUS
		var pts: Array[Vector3] = []
		var d := dir
		var p := root_p
		var segs := 6
		for i in segs + 1:
			pts.append(p)
			d = (d + Vector3(0, -0.25, 0) + Vector3(rng.randf_range(-0.05, 0.05), 0, rng.randf_range(-0.05, 0.05))).normalized()
			p += d * (LENGTH / segs)
		var side := dir.cross(Vector3.UP)
		if side.length() < 0.01:
			side = Vector3.RIGHT
		side = side.normalized()
		var base := verts.size()
		for i in pts.size():
			var w := WIDTH * lerpf(1.0, 0.3, float(i) / segs)
			var a := pts[i] - side * w * 0.5
			var b := pts[i] + side * w * 0.5
			verts.append(a)
			verts.append(b)
			norms.append(dir)
			norms.append(dir)
		for i in segs:
			var k := base + i * 2
			idx.append_array(PackedInt32Array([k, k + 1, k + 2, k + 1, k + 3, k + 2]))
	var obj := "o strands\n"
	for v in verts:
		obj += "v %f %f %f\n" % [v.x, v.y, v.z]
	for t in range(0, idx.size(), 3):
		obj += "f %d %d %d\n" % [idx[t] + 1, idx[t + 1] + 1, idx[t + 2] + 1]
	var f := FileAccess.open(out_dir.path_join("strands.obj"), FileAccess.WRITE)
	f.store_string(obj)
	f.close()
	var arr := []
	arr.resize(Mesh.ARRAY_MAX)
	arr[Mesh.ARRAY_VERTEX] = verts
	arr[Mesh.ARRAY_NORMAL] = norms
	arr[Mesh.ARRAY_INDEX] = idx
	var am := ArrayMesh.new()
	am.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr)
	var hair := MeshInstance3D.new()
	hair.mesh = am
	hair.material_override = white
	root.add_child(hair)
	# Camera, light, environment
	var cam := Camera3D.new()
	cam.fov = 30.0
	root.add_child(cam)
	cam.look_at_from_position(Vector3(0.1, 0.1, 1.0), Vector3(0.1, 0.0, 0.0))
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	sun.shadow_enabled = true
	root.add_child(sun)
	env_node = WorldEnvironment.new()
	env_node.environment = Environment.new()
	env_node.environment.background_mode = Environment.BG_COLOR
	env_node.environment.background_color = Color(0, 0, 0)
	env_node.environment.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	env_node.environment.pathtracing_samples_per_pixel = 16
	root.add_child(env_node)

func _lum(img: Image, rect: Rect2i) -> float:
	var sum := 0.0
	var n := 0
	for y in range(rect.position.y, rect.end.y):
		for x in range(rect.position.x, rect.end.x):
			var c := img.get_pixel(x, y).srgb_to_linear()
			sum += 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b
			n += 1
	return sum / float(maxi(n, 1))

func _process(_d: float) -> bool:
	var per := 90
	var idx := step / per
	if idx >= MODES.size():
		_report()
		quit()
		return false
	var m: Array = MODES[idx]
	if step % per == 0:
		RenderingServer.set_raytracing_mode(m[1])
		if m[1] == 2:
			env_node.environment.pathtracing_max_bounces = m[2]
	if step % per == per - 1:
		# Frames must keep running while shaders compile, so wait by holding this step, never by blocking.
		if RenderingServer.get_rendering_not_ready_reasons() != 0:
			return false
		var img := root.get_texture().get_image()
		img.save_png(out_dir.path_join("godot_%s.png" % m[0]))
		var hair_region := Rect2i(SIZE * 3 / 10, SIZE * 12 / 100, SIZE * 25 / 100, SIZE * 25 / 100)
		var card_region := Rect2i(SIZE * 80 / 100, SIZE * 60 / 100, SIZE * 8 / 100, SIZE * 8 / 100)
		results[m[0]] = [_lum(img, hair_region), _lum(img, card_region)]
	step += 1
	return false

func _report() -> void:
	print("hair_compare: hair region luminance relative to the white card (regions are fixed boxes in the 640x640 picture)")
	for m in MODES:
		var r: Array = results[m[0]]
		print("%-7s hair %.4f  card %.4f  hair/card %.3f" % [m[0], r[0], r[1], r[0] / maxf(r[1], 0.0001)])
