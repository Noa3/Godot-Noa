extends SceneTree
## Builds a model from a script, checks it and takes pictures of it, from the command line (no editor, no scene):
##
##   godotn --path <project> -s res://addons/level_kit/level_model_cli.gd -- --model=res://my_model.gd [--out=/tmp/model]
##          [--json] [--faces] [--open] [--no-picture]
##
## The model script is any script with a `build()` method (instance or static) that returns a LevelModel (or a LevelMesh):
##
##   extends RefCounted
##   func build() -> LevelModel:
##       return LevelModel.box(Vector3(4, 3, 4)).niche(...)
##
## Prints LevelCheck's report (one line plus the problems; with --json one JSON line with the whole report), with --faces
## also the list of faces. Writes front.png, right.png, top.png, iso.png and sheet.png (the four together) to --out
## (default: model_pictures in the user folder) when there is a renderer; under --headless there is no picture and
## that is said. --open: the model is meant to be an open surface (a plane), holes are not an error.
## Exit code: 0 the model is clean, 1 the check found problems, 2 the script could not be used.

const VIEWS := {
	"front": [Vector3(0, 0.15, 1), Vector3.UP],
	"right": [Vector3(1, 0.15, 0), Vector3.UP],
	"top": [Vector3(0, 1, 0.001), Vector3(0, 0, -1)],
	"iso": [Vector3(0.8, 0.6, 1), Vector3.UP],
}


func _initialize() -> void:
	var args := {}
	for a in OS.get_cmdline_user_args():
		var s := String(a)
		if s.begins_with("--"):
			var eq := s.find("=")
			if eq > 0:
				args[s.substr(2, eq - 2)] = s.substr(eq + 1)
			else:
				args[s.substr(2)] = "1"
	var model_path: String = args.get("model", "")
	if model_path.is_empty():
		print("usage: -s res://addons/level_kit/level_model_cli.gd -- --model=res://my_model.gd [--out=dir] [--json] [--faces] [--open] [--no-picture]")
		quit(2)
		return
	var model := _load_model(model_path)
	if model == null:
		quit(2)
		return
	var report := model.check(not args.has("open"))
	if args.has("json"):
		print(LevelCheck.to_json(report))
	else:
		print(LevelCheck.to_text(report))
	if args.has("faces"):
		print(model.faces_text())
	if not args.has("no-picture"):
		var out: String = args.get("out", "user://model_pictures")
		if DisplayServer.get_name() == "headless":
			print("pictures: skipped (no renderer under --headless)")
		else:
			await _pictures(model, out)
	quit(0 if report["ok"] else 1)


func _load_model(path: String) -> LevelModel:
	var script := load(path) as Script
	if script == null or not script.can_instantiate():
		print("ERROR: %s did not load as a script (run --check-project to see the error)" % path)
		return null
	var obj: Object = script.new()
	if obj == null or not obj.has_method("build"):
		print("ERROR: %s has no build() method" % path)
		return null
	var result: Variant = obj.call("build")
	if result is LevelModel:
		return result
	if result is LevelMesh:
		return LevelModel.new(result)
	print("ERROR: build() of %s returned %s, wanted a LevelModel or a LevelMesh" % [path, type_string(typeof(result))])
	return null


func _pictures(model: LevelModel, out: String) -> void:
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(out))
	var scene := Node3D.new()
	root.add_child(scene)
	var body := MeshInstance3D.new()
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.74, 0.74, 0.76)
	mat.roughness = 0.9
	body.mesh = model.to_array_mesh([mat])
	scene.add_child(body)
	scene.add_child(_lines(_edge_points(model.mesh), Color(0.1, 0.1, 0.14)))
	var box := model.mesh.get_aabb()
	scene.add_child(_lines(_grid_points(box), Color(0.62, 0.64, 0.68)))
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, -35, 0)
	scene.add_child(sun)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.88, 0.9, 0.94)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.7, 0.72, 0.78)
	env.ambient_light_energy = 0.8
	var we := WorldEnvironment.new()
	we.environment = env
	scene.add_child(we)
	var cam := Camera3D.new()
	cam.fov = 40.0
	scene.add_child(cam)
	cam.current = true
	var centre := box.get_center()
	var dist := maxf(box.size.length(), 1.0) * 1.5
	var images := {}
	for view: String in VIEWS:
		var dir: Vector3 = VIEWS[view][0]
		# look_at_from_position: the root is not in the tree yet while _initialize runs
		cam.look_at_from_position(centre + dir.normalized() * dist, centre, VIEWS[view][1])
		for i in 3:
			await process_frame
		var img := root.get_texture().get_image()
		img.save_png(ProjectSettings.globalize_path(out.path_join(view + ".png")))
		images[view] = img
	var w := 640
	var first: Image = images["front"]
	var h := int(round(float(w) * first.get_height() / maxf(first.get_width(), 1.0)))
	var sheet := Image.create(w * 2, h * 2, false, Image.FORMAT_RGB8)
	var i := 0
	for view: String in VIEWS:
		var img: Image = images[view]
		img.convert(Image.FORMAT_RGB8)
		img.resize(w, h, Image.INTERPOLATE_BILINEAR)
		sheet.blit_rect(img, Rect2i(0, 0, w, h), Vector2i((i % 2) * w, (i / 2) * h))
		i += 1
	sheet.save_png(ProjectSettings.globalize_path(out.path_join("sheet.png")))
	print("pictures: ", ProjectSettings.globalize_path(out), " (front, right, top, iso, sheet)")


func _edge_points(m: LevelMesh) -> PackedVector3Array:
	var pts := PackedVector3Array()
	for e: Vector2i in m.unique_edges():
		pts.append(m.positions[e.x])
		pts.append(m.positions[e.y])
	return pts


func _grid_points(box: AABB) -> PackedVector3Array:
	var pts := PackedVector3Array()
	var reach := ceilf(maxf(box.size.x, box.size.z) * 0.5 + 2.0)
	var cx := roundf(box.get_center().x)
	var cz := roundf(box.get_center().z)
	var y := minf(box.position.y, 0.0) - 0.002
	for i in range(-int(reach), int(reach) + 1):
		pts.append(Vector3(cx + i, y, cz - reach))
		pts.append(Vector3(cx + i, y, cz + reach))
		pts.append(Vector3(cx - reach, y, cz + i))
		pts.append(Vector3(cx + reach, y, cz + i))
	return pts


func _lines(points: PackedVector3Array, color: Color) -> MeshInstance3D:
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = points
	var mesh := ArrayMesh.new()
	if not points.is_empty():
		mesh.add_surface_from_arrays(Mesh.PRIMITIVE_LINES, arrays)
	var mat := StandardMaterial3D.new()
	mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	mat.albedo_color = color
	var mi := MeshInstance3D.new()
	mi.mesh = mesh
	mi.material_override = mat
	mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	return mi
