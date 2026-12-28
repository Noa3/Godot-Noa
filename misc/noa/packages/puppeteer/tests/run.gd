extends SceneTree
## Checks of Puppeteer without a window:
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run.gd
## (run addons/puppeteer/demo/make_pomi.gd first if demo/pomi.puppet is missing)
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1.

const POMI := "res://addons/puppeteer/demo/pomi.puppet"

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func near(a: float, b: float, eps := 0.05) -> bool:
	return absf(a - b) <= eps


func _initialize() -> void:
	await process_frame
	var data := test_data()
	if data != null:
		await test_figure(data)
		await test_scene_roundtrip(data)
	await test_imported_scene()
	test_validation()
	test_native_warp()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


func test_data() -> PuppeteerFigureData:
	var errors := []
	var data := PuppeteerFigureData.from_file(POMI, errors)
	check(data != null, "pomi.puppet loads: %s" % str(errors))
	if data == null:
		return null
	check(data.textures.size() == 1 and data.textures[0].get_width() == 512, "atlas texture loaded")
	check(PuppeteerFigureData.validate(data.document).is_empty(), "pomi validates")
	return data


func _height(v: PackedVector2Array) -> float:
	var lo := INF
	var hi := -INF
	for p in v:
		lo = minf(lo, p.y)
		hi = maxf(hi, p.y)
	return hi - lo


func make_figure(data: PuppeteerFigureData) -> PuppeteerFigure:
	var fig := PuppeteerFigure.new()
	fig.auto_blink = false
	fig.auto_breath = false
	fig.data = data
	root.add_child(fig)
	return fig


func step(fig: PuppeteerFigure, seconds: float, dt := 1.0 / 60.0) -> void:
	var t := 0.0
	while t < seconds:
		fig.get_backend().advance(dt)
		t += dt


func test_figure(data: PuppeteerFigureData) -> void:
	var fig := make_figure(data)
	await process_frame
	var be: PuppeteerRuntime = fig.get_backend()
	check(be != null, "backend created")
	if be == null:
		return
	# Parameters: count, range, group
	var params := fig.get_parameters()
	check(params.size() == 13, "13 parameters, got %d" % params.size())
	var hx: PuppeteerParameter = null
	for p: PuppeteerParameter in params:
		if p.id == "head_angle_x":
			hx = p
	check(hx != null and hx.min_value == -30.0 and hx.max_value == 30.0 and hx.group == "Head", "head_angle_x range and group")
	# Property list: parameters appear with their real range
	var found := {}
	for prop in fig.get_property_list():
		found[prop["name"]] = prop
	check(found.has("parameters/head_angle_x") and found["parameters/head_angle_x"]["hint_string"].begins_with("-30"), "Inspector property with range")
	check(found.has("parameters/mouth_open") and found["parameters/mouth_open"]["type"] == TYPE_FLOAT, "mouth_open property")
	check(found.has("Head") and found["Head"]["usage"] & PROPERTY_USAGE_SUBGROUP != 0, "subgroup Head")
	check(fig.property_can_revert("parameters/mouth_smile") and near(fig.property_get_revert("parameters/mouth_smile"), 0.4), "revert value = default")
	# set/get through properties and the script API
	fig.set("parameters/mouth_open", 0.5)
	check(near(fig.get("parameters/mouth_open"), 0.5), "property set/get")
	fig.set_parameter("mouth_open", 7.0)
	check(near(fig.get_parameter("mouth_open"), 1.0), "value is clamped to the range")
	fig.reset_parameters()
	# Rest pose: head vertices equal the rest vertices
	step(fig, 0.05)
	var rest := PackedVector2Array()
	for i in range(0, data.document["nodes"].size()):
		if data.document["nodes"][i]["id"] == "head":
			var flat: Array = data.document["nodes"][i]["vertices"]
			for k in range(0, flat.size(), 2):
				rest.append(Vector2(flat[k], flat[k + 1]))
	var v0 := be.get_mesh_vertices("head")
	check(v0.size() == rest.size() and v0.size() == 25, "head has 25 vertices")
	var same := true
	for k in v0.size():
		if not v0[k].is_equal_approx(rest[k]):
			same = false
	check(same, "rest pose draws the rest mesh")
	# Yaw: the vertex at x = 0, y = -65 (index 2 + 5*... find by position) moves by the lattice formula
	var idx := -1
	for k in rest.size():
		if rest[k].is_equal_approx(Vector2(0, -65)) or (absf(rest[k].x) < 0.01 and absf(rest[k].y + 65.0) < 0.01):
			idx = k
	check(idx >= 0, "found test vertex")
	fig.set_parameter("head_angle_x", 30.0)
	step(fig, 0.02)
	var v1 := be.get_mesh_vertices("head")
	var expect_dx := 26.0 * (1.0 - pow(1.0 / 3.0, 2.0)) + 6.0
	check(near(v1[idx].x - rest[idx].x, expect_dx, 0.1), "yaw moves the middle by %.2f, got %.2f" % [expect_dx, v1[idx].x - rest[idx].x])
	# halfway between the keys: linear
	fig.set_parameter("head_angle_x", 15.0)
	step(fig, 0.02)
	var v2 := be.get_mesh_vertices("head")
	check(near(v2[idx].x - rest[idx].x, expect_dx * 0.5, 0.1), "half the angle moves half as far")
	fig.set_parameter("head_angle_x", 0.0)
	# Rotation of a part about its origin
	fig.set_parameter("head_angle_z", 20.0)
	step(fig, 0.02)
	var v3 := be.get_mesh_vertices("head")
	var o := Vector2(0, 50)
	var want := o + (rest[idx] - o).rotated(deg_to_rad(14.0))
	check(v3[idx].distance_to(want) < 0.05, "head part rotates 14 degrees about the neck: %s vs %s" % [v3[idx], want])
	fig.set_parameter("head_angle_z", 0.0)
	# Two-parameter binding: at the corner the coupling term adds to the two single terms
	fig.set_parameter("head_angle_x", 30.0)
	fig.set_parameter("head_angle_y", 30.0)
	step(fig, 0.02)
	var v4 := be.get_mesh_vertices("head")
	fig.set_parameter("head_angle_y", 0.0)
	step(fig, 0.02)
	var v5 := be.get_mesh_vertices("head")
	check(v4[idx].distance_to(v5[idx]) > 1.0, "pitch with yaw moves the face (2D binding in use)")
	fig.set_parameter("head_angle_x", 0.0)
	# Eyes: closing flattens the eye mesh, the lash line fades in
	step(fig, 0.02)
	var white_open := be.get_mesh_vertices("eye_white_l")
	fig.set_parameter("eye_open_left", 0.0)
	step(fig, 0.02)
	var white_closed := be.get_mesh_vertices("eye_white_l")
	var h_open := _height(white_open)
	var h_closed := _height(white_closed)
	check(h_closed < h_open * 0.1 and h_open > 60.0, "closed eye mesh is flat (%.1f -> %.1f)" % [h_open, h_closed])
	fig.set_parameter("eye_open_left", 1.0)
	# Masks and draw items
	var info := be.get_info()
	check(info["mask_groups"] == 2, "two mask groups (one per pupil), got %d" % info["mask_groups"])
	check(info["meshes"] == 13, "13 meshes, got %d" % info["meshes"])
	# Part opacity
	fig.set("parts/head_part/opacity", 0.5)
	check(near(be.get_part_opacity("head_part"), 0.5), "part opacity")
	fig.set("parts/head_part/opacity", 1.0)
	# Expressions
	fig.expression = "happy"
	step(fig, 1.0)
	check(near(be.get_effective_parameter("mouth_smile"), 1.0, 0.01), "expression happy pushes the smile to 1, got %f" % be.get_effective_parameter("mouth_smile"))
	check(near(fig.get_parameter("mouth_smile"), 0.4), "the set value stays 0.4 under the expression")
	fig.expression = ""
	step(fig, 1.0)
	check(near(be.get_effective_parameter("mouth_smile"), 0.4, 0.01), "expression off returns to the set value")
	# Motions
	check(fig.get_motions().size() == 3, "3 motions")
	check(fig.play_motion("nod") > 1.0, "nod returns its length")
	step(fig, 0.3)
	check(near(be.get_effective_parameter("head_angle_y"), 18.0, 1.0), "nod at 0.3 s is at the key, got %f" % be.get_effective_parameter("head_angle_y"))
	step(fig, 1.5)
	check(not be.is_motion_playing(), "nod ends")
	check(near(be.get_effective_parameter("head_angle_y"), 0.0, 0.05), "after the motion the slider is back")
	# Physics: a step of the head makes the sprout swing, then it settles at the target
	fig.set_parameter("head_angle_x", 20.0)
	var peak := 0.0
	var t := 0.0
	while t < 8.0:
		be.advance(1.0 / 60.0)
		peak = maxf(peak, absf(be.get_effective_parameter("sprout_sway")))
		t += 1.0 / 60.0
	check(peak > 0.5, "sprout swings (peak %f)" % peak)
	check(near(be.get_effective_parameter("sprout_sway"), 0.6, 0.06), "sprout settles near 0.6, got %f" % be.get_effective_parameter("sprout_sway"))
	fig.set_parameter("head_angle_x", 0.0)
	# Hit areas
	check(fig.get_hit_areas().size() == 3, "3 hit areas")
	step(fig, 3.0)
	check(fig.get_hit_area_at(Vector2(0, -100)) == "head", "hit at the head, got '%s'" % fig.get_hit_area_at(Vector2(0, -100)))
	check(fig.get_hit_area_at(Vector2(0, 150)) == "body", "hit at the body")
	check(fig.get_hit_area_at(Vector2(900, 900)).is_empty(), "no hit far away")
	# Rect
	var r := fig.get_figure_rect()
	check(r.size.x > 250.0 and r.size.y > 300.0, "figure rect %s" % str(r))
	print("INFO: ", be.get_info())
	fig.queue_free()
	await process_frame


func test_scene_roundtrip(data: PuppeteerFigureData) -> void:
	var fig := make_figure(data)
	fig.set("parameters/mouth_open", 0.25)
	fig.set("parameters/head_angle_x", 12.0)
	await process_frame
	var packed := PackedScene.new()
	check(packed.pack(fig) == OK, "figure packs")
	ResourceSaver.save(packed, "user://pomi_test.tscn")
	var text := FileAccess.get_file_as_string("user://pomi_test.tscn")
	print("INFO: scene text:\n", text.substr(text.find("[node")))
	check(text.contains("parameters/mouth_open = 0.25") and text.contains("parameters/head_angle_x = 12.0"), "changed parameters are stored")
	check(not text.contains("parameters/eye_open_left") and not text.contains("parameters/breath"), "parameters at their default are not stored")
	var inst: PuppeteerFigure = load("user://pomi_test.tscn").instantiate()
	root.add_child(inst)
	await process_frame
	check(near(inst.get_parameter("mouth_open"), 0.25) and near(inst.get_parameter("head_angle_x"), 12.0), "values come back after loading")
	inst.queue_free()
	fig.queue_free()
	await process_frame


func test_validation() -> void:
	check(not PuppeteerFigureData.validate({}).is_empty(), "empty document is refused")
	check(not PuppeteerFigureData.validate({"format": "puppeteer-figure", "version": 99}).is_empty(), "newer version is refused with a message")
	var bad := {"format": "puppeteer-figure", "version": 1, "textures": [], "nodes": [
		{"id": "m", "type": "mesh", "vertices": [0, 0, 1, 0, 0, 1], "uvs": [0, 0, 1, 0, 0, 1], "indices": [0, 1, 5]}]}
	var problems := PuppeteerFigureData.validate(bad)
	check(problems.size() >= 1 and problems[0].contains("outside"), "index outside the vertices is named: %s" % str(problems))
	var bad2 := {"format": "puppeteer-figure", "version": 1, "parameters": [{"id": "a"}], "nodes": [], "bindings": [
		{"node": "x", "property": "rotate", "params": ["nope"], "keys": [0, 1], "values": [0, 1]}]}
	check(not PuppeteerFigureData.validate(bad2).is_empty(), "binding with an unknown parameter is refused")


func test_native_warp() -> void:
	if not ClassDB.class_has_method("PackedMath", "vec2_warp"):
		print("INFO: PackedMath.vec2_warp not in this build, skipped")
		return
	var ctrl := PackedVector2Array()
	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	for j in 4:
		for i in 4:
			ctrl.append(Vector2(-165 + i * 110, -205 + j * 93.3) + Vector2(rng.randf_range(-20, 20), rng.randf_range(-20, 20)))
	var pts := PackedVector2Array()
	for i in 300:
		pts.append(Vector2(rng.randf_range(-250, 250), rng.randf_range(-300, 200)))
	var a := PuppeteerRuntime.warp_points(pts, ctrl, -165, -205, 330, 280, 3, 3)
	var b: PackedVector2Array = PackedMath.vec2_warp(pts, ctrl, Rect2(-165, -205, 330, 280), 3, 3)
	var worst := 0.0
	for i in pts.size():
		worst = maxf(worst, a[i].distance_to(b[i]))
	check(a.size() == b.size() and worst < 0.01, "native warp equals the script warp (worst %.5f)" % worst)


func test_imported_scene() -> void:
	# The importer (editor plugin) makes a scene from the .puppet file. Needs one import run before: godot --headless --editor --quit
	if not ResourceLoader.exists(POMI, "PackedScene"):
		print("INFO: ", POMI, " is not imported here, skipped (run godot --headless --editor --quit once)")
		return
	var scene: PackedScene = load(POMI)
	var inst: Node = scene.instantiate()
	check(inst is PuppeteerFigure, "the imported scene's root is a PuppeteerFigure")
	root.add_child(inst)
	await process_frame
	var fig := inst as PuppeteerFigure
	check(fig.get_parameters().size() == 13 and fig.data.textures.size() == 1, "imported figure has its 13 parameters and its picture inside")
	fig.queue_free()
	await process_frame
