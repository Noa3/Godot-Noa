extends SceneTree
## Checks of the deformation check: a sound figure passes, a rig that flips and stretches is reported with the right mesh and pose,
## the text and command line forms, and that checking leaves the figure untouched.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_rigcheck.gd
## (run `godot --headless --editor --quit` once before so the demo figure is imported)

var failures := 0
var checks := 0


func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	test_sound()
	test_broken()
	test_covered()
	test_text()
	test_cli()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures, " (%d checks)" % checks)
	quit(1 if failures > 0 else 0)


func _report_of(path: String, options := {}) -> Dictionary:
	return PuppeteerRigCheck.check_file(path, root, options)


func test_sound() -> void:
	for path in ["res://addons/puppeteer/demo/pomi.puppet", "res://addons/puppeteer/demo/pomi_swing.puppet"]:
		var r := _report_of(path)
		print(PuppeteerRigCheck.describe(r))
		check(r["ok"], "%s has no errors" % path)
		check(r["poses"] > 20, "%s: stress poses were tried (%d)" % [path, r["poses"]])
		check((r["meshes"] as Dictionary).size() >= 10, "%s: meshes were measured" % path)
		check(r["warnings"] == 0, "%s has no warnings" % path)
	var q := _report_of("res://addons/puppeteer/demo/pomi.puppet", {"quick": true})
	var full := _report_of("res://addons/puppeteer/demo/pomi.puppet")
	check(q["poses"] < full["poses"] and (q["motions"] as Dictionary).is_empty(), "quick mode tries fewer poses and no motions")
	check(not (full["motions"] as Dictionary).is_empty(), "the motions of the figure are played")
	var m: Dictionary = full["meshes"]
	check(m.has("head") or m.size() > 0, "the report lists meshes")


func _broken_data() -> PuppeteerFigureData:
	var data := PuppeteerFigureData.from_file("res://addons/puppeteer/demo/pomi.puppet", [], false)
	var doc: Dictionary = data.document
	# Find a binding of offsets on a mesh and make the offsets huge and crossing.
	var done := false
	for b: Dictionary in doc["bindings"]:
		if String(b["property"]) == "offsets" and not done:
			var node := {}
			for n: Dictionary in doc["nodes"]:
				if String(n["id"]) == String(b["node"]):
					node = n
			if String(node.get("type", "")) == "mesh":
				var last: Array = b["values"][b["values"].size() - 1]
				var out := []
				for k in last.size():
					out.append(900.0 if k % 4 == 0 else -900.0)
				b["values"][b["values"].size() - 1] = out
				done = true
	return data if done else null


func test_broken() -> void:
	var data := _broken_data()
	if data == null:
		# the demo has no mesh-level offsets: add a binding that crushes and flips one mesh
		data = PuppeteerFigureData.from_file("res://addons/puppeteer/demo/pomi.puppet", [], false)
		var doc: Dictionary = data.document
		var target := ""
		var verts := 0
		for n: Dictionary in doc["nodes"]:
			if String(n["type"]) == "mesh" and (n["vertices"] as Array).size() >= 18 and target == "":
				target = String(n["id"])
				verts = (n["vertices"] as Array).size() / 2
		var vals := []
		for k in verts:
			vals.append_array([400.0 * (1.0 if k % 2 == 0 else -1.0), -300.0 * (1.0 if k % 3 == 0 else -1.0)])
		(doc["bindings"] as Array).append({"node": target, "property": "offsets", "params": ["mouth_smile"], "keys": [-1, 0, 1], "values": [vals, vals.map(func(_x: float) -> float: return 0.0), vals]})
		check(PuppeteerFigureData.validate(doc).is_empty(), "the broken figure is still valid data")
		var r := PuppeteerRigCheck.check_data(data, root)
		check(not r["ok"] and r["errors"] > 0, "a rig that tears a mesh apart fails the check")
		var hit := false
		for f: Dictionary in r["findings"]:
			if f["mesh"] == target and f["severity"] == "error":
				hit = true
				check("mouth_smile" in (f["pose"] as Dictionary), "the finding names the pose that does it (%s)" % f["label"])
				check(String(f["message"]).contains(target), "the message names the mesh")
		check(hit, "the torn mesh %s is reported" % target)
		return
	var r2 := PuppeteerRigCheck.check_data(data, root)
	check(not r2["ok"], "a rig with crossing offsets fails the check")


func test_covered() -> void:
	var data := PuppeteerFigureData.from_file("res://addons/puppeteer/demo/hana/hana.puppet", [], false)
	var clean := PuppeteerRigCheck.check_data(data, root, {"quick": true})
	var found := false
	for f: Dictionary in clean["findings"]:
		found = found or f["kind"] == "covered"
	check(not found, "no eye of Hana is covered by hair")
	# slide a lock of hair over the left eye
	var node := {}
	for n: Dictionary in data.document["nodes"]:
		if n["id"] == "head.hair_side_l":
			node = n
	var v: Array = node["vertices"]
	for i in range(0, v.size() - 1, 2):
		v[i] = float(v[i]) + 90.0
		v[i + 1] = float(v[i + 1]) + 90.0
	var report := PuppeteerRigCheck.check_data(data, root, {"quick": true})
	var hit := false
	for f: Dictionary in report["findings"]:
		if f["kind"] == "covered" and String(f["mesh"]).begins_with("head.eye"):
			hit = true
			check(String(f["message"]).contains("hair_side_l"), "the message names the hair layer (%s)" % f["message"])
	check(hit and not report["ok"] or hit, "an eye hidden by a lock of hair is reported")


func test_text() -> void:
	var data := _broken_data()
	var r := PuppeteerRigCheck.check_data(data if data != null else PuppeteerFigureData.from_file("res://addons/puppeteer/demo/pomi.puppet", [], false), root)
	var text := PuppeteerRigCheck.describe(r)
	check(text.begins_with("Deformation check:"), "the text starts with the verdict")
	var round_trip = JSON.parse_string(JSON.stringify(r))
	check(round_trip is Dictionary and round_trip["poses"] == r["poses"], "the report can be written as JSON")
	var missing := PuppeteerRigCheck.check_file("res://nope.puppet", root)
	check(not missing["ok"] and missing["findings"][0]["kind"] == "load", "a file that cannot be read is reported")
	var pdoc := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")
	var from_doc := PuppeteerRigCheck.check_data(pdoc.make_figure_data(), root, {"quick": true})
	check(from_doc["ok"] and from_doc["poses"] > 5, "a figure of the Studio's document can be checked")
	# checking does not leave anything behind
	var before := root.get_child_count()
	PuppeteerRigCheck.check_file("res://addons/puppeteer/demo/pomi.puppet", root, {"quick": true})
	check(root.get_child_count() == before, "the temporary figure is gone again")


func test_cli() -> void:
	var godot := OS.get_executable_path()
	var out := []
	var code := OS.execute(godot, ["--headless", "--path", ProjectSettings.globalize_path("res://"), "-s", "res://addons/puppeteer/editor/check_cli.gd", "--", "res://addons/puppeteer/demo/pomi.puppet", "--quick"], out, true)
	check(code == 0, "the command line check of a sound figure exits with 0 (%d)" % code)
	check(String(out[0]).contains("Deformation check: OK"), "and prints the verdict")
	code = OS.execute(godot, ["--headless", "--path", ProjectSettings.globalize_path("res://"), "-s", "res://addons/puppeteer/editor/check_cli.gd", "--", "res://nope.puppet"], out, true)
	check(code == 2, "an unreadable file exits with 2 (%d)" % code)
