extends SceneTree
## Checks of the lattice, curve and group tools and of the presets made from role-named layers (all on a figure built here
## from plain rectangles, nothing from outside).
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_presets.gd

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	test_curve_math()
	test_roles()
	test_lids()
	test_tools()
	test_presets()
	await test_studio()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


# ---------------------------------------------------------------------------------------------------------------

func rect_mesh(id: String, nm: String, r: Rect2) -> Dictionary:
	return {"id": id, "type": "mesh", "name": nm, "parent": "", "texture": 0,
		"vertices": [r.position.x, r.position.y, r.end.x, r.position.y, r.position.x, r.end.y, r.end.x, r.end.y],
		"uvs": [0, 0, 1, 0, 0, 1, 1, 1], "indices": [0, 1, 2, 2, 1, 3], "draw_order": 0}


func figure() -> PuppeteerDocument:
	var nodes := [
		rect_mesh("l_back", "Hair back", Rect2(-80, -110, 160, 260)),
		rect_mesh("l_body", "Body", Rect2(-90, 100, 180, 120)),
		rect_mesh("l_face", "Face", Rect2(-60, -100, 120, 200)),
		rect_mesh("l_eyel", "Eye L", Rect2(-40, -30, 24, 16)),
		rect_mesh("l_eyer", "eyeR", Rect2(16, -30, 24, 16)),
		rect_mesh("l_irisl", "iris_L", Rect2(-34, -30, 12, 16)),
		rect_mesh("l_irisr", "Iris R", Rect2(22, -30, 12, 16)),
		rect_mesh("l_browl", "Brow L", Rect2(-42, -50, 28, 6)),
		rect_mesh("l_browr", "Eyebrow R", Rect2(14, -50, 28, 6)),
		rect_mesh("l_nose", "Nose", Rect2(-6, -10, 12, 20)),
		rect_mesh("l_inner", "Mouth open", Rect2(-14, 40, 28, 12)),
		rect_mesh("l_lipu", "lip upper", Rect2(-16, 34, 32, 6)),
		rect_mesh("l_lipl", "lip lower", Rect2(-16, 48, 32, 8)),
		rect_mesh("l_front", "HairFront", Rect2(-66, -120, 132, 50)),
		rect_mesh("l_sidel", "Hair Side L", Rect2(-84, -80, 18, 160)),
		rect_mesh("l_sider", "Hair Side R", Rect2(66, -80, 18, 160)),
		rect_mesh("l_guide", "Layer 1", Rect2(0, 0, 10, 10)),
	]
	var doc := {"format": "puppeteer-figure", "version": 1, "name": "Boxes", "textures": ["boxes_atlas.png"], "nodes": nodes, "parameters": [], "bindings": [], "expressions": [], "motions": [], "physics": []}
	var img := Image.create(4, 4, false, Image.FORMAT_RGBA8)
	img.fill(Color.WHITE)
	return PuppeteerDocument.from_parts(doc, [img] as Array[Image], "user://boxes.puppet")


func runtime_of(doc: PuppeteerDocument) -> PuppeteerRuntime:
	var host := Node2D.new()
	root.add_child(host)
	var rt := PuppeteerRuntime.new()
	var err := rt.setup(host, doc.make_figure_data())
	check(err == OK, "the runtime loads the figure: %s" % rt.get_error_text())
	return rt


func pose(rt: PuppeteerRuntime, values := {}) -> void:
	for p in rt._params:
		rt.set_parameter((p as PuppeteerParameter).id, (p as PuppeteerParameter).default_value)
	for k: String in values:
		rt.set_parameter(k, float(values[k]))
	rt.advance(0.0)


func box_of(pts: PackedVector2Array) -> Rect2:
	var r := Rect2(pts[0], Vector2.ZERO)
	for p in pts:
		r = r.expand(p)
	return r


# ---------------------------------------------------------------------------------------------------------------

func test_curve_math() -> void:
	var ctrl := PackedVector2Array()
	for i in 5:
		ctrl.append(Vector2(25 * i, 0))
	var pts := PackedVector2Array([Vector2(0, 0), Vector2(50, 10), Vector2(100, -7), Vector2(130, 4), Vector2(-20, 3)])
	var same := PuppeteerRuntime.curve_points(pts, ctrl, Vector2(0, 0), Vector2(100, 0))
	var worst := 0.0
	for i in pts.size():
		worst = maxf(worst, same[i].distance_to(pts[i]))
	check(worst < 0.001, "a curve at rest moves nothing, also beyond its ends (%.5f)" % worst)
	var turned := PackedVector2Array()
	for i in 5:
		turned.append(Vector2(0, 25 * i))
	var out := PuppeteerRuntime.curve_points(PackedVector2Array([Vector2(50, 10), Vector2(0, 0), Vector2(100, 0)]), turned, Vector2(0, 0), Vector2(100, 0))
	check(out[0].distance_to(Vector2(-10, 50)) < 0.01 and out[1].distance_to(Vector2(0, 0)) < 0.01 and out[2].distance_to(Vector2(0, 100)) < 0.01, "a curve turned a quarter turn carries points with it: %s" % str(out))
	var bent := ctrl.duplicate()
	bent[2] += Vector2(0, 30)
	var o2 := PuppeteerRuntime.curve_points(PackedVector2Array([Vector2(50, 0), Vector2(0, 0), Vector2(100, 0), Vector2(37.5, 0)]), bent, Vector2(0, 0), Vector2(100, 0))
	check(absf(o2[0].y - 30.0) < 0.5 and o2[1].distance_to(Vector2.ZERO) < 0.01 and o2[2].distance_to(Vector2(100, 0)) < 0.01 and o2[3].y > 5.0 and o2[3].y < 30.0, "moving the middle control point lifts the middle only: %s" % str(o2))


func test_lids() -> void:
	var doc := figure()
	for side in [["l", "L", -40.0], ["r", "R", 16.0]]:
		doc.document["nodes"].append(rect_mesh("l_lid" + side[0], "Eye closed " + side[1], Rect2(side[2], -24, 24, 6)))
	var report := doc.apply_presets(["blink"])
	check((report["applied"] as Array) == ["blink"], "blink applies with closed-eye layers: %s" % str(report["skipped"]))
	var kinds := []
	for n: Dictionary in doc.document["nodes"]:
		kinds.append(n["type"])
	check(not kinds.has("warp"), "no lattice is needed when the closed eye is drawn")
	var rt := runtime_of(doc)
	pose(rt)
	check(rt._effective_opacity(rt._nodes[rt._node_index["l_lidl"]]) < 0.01, "the closed eye is invisible while the eye is open")
	pose(rt, {"ParamEyeLOpen": 0.0})
	check(rt._effective_opacity(rt._nodes[rt._node_index["l_lidl"]]) > 0.99, "the closed eye shows when the eye is shut")
	check(rt._effective_opacity(rt._nodes[rt._node_index["l_lidr"]]) < 0.01, "the other side does not follow")
	check(rt._effective_opacity(rt._nodes[rt._node_index["l_eyel"]]) < 0.01, "the open eye is gone when the eye is shut")
	pose(rt, {"ParamEyeLOpen": 0.2})
	check(rt._effective_opacity(rt._nodes[rt._node_index["l_lidl"]]) < 0.01 and rt._effective_opacity(rt._nodes[rt._node_index["l_eyel"]]) > 0.99, "no cross-fade: while the lids are apart the open eye shows alone")
	pose(rt, {"ParamEyeLOpen": 0.1})
	check(rt._effective_opacity(rt._nodes[rt._node_index["l_lidl"]]) > 0.99 and rt._effective_opacity(rt._nodes[rt._node_index["l_eyel"]]) < 0.01, "no cross-fade: once the lids have almost met the closed eye shows alone")
	var flat := rt.get_mesh_vertices("l_lidl")
	pose(rt, {"ParamEyeLOpen": 0.0})
	var full := rt.get_mesh_vertices("l_lidl")
	var h_flat := 0.0
	var h_full := 0.0
	var lo_f := INF
	var hi_f := -INF
	var lo_u := INF
	var hi_u := -INF
	for v in flat:
		lo_f = minf(lo_f, v.y)
		hi_f = maxf(hi_f, v.y)
	for v in full:
		lo_u = minf(lo_u, v.y)
		hi_u = maxf(hi_u, v.y)
	h_flat = hi_f - lo_f
	h_full = hi_u - lo_u
	check(h_flat < h_full * 0.8 and h_flat > 0.0, "the closed eye is flatter when it takes over than when fully shut, so it grows into place (%.1f < %.1f)" % [h_flat, h_full])


func test_roles() -> void:
	var cases := {
		"Eye L": "eye_l", "eyeR": "eye_r", "Eyelid right": "eye_r", "iris_L": "iris", "Pupil": "iris", "Brow R": "brow", "Eyebrow L": "brow",
		"HairFront": "hair_front", "hair back": "hair_back", "Hair Side L": "hair_side_l", "hair_side": "hair_side", "Hair": "", "lip lower": "lip_lower",
		"Lip Upper": "lip_upper", "Mouth open": "mouth_inner", "Mouth": "mouth", "Teeth": "mouth_inner", "Nose": "nose", "Blush L": "blush",
		"Face": "face", "Head": "face", "Eye closed L": "lid_l", "eyes_shut": "lid", "Closed eyelid R": "lid_r", "Body": "body", "Left arm": "body", "Layer 1": "", "Hidden guide": "",
	}
	for nm: String in cases:
		var got := PuppeteerPresets.role_of({"id": "x", "type": "mesh", "name": nm})
		check(got == cases[nm], "role of \"%s\" is \"%s\" (got \"%s\")" % [nm, cases[nm], got])
	check(PuppeteerPresets.role_of({"id": "x", "type": "mesh", "name": "Face", "hidden": true}) == "", "hidden layers have no role")
	check(PuppeteerPresets.role_of({"id": "x", "type": "part", "name": "Face"}) == "", "only meshes have roles")


func test_tools() -> void:
	var doc := figure()
	var before := runtime_of(doc)
	pose(before)
	var rest := before.get_mesh_vertices("l_eyel")
	var lat := doc.add_lattice(["l_eyel"], 3, 2)
	check(lat != "" and doc.find_node(lat)["type"] == "warp" and doc.find_node("l_eyel")["parent"] == lat, "a lattice takes the layer in: %s" % lat)
	check(doc.add_lattice(["l_eyel", "nobody"], 3, 3) == "", "unknown layer refused")
	check(doc.add_lattice([], 3, 3) == "" and doc.add_lattice(["l_eyel"], 0, 3) == "", "empty selection and zero cells refused")
	var rt := runtime_of(doc)
	pose(rt)
	var rest_now := rt.get_mesh_vertices("l_eyel")
	var drift := 0.0
	for i in rest.size():
		drift = maxf(drift, rest[i].distance_to(rest_now[i]))
	check(drift < 0.001, "a new lattice changes nothing at rest (%.5f)" % drift)
	check(doc.add_parameter("p", "P", "Test", -1.0, 1.0, 0.0), "parameter added")
	check(doc.add_offsets(lat, ["p"], [1.0], PackedInt32Array([0]), PackedVector2Array([Vector2(5, 7)])), "a lattice point moves with a key shape")
	rt = runtime_of(doc)
	pose(rt, {"p": 1.0})
	var moved := rt.get_mesh_vertices("l_eyel")
	check(moved[0].distance_to(rest[0]) > 1.0 and moved[3].distance_to(rest[3]) < 0.01, "the corner moves, the far corner stays")
	var crv := doc.add_curve(["l_sidel"], 5, true)
	check(crv != "" and doc.find_node(crv)["type"] == "curve" and (doc.find_node(crv)["from"] as Array)[1] < (doc.find_node(crv)["to"] as Array)[1], "a vertical curve runs top to bottom")
	check(doc.validate().is_empty(), "the document is valid: %s" % str(doc.validate()))
	var grp := doc.add_group(["l_nose"], "Nose group", Vector2(0, 0))
	check(grp != "" and doc.find_node("l_nose")["parent"] == grp, "a group takes the layer in")
	check(doc.remove_deformer(lat) and doc.find_node("l_eyel")["parent"] == "" and doc.get_binding(lat, "offsets", ["p"]).is_empty(), "removing a lattice gives the layer back and drops its key shapes")
	check(not doc.remove_deformer("l_nose"), "a layer is not a deformer")
	var steps := 0
	while doc.can_undo():
		doc.undo()
		steps += 1
	check(steps == 6 and doc.find_node("l_eyel")["parent"] == "" and doc.document["nodes"].size() == 17, "every tool call is one undo step (%d steps)" % steps)


func test_presets() -> void:
	var doc := figure()
	var plain := runtime_of(doc)
	pose(plain)
	var rest := {}
	for n: Dictionary in doc.document["nodes"]:
		rest[n["id"]] = plain.get_mesh_vertices(n["id"])
	var report := doc.apply_presets([])
	check((report["applied"] as Array).size() == 9, "all nine presets apply: %s / skipped %s" % [str(report["applied"]), str(report["skipped"])])
	check(doc.validate().is_empty(), "the rigged document is valid: %s" % str(doc.validate()))
	check(doc.can_undo() and doc.get_undo_name() == "Add presets", "all presets are one undo step")
	for id in ["ParamAngleX", "ParamAngleY", "ParamAngleZ", "ParamEyeLOpen", "ParamEyeROpen", "ParamEyeBallX", "ParamEyeBallY", "ParamMouthOpenY", "ParamBreath", "ParamHairSway"]:
		check(not doc.find_parameter(id).is_empty(), "slider %s exists" % id)
	check(doc.document["standard"].get("angle_x", "") == "ParamAngleX" and doc.document["standard"].get("eye_open_left", "") == "ParamEyeLOpen", "the standard map is filled")
	check(doc.document["physics"].size() == 1, "the hair follows the head with a spring")
	var rt := runtime_of(doc)
	pose(rt)
	var worst := 0.0
	for id: String in rest:
		if id == "l_inner":
			continue # the inside of the mouth is shut at rest on purpose
		var now := rt.get_mesh_vertices(id)
		for i in now.size():
			worst = maxf(worst, now[i].distance_to((rest[id] as PackedVector2Array)[i]))
	check(worst < 0.001, "the rig changes nothing at rest (%.5f)" % worst)
	var iris_h := box_of(rt.get_mesh_vertices("l_irisl")).size.y
	# blink: one eye closes, the other does not
	pose(rt, {"ParamEyeLOpen": 0.0})
	var iris_closed := rt._effective_opacity(rt._nodes[rt._node_index["l_irisl"]])
	check(box_of(rt.get_mesh_vertices("l_eyel")).size.y < 8.0 and iris_closed < 0.01, "the left eye closes and its iris fades out (%.1f, opacity %.2f)" % [box_of(rt.get_mesh_vertices("l_eyel")).size.y, iris_closed])
	check(is_equal_approx(box_of(rt.get_mesh_vertices("l_irisl")).size.y, iris_h), "the iris is not squeezed, it is clipped by the eye (%.1f of %.1f)" % [box_of(rt.get_mesh_vertices("l_irisl")).size.y, iris_h])
	check((doc.find_node("l_irisl").get("masks", []) as Array).has("l_eyel") and (doc.find_node("l_irisr").get("masks", []) as Array).has("l_eyer"), "each iris is clipped by the eye of its own side")
	pose(rt, {"ParamEyeLOpen": 0.5})
	var half := box_of(rt.get_mesh_vertices("l_eyel")).size.y
	check(half > 8.0 and half < 16.0, "the eye is half open at 0.5 (%.1f of 16)" % half)
	pose(rt, {"ParamEyeLOpen": 0.0})
	check(absf(box_of(rt.get_mesh_vertices("l_eyer")).size.y - 16.0) < 0.01, "the right eye stays open")
	# turn: nose slides most, back hair the other way, the face outline hardly
	var head_h := 200.0
	pose(rt, {"ParamAngleX": 30.0})
	var dnose := rt.get_mesh_vertices("l_nose")[0].x - (rest["l_nose"] as PackedVector2Array)[0].x
	var deye := rt.get_mesh_vertices("l_eyel")[0].x - (rest["l_eyel"] as PackedVector2Array)[0].x
	var dback := rt.get_mesh_vertices("l_back")[0].x - (rest["l_back"] as PackedVector2Array)[0].x
	var dface := rt.get_mesh_vertices("l_face")[0].x - (rest["l_face"] as PackedVector2Array)[0].x
	check(dnose > deye and deye > dface and dface >= 0.0 and dback < 0.0, "turn: nose %.1f > eyes %.1f > face %.1f, back hair %.1f the other way" % [dnose, deye, dface, dback])
	check(absf(dnose - 0.15 * head_h) < 3.0, "the nose slides about 0.15 face heights (%.1f)" % dnose)
	# nod
	pose(rt, {"ParamAngleY": 30.0})
	check(rt.get_mesh_vertices("l_nose")[0].y < (rest["l_nose"] as PackedVector2Array)[0].y - 5.0, "nodding up moves the nose up")
	# tilt about the chin: chin stays, top moves sideways
	pose(rt, {"ParamAngleZ": 30.0})
	var face := rt.get_mesh_vertices("l_face")
	var base_face: PackedVector2Array = rest["l_face"]
	check(absf(face[2].x - base_face[2].x) < 30.0 and absf(face[0].x - base_face[0].x) > 30.0, "tilting turns about the chin: bottom %.1f, top %.1f" % [face[2].x - base_face[2].x, face[0].x - base_face[0].x])
	# mouth
	pose(rt, {"ParamMouthOpenY": 1.0})
	var lip: PackedVector2Array = rt.get_mesh_vertices("l_lipl")
	check(lip[0].y > (rest["l_lipl"] as PackedVector2Array)[0].y + 5.0, "the lower lip drops")
	check(absf(rt.get_mesh_vertices("l_lipu")[0].y - (rest["l_lipu"] as PackedVector2Array)[0].y) < 0.01, "the upper lip stays")
	pose(rt, {"ParamMouthOpenY": 0.0})
	check(box_of(rt.get_mesh_vertices("l_inner")).size.y < 1.0, "the inside of the mouth is shut at rest")
	# breath
	pose(rt, {"ParamBreath": 1.0})
	check(box_of(rt.get_mesh_vertices("l_body")).size.y > 120.0 * 1.015 and box_of(rt.get_mesh_vertices("l_body")).end.y < 220.01, "breathing lifts the chest and keeps the bottom")
	# hair sway: top stays, the ends swing, both signs
	pose(rt, {"ParamHairSway": 1.0})
	var hair := rt.get_mesh_vertices("l_back")
	var hair_rest: PackedVector2Array = rest["l_back"]
	check(hair[0].x - hair_rest[0].x < 6.0 and hair[2].x - hair_rest[2].x > 8.0, "hair swings from the top: top %.1f, ends %.1f" % [hair[0].x - hair_rest[0].x, hair[2].x - hair_rest[2].x])
	var side := rt.get_mesh_vertices("l_sidel")
	var side_rest: PackedVector2Array = rest["l_sidel"]
	check(side[2].x - side_rest[2].x > 8.0 and absf(side[0].x - side_rest[0].x) < 3.0, "a side lock bends along its curve: top %.1f, end %.1f" % [side[0].x - side_rest[0].x, side[2].x - side_rest[2].x])
	pose(rt, {"ParamHairSway": -1.0})
	check(rt.get_mesh_vertices("l_back")[2].x < hair_rest[2].x - 8.0, "and the other way")
	# the mouth width: pursed is narrower and taller, wide is wider and flatter, rest is as drawn
	var mouth_rest: PackedVector2Array = rest["l_lipu"]
	pose(rt, {"ParamMouthWidth": 1.0})
	var wide := rt.get_mesh_vertices("l_lipu")
	pose(rt, {"ParamMouthWidth": -1.0})
	var pursed := rt.get_mesh_vertices("l_lipu")
	check(absf(wide[1].x - wide[0].x) > absf(mouth_rest[1].x - mouth_rest[0].x) * 1.2 and absf(pursed[1].x - pursed[0].x) < absf(mouth_rest[1].x - mouth_rest[0].x) * 0.8, "the mouth width slider makes the mouth wider and narrower")
	check(absf(pursed[2].y - pursed[0].y) > absf(wide[2].y - wide[0].y), "a pursed mouth is taller than a wide one")
	pose(rt)
	check(rt.get_mesh_vertices("l_lipu")[1].distance_to(mouth_rest[1]) < 0.01, "at its default the width changes nothing")
	check(doc.document["standard"].get("mouth_width", "") == "ParamMouthWidth", "the standard slider name is set")
	# the same again changes nothing; undo takes it all back
	var again := doc.apply_presets([])
	check((again["applied"] as Array).is_empty() and (again["skipped"] as Array).size() == 9, "a second run adds nothing")
	var undo_count := 0
	while doc.can_undo():
		doc.undo()
		undo_count += 1
	check(undo_count == 1 and doc.document["parameters"].is_empty() and doc.document["nodes"].size() == 17, "one undo removes all presets (%d steps)" % undo_count)
	var one := figure()
	var r1 := one.apply_presets(["blink"])
	check((r1["applied"] as Array) == ["blink"] and one.find_parameter("ParamEyeLOpen") != {} and one.find_parameter("ParamAngleX").is_empty(), "a single preset adds only its own sliders")
	var empty := PuppeteerDocument.from_parts({"format": "puppeteer-figure", "version": 1, "textures": [], "nodes": [], "parameters": []}, [] as Array[Image], "")
	var r2 := empty.apply_presets([])
	check((r2["applied"] as Array).is_empty() and not empty.can_undo() and PuppeteerPresets.describe(r2).contains("Name layers like"), "a figure without role names gets nothing and a hint")


func test_studio() -> void:
	var doc := figure()
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1280, 720)
	root.add_child(studio)
	await process_frame
	studio.set_document(doc)
	await process_frame
	studio._on_rig_item(PuppeteerStudio.RigItem.LATTICE_3)
	check(doc.document["nodes"].size() == 17, "the menu asks for a selection first")
	studio._on_view_picked("l_face")
	studio._on_rig_item(PuppeteerStudio.RigItem.LATTICE_5)
	check(doc.find_node("l_face")["parent"] != "" and studio.view.selected == doc.find_node("l_face")["parent"], "the menu wraps the selected layer and selects the new lattice")
	studio._on_rig_item(PuppeteerStudio.RigItem.REMOVE)
	check(doc.find_node("l_face")["parent"] == "", "the menu removes it again")
	studio._on_rig_item(PuppeteerStudio.RigItem.PRESETS)
	check(not doc.find_parameter("ParamAngleX").is_empty(), "the menu adds the presets")
	studio.queue_free()
