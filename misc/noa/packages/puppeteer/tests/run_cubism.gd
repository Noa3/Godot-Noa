extends SceneTree
## Checks of the Live2D Cubism backend without Live2D: the model's text files are written here (nothing of Live2D, the
## ".moc3" is a few bytes of text), and the extension is replaced by tests/cubism_stub.gd, which has the same interface as
## gd_cubism's GDCubismUserModel (from its class reference). So this proves the backend's own logic, the file reading, the
## notice and the figure plumbing; it does NOT prove that it works with the real extension.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_cubism.gd

const DIR := "user://cubism_test"
const Stub := preload("res://tests/cubism_stub.gd")

var failures := 0
var checks := 0


func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	DirAccess.make_dir_recursive_absolute(DIR + "/motions")
	_write_model()
	test_files()
	test_tools()
	await test_without_extension()
	await test_backend()
	await test_figure()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures, " (%d checks)" % checks)
	quit(0 if failures == 0 else 1)


func _write(path: String, text: String) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()


func _write_model() -> void:
	_write(DIR + "/stub.moc3", "not a real moc3")
	_write(DIR + "/stub.png", "x")
	_write(DIR + "/stub.physics3.json", "{}")
	_write(DIR + "/stub.cdi3.json", JSON.stringify({"Version": 3,
			"Parameters": [{"Id": "ParamAngleX", "GroupId": "ParamGroupFace", "Name": "Angle X"}, {"Id": "ParamEyeLOpen", "GroupId": "ParamGroupEyes", "Name": "Left eye open"}],
			"ParameterGroups": [{"Id": "ParamGroupFace", "GroupId": "", "Name": "Face"}, {"Id": "ParamGroupEyes", "GroupId": "", "Name": "Eyes"}],
			"Parts": [{"Id": "PartCore", "Name": "Core"}]}))
	_write(DIR + "/motions/idle1.motion3.json", JSON.stringify({"Version": 3, "Meta": {"Duration": 3.0, "Fps": 30.0}}))
	_write(DIR + "/motions/idle2.motion3.json", JSON.stringify({"Version": 3, "Meta": {"Duration": 4.5}}))
	_write(DIR + "/motions/tap.motion3.json", "{}")
	_write(DIR + "/smile.exp3.json", "{}")
	_write(DIR + "/angry.exp3.json", "{}")
	_write(DIR + "/stub.model3.json", JSON.stringify({"Version": 3, "FileReferences": {
			"Moc": "stub.moc3", "Textures": ["stub.png"], "Physics": "stub.physics3.json", "DisplayInfo": "stub.cdi3.json",
			"Expressions": [{"Name": "smile", "File": "smile.exp3.json"}, {"Name": "angry", "File": "angry.exp3.json"}],
			"Motions": {"Idle": [{"File": "motions/idle1.motion3.json"}, {"File": "motions/idle2.motion3.json"}], "Tap": [{"File": "motions/tap.motion3.json"}]}},
			"Groups": [{"Target": "Parameter", "Name": "EyeBlink", "Ids": ["ParamEyeLOpen", "ParamEyeROpen"]}, {"Target": "Parameter", "Name": "LipSync", "Ids": ["ParamMouthOpenY"]}],
			"HitAreas": [{"Id": "HitAreaHead", "Name": "Head"}]}))
	_write(DIR + "/broken.model3.json", JSON.stringify({"Version": 3, "FileReferences": {"Moc": "gone.moc3", "Textures": ["stub.png"]}}))
	_write(DIR + "/old.model3.json", JSON.stringify({"Version": 2}))
	_write(DIR + "/nonsense.model3.json", "{ not json")


func test_files() -> void:
	var m := PuppeteerCubismFiles.read_model(DIR + "/stub.model3.json")
	check(m["ok"], "the model file is read: %s" % m["error"])
	check(m["moc"] == "stub.moc3" and (m["textures"] as Array).size() == 1, "moc and textures")
	check((m["expressions"] as Array).size() == 2 and (m["motions"] as Dictionary).size() == 2, "expressions and motion groups")
	check(is_equal_approx(m["motions"]["Idle"][0]["duration"], 3.0) and is_equal_approx(m["motions"]["Idle"][1]["duration"], 4.5), "motion lengths come from the motion files")
	check(m["motions"]["Tap"][0]["duration"] < 0.0, "a motion file without a length gives -1")
	check((m["hit_areas"] as Array).size() == 1 and m["hit_areas"][0]["name"] == "Head", "hit areas")
	check(m["blink_ids"] == ["ParamEyeLOpen", "ParamEyeROpen"] and m["lipsync_ids"] == ["ParamMouthOpenY"], "blink and lip sync groups")
	check((m["missing"] as Array).is_empty(), "nothing missing: %s" % str(m["missing"]))
	check(PuppeteerCubismFiles.data_files(m).size() == 9, "the files an export carries: %s" % str(PuppeteerCubismFiles.data_files(m)))
	var d := PuppeteerCubismFiles.read_display_info(m)
	check(d["parameters"]["ParamAngleX"]["group"] == "Face" and d["parameters"]["ParamEyeLOpen"]["name"] == "Left eye open" and d["parts"]["PartCore"] == "Core", "names and groups from the cdi3 file")
	var b := PuppeteerCubismFiles.read_model(DIR + "/broken.model3.json")
	check(b["ok"] and b["missing"] == ["gone.moc3"], "a missing file is named: %s" % str(b["missing"]))
	check(not PuppeteerCubismFiles.read_model(DIR + "/old.model3.json")["ok"], "version 2 is refused")
	check(not PuppeteerCubismFiles.read_model(DIR + "/nonsense.model3.json")["ok"], "broken JSON is refused")
	check(not PuppeteerCubismFiles.read_model(DIR + "/nothing.model3.json")["ok"], "a missing file is refused")
	check(PuppeteerCubismFiles.resolve_model_path({"model": "a/b.model3.json"}, "res://x/y.puppet") == "res://x/a/b.model3.json", "relative model path")
	check(PuppeteerCubismFiles.resolve_model_path({"model": "res://m.model3.json"}, "res://x/y.puppet") == "res://m.model3.json", "absolute model path")


func test_tools() -> void:
	var text := PuppeteerCubismTools.notice_bbcode()
	check(text.contains("Expandable Applications") and text.contains("live2d.com/en/sdk/download/native") and text.contains("live2d.com/en/sdk/license/expandable"), "the notice names Expandable Applications and links Live2D's pages")
	check(text.contains("never downloads") and text.contains("not legal advice") and not text.contains("{"), "the notice says Puppeteer never downloads, gives no legal advice, has no unfilled placeholders")
	var r := PuppeteerCubismTools.make_puppet(DIR + "/stub.model3.json")
	check(r["ok"] and r["puppet_path"] == DIR + "/stub.puppet", "a .puppet stub is made: %s" % r["error"])
	var doc: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(DIR + "/stub.puppet"))
	check(doc["backend"] == "cubism" and doc["model"] == "stub.model3.json" and PuppeteerFigureData.validate(doc).is_empty(), "the stub is a valid figure file")
	check(not PuppeteerCubismTools.make_puppet(DIR + "/old.model3.json")["ok"], "a bad model makes no stub")
	check(PuppeteerCubismTools.describe(r).contains("Saved") and PuppeteerCubismTools.describe(r).contains("hit area"), "the report text")


func make_figure() -> PuppeteerFigure:
	var errors := []
	var data := PuppeteerFigureData.from_file(DIR + "/stub.puppet", errors)
	check(data != null and data.backend == "cubism", "the stub loads as figure data: %s" % str(errors))
	var fig := PuppeteerFigure.new()
	fig.data = data
	return fig


func test_without_extension() -> void:
	PuppeteerCubismBackend.model_factory = Callable()
	check(not PuppeteerCubismBackend.is_available(), "no extension in this test environment")
	var fig := make_figure()
	root.add_child(fig)
	await process_frame
	check(fig.get_backend() == null, "the figure has no backend without the extension")
	check(fig._error.contains("gd_cubism") and fig._error.contains("GDCubismUserModel"), "the reason names the extension: %s" % fig._error)
	check(fig._get_configuration_warnings().size() == 1, "the editor shows the reason as a warning")
	fig.queue_free()
	await process_frame


func test_backend() -> void:
	PuppeteerCubismBackend.model_factory = func() -> Node: return Stub.new()
	var host := Node2D.new()
	root.add_child(host)
	var errors := []
	var data := PuppeteerFigureData.from_file(DIR + "/stub.puppet", errors)
	var b := PuppeteerCubismBackend.new()
	check(b.setup(host, data) == OK, "setup with the stand-in extension: %s" % b.get_error_text())
	var model: Node = host.get_child(0)
	check(model.get("playback_process_mode") == 2 and model.get("parameter_mode") == 1, "time is driven by the figure, parameters are set directly")
	check(String(model.get("assets")) == DIR + "/stub.model3.json", "the model path is handed over")
	check(b.get_parameters().size() == 5 and b.has_parameter("ParamAngleX") and not b.has_parameter("Nope"), "parameters")
	var p: PuppeteerParameter = b.get_parameters()[0]
	check(p.id == "ParamAngleX" and p.min_value == -30.0 and p.max_value == 30.0 and p.group == "Face" and p.display_name == "Angle X", "range, group and name of a slider")
	check(b.get_parameters()[3].get_group() == "General", "a slider without group goes to General")
	b.set_parameter("ParamAngleX", 12.0)
	check(is_equal_approx(b.get_parameter("ParamAngleX"), 12.0), "set and get a parameter")
	b.set_parameter("ParamAngleX", 99.0)
	check(is_equal_approx(b.get_parameter("ParamAngleX"), 30.0), "values are clamped to the range")
	b.set_parameter("Nope", 1.0)
	check(b.get_parameter("Nope") == 0.0, "an unknown slider is ignored")
	var std := b.get_standard_parameters()
	check(std.get("eye_open_left") == "ParamEyeLOpen" and std.get("mouth_open") == "ParamMouthOpenY" and std.get("angle_x") == "ParamAngleX" and std.get("breath") == "ParamBreath", "standard sliders: %s" % str(std))
	check(not std.has("look_x"), "a standard slider the model lacks is not listed")
	check(b.get_parts().size() == 2 and b.get_parts()[0]["name"] == "Core" and b.get_parts()[1]["name"] == "PartHair", "parts with names")
	b.set_part_opacity("PartCore", 0.25)
	check(is_equal_approx(b.get_part_opacity("PartCore"), 0.25), "part opacity")
	check(b.get_expressions() == PackedStringArray(["smile", "angry"]), "expressions")
	b.set_expression("smile")
	check(model.get("expression") == "smile", "start an expression")
	b.set_expression("")
	check(model.get("expression") == "", "switch it off")
	check(b.get_motions() == PackedStringArray(["Idle/0", "Idle/1", "Tap/0"]), "motion ids: %s" % str(b.get_motions()))
	check(b.play_motion("Nope/9") == -1.0 and not b.is_motion_playing(), "an unknown motion does nothing")
	check(is_equal_approx(b.play_motion("Idle/1"), 4.5), "playing a motion returns its length")
	check(b.is_motion_playing() and model.get("parameter_mode") == 0, "motions need the full mode")
	b.set_parameter("ParamAngleX", -5.0)
	check(is_equal_approx(b.get_parameter("ParamAngleX"), 30.0), "while a motion plays the model decides (the figure's value is kept for later)")
	b.advance(1.0)
	check(b.is_motion_playing() and is_equal_approx(model.get("advanced"), 1.0), "advance moves the model")
	b.advance(4.0)
	check(not b.is_motion_playing() and model.get("parameter_mode") == 1, "when the motion ends direct control is back")
	check(is_equal_approx(b.get_parameter("ParamAngleX"), -5.0), "and the slider shows what was set meanwhile")
	b.play_motion("Idle/0", true)
	b.advance(10.0)
	check(b.is_motion_playing(), "a looping motion goes on")
	b.stop_motion()
	check(not b.is_motion_playing() and model.get("motion_time") < 0.0 and model.get("parameter_mode") == 1, "stop")
	check(b.get_hit_areas() == PackedStringArray(["Head"]), "hit areas")
	check(b.get_hit_area_at(Vector2(0, -60)) == "Head" and b.get_hit_area_at(Vector2(0, 100)) == "", "hit test by the mesh box")
	var r := b.get_rect()
	check(r.position.is_equal_approx(Vector2(-80, -120)) and r.size.is_equal_approx(Vector2(160, 320)), "box from the meshes: %s" % str(r))
	model.position = Vector2(10, 20)
	check(b.get_rect().position.is_equal_approx(Vector2(-70, -100)), "the model node's place counts")
	check(b.get_info()["parameters"] == 5 and b.get_info().has("moc_version"), "info")
	b.teardown()
	check(host.get_child_count() == 0 and b.get_parameters().is_empty(), "teardown removes the model")
	# failures
	var bad := PuppeteerFigureData.new()
	bad.backend = "cubism"
	bad.document = {"format": "puppeteer-figure", "version": 1, "backend": "cubism", "model": "broken.model3.json"}
	bad.source_path = DIR + "/x.puppet"
	var b2 := PuppeteerCubismBackend.new()
	check(b2.setup(host, bad) != OK and b2.get_error_text().contains("gone.moc3"), "missing files are named: %s" % b2.get_error_text())
	bad.document["model"] = ""
	check(PuppeteerCubismBackend.new().setup(host, bad) != OK, "no model named")
	var empty := FileAccess.open(DIR + "/broken_load.model3.json", FileAccess.WRITE)
	empty.store_string(JSON.stringify({"Version": 3, "FileReferences": {"Moc": "stub.moc3"}}))
	empty.close()
	bad.document["model"] = "broken_load.model3.json"
	var b3 := PuppeteerCubismBackend.new()
	check(b3.setup(host, bad) != OK and b3.get_error_text().contains("could not load") and host.get_child_count() == 0, "a model the extension cannot load gives a reason and leaves nothing behind: %s" % b3.get_error_text())
	host.queue_free()
	await process_frame


func test_figure() -> void:
	PuppeteerCubismBackend.model_factory = func() -> Node: return Stub.new()
	var fig := make_figure()
	root.add_child(fig)
	await process_frame
	check(fig.get_backend() is PuppeteerCubismBackend and fig.get_backend().get_backend_name() == "Live2D Cubism", "the figure uses the Cubism backend")
	fig.set("parameters/ParamAngleX", 20.0)
	check(is_equal_approx(float(fig.get("parameters/ParamAngleX")), 20.0), "the Inspector property reaches the model")
	var found := false
	for prop in fig.get_property_list():
		if prop["name"] == "parameters/ParamAngleX":
			found = true
			check(String(prop["hint_string"]).begins_with("-30"), "the property shows the real range: %s" % prop["hint_string"])
	check(found, "the sliders are Inspector properties")
	fig.expression = "angry"
	check((fig.get_backend() as PuppeteerCubismBackend)._model.get("expression") == "angry", "expression property")
	for i in 5:
		await process_frame
	check(is_equal_approx(float((fig.get_backend() as PuppeteerCubismBackend)._model.get("advanced")), 0.0) == false, "the figure advances the model every frame")
	fig.queue_free()
	await process_frame
	PuppeteerCubismBackend.model_factory = Callable()
