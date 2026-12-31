extends SceneTree
## Checks of the optional AI helper without any agent: the strict check of takes, the commission folder, the validate.gd that
## the folder holds (run for real in a second Godot process), accepting a take as one undo step, the consent setting, and the
## Studio tab.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_helper.gd
## (run `godot --headless --editor --quit` once before so the demo figure is imported)

const DIR := "user://helper_test"

var failures := 0
var checks := 0
var _n := 0


func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	PuppeteerAiSettings.use_override = true
	_clean(DIR)
	DirAccess.make_dir_recursive_absolute(DIR)
	test_settings()
	test_take_check()
	test_pictures()
	test_commission()
	test_validate_script()
	test_accept()
	test_revisions()
	await test_frame_and_preview()
	await test_panel()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures, " (%d checks)" % checks)
	quit(0 if failures == 0 else 1)


func _clean(dir: String) -> void:
	var d := DirAccess.open(dir)
	if d == null:
		return
	for sub in d.get_directories():
		_clean(dir.path_join(sub))
	for f in d.get_files():
		d.remove(f)
	DirAccess.remove_absolute(dir)


func pomi() -> PuppeteerDocument:
	return PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")


## A take folder holding the figure of [param doc] (or the demo figure), READY included unless [param ready] is false.
func make_take(doc: PuppeteerDocument = null, ready := true) -> String:
	_n += 1
	var dir := "%s/take_%d" % [DIR, _n]
	DirAccess.make_dir_recursive_absolute(dir)
	var d := doc if doc != null else pomi()
	d.save(dir + "/figure.puppet")
	if ready:
		FileAccess.open(dir + "/READY", FileAccess.WRITE).close()
	return dir


func problems(dir: String) -> String:
	return " ".join(PuppeteerTakeCheck.check_take(dir)["errors"])


func test_settings() -> void:
	check(not PuppeteerAiSettings.is_enabled() and not PuppeteerAiSettings.first_send_confirmed(), "the helper is off by default")
	PuppeteerAiSettings.set_enabled(true)
	PuppeteerAiSettings.confirm_first_send()
	check(PuppeteerAiSettings.is_enabled() and PuppeteerAiSettings.first_send_confirmed(), "turned on, first warning confirmed")
	PuppeteerAiSettings.set_enabled(false)
	PuppeteerAiSettings.override.clear()
	var text := PuppeteerAiSettings.setup_text()
	check(text.contains("never start an agent") and text.contains("never contact a service") and text.contains("never ask for or store a key") and text.contains("GodotN"), "the setup text says what it does not do")
	check(PuppeteerAiSettings.first_send_text().contains("sends nothing anywhere"), "the first-send warning")


func test_take_check() -> void:
	var good := make_take()
	var r := PuppeteerTakeCheck.check_take(good)
	check(r["ok"] and r["errors"].is_empty() and r["figure"] == good + "/figure.puppet" and r["pictures"].size() == 1, "a plain take passes: %s" % str(r["errors"]))
	var not_ready := make_take(null, false)
	r = PuppeteerTakeCheck.check_take(not_ready)
	check(r["ok"] and (r["warnings"] as PackedStringArray).size() == 1, "a take without READY passes with a note: %s" % str(r))
	check(not PuppeteerTakeCheck.check_take(DIR + "/nothing")["ok"], "a missing folder")
	var empty := DIR + "/empty"
	DirAccess.make_dir_recursive_absolute(empty)
	check(problems(empty).contains("no figure.puppet"), "no figure")
	# what must not be in a take
	var t := make_take()
	FileAccess.open(t + "/evil.gd", FileAccess.WRITE).store_string("extends Node")
	check(problems(t).contains("evil.gd is not allowed"), "a script file is refused")
	DirAccess.remove_absolute(t + "/evil.gd")
	DirAccess.make_dir_recursive_absolute(t + "/sub")
	check(problems(t).contains("is a folder"), "a folder is refused")
	DirAccess.remove_absolute(t + "/sub")
	FileAccess.open(t + "/bad name.png", FileAccess.WRITE).close()
	check(problems(t).contains("not allowed"), "a file name with a space is refused")
	DirAccess.remove_absolute(t + "/bad name.png")
	FileAccess.open(t + "/.hidden", FileAccess.WRITE).close()
	check(problems(t).contains(".hidden"), "a hidden file is refused")
	DirAccess.remove_absolute(t + "/.hidden")
	var out := []
	OS.execute("ln", ["-s", ProjectSettings.globalize_path("res://project.godot"), ProjectSettings.globalize_path(t) + "/link.png"], out)
	check(problems(t).contains("is a link"), "a link is refused")
	DirAccess.remove_absolute(t + "/link.png")
	var big := FileAccess.open(t + "/READY", FileAccess.WRITE)
	big.store_string("x".repeat(2000))
	big.close()
	check(problems(t).contains("empty marker"), "READY must be empty")
	big = FileAccess.open(t + "/report.md", FileAccess.WRITE)
	big.store_string("x".repeat(PuppeteerTakeCheck.MAX_REPORT_BYTES + 10))
	big.close()
	check(problems(t).contains("report.md is larger"), "a huge report is refused")
	# what must not be in the figure
	var base := pomi().document
	var tests := {
		"res://": func(d: Dictionary) -> void: d["parameters"][0]["name"] = "res://evil.tres",
		"user://": func(d: Dictionary) -> void: d["parameters"][0]["name"] = "user://x",
		"a url": func(d: Dictionary) -> void: d["parameters"][0]["group"] = "https://example.org/x",
		"a parent path": func(d: Dictionary) -> void: d["parameters"][0]["group"] = "../../secret",
		"an absolute path": func(d: Dictionary) -> void: d["parameters"][0]["group"] = "/etc/passwd",
		"a windows path": func(d: Dictionary) -> void: d["parameters"][0]["group"] = "C:\\Users\\x",
		"a command": func(d: Dictionary) -> void: d["parameters"][0]["group"] = "`rm -rf`",
		"a script key": func(d: Dictionary) -> void: d["nodes"][0]["script"] = "x",
		"a resource key": func(d: Dictionary) -> void: d["nodes"][0]["resource"] = "x",
		"a source key": func(d: Dictionary) -> void: d["source"] = {"psd": "a.psd"},
		"a long text": func(d: Dictionary) -> void: d["parameters"][0]["name"] = "x".repeat(3000),
		"the cubism backend": func(d: Dictionary) -> void: d["backend"] = "cubism",
		"a texture path": func(d: Dictionary) -> void: d["textures"] = ["sub/pomi_atlas.png"],
		"a texture that is not there": func(d: Dictionary) -> void: d["textures"] = ["gone.png"],
		"a texture that is not a picture": func(d: Dictionary) -> void: d["textures"] = ["figure.puppet"],
	}
	for what: String in tests:
		var dir := make_take()
		var doc: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(dir + "/figure.puppet"))
		(tests[what] as Callable).call(doc)
		FileAccess.open(dir + "/figure.puppet", FileAccess.WRITE).store_string(JSON.stringify(doc))
		check(not PuppeteerTakeCheck.check_take(dir)["ok"], "%s is refused" % what)
	var deep: Variant = "x"
	for i in 40:
		deep = [deep]
	var d2 := make_take()
	var doc2: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(d2 + "/figure.puppet"))
	doc2["extra"] = deep
	FileAccess.open(d2 + "/figure.puppet", FileAccess.WRITE).store_string(JSON.stringify(doc2))
	check(problems(d2).contains("nested deeper"), "deep nesting is refused")
	var d3 := make_take()
	FileAccess.open(d3 + "/figure.puppet", FileAccess.WRITE).store_string("{ nope")
	check(problems(d3).contains("not valid JSON"), "broken JSON")
	var d4 := make_take()
	var doc4: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(d4 + "/figure.puppet"))
	doc4["bindings"][0]["params"] = ["nope"]
	FileAccess.open(d4 + "/figure.puppet", FileAccess.WRITE).store_string(JSON.stringify(doc4))
	check(not PuppeteerTakeCheck.check_take(d4)["ok"], "the format check still runs (unknown slider in a key shape)")
	var d5 := make_take()
	var doc5: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(d5 + "/figure.puppet"))
	doc5["parameters"][0]["name"] = "Wait... what?"
	FileAccess.open(d5 + "/figure.puppet", FileAccess.WRITE).store_string(JSON.stringify(doc5))
	check(PuppeteerTakeCheck.check_take(d5)["ok"], "an ellipsis in a name is fine")
	# a figure from a PSD carries "source": the take must not
	var with_source := pomi()
	with_source.document["source"] = {"psd": "../art/x.psd"}
	check(not PuppeteerTakeCheck.check_take(make_take(with_source))["ok"], "a figure with a source link is refused")


func png_with_size(w: int, h: int) -> PackedByteArray:
	var img := Image.create(1, 1, false, Image.FORMAT_RGBA8)
	var b := img.save_png_to_buffer()
	for i in 4:
		b[16 + i] = (w >> (24 - 8 * i)) & 255
		b[20 + i] = (h >> (24 - 8 * i)) & 255
	return b


func test_pictures() -> void:
	var img := Image.create(7, 5, false, Image.FORMAT_RGB8)
	img.fill(Color.RED)
	check(PuppeteerTakeCheck._png_size(img.save_png_to_buffer()) == Vector2i(7, 5), "png header size")
	check(PuppeteerTakeCheck._jpeg_size(img.save_jpg_to_buffer(0.8)) == Vector2i(7, 5), "jpeg header size")
	check(PuppeteerTakeCheck._webp_size(img.save_webp_to_buffer(true)) == Vector2i(7, 5), "webp (lossless) header size")
	check(PuppeteerTakeCheck._webp_size(img.save_webp_to_buffer(false, 0.8)) == Vector2i(7, 5), "webp (lossy) header size")
	check(PuppeteerTakeCheck._png_size(PackedByteArray([1, 2, 3])) == Vector2i.ZERO and PuppeteerTakeCheck._jpeg_size(PackedByteArray([0xFF, 0xD8])) == Vector2i.ZERO, "garbage has no size")
	var t := make_take()
	var f := FileAccess.open(t + "/huge.png", FileAccess.WRITE)
	f.store_buffer(png_with_size(9000, 9000))
	f.close()
	check(problems(t).contains("huge.png") and problems(t).contains("pixels"), "a picture that claims 9000 x 9000 is refused before it is decoded")
	f = FileAccess.open(t + "/huge.png", FileAccess.WRITE)
	f.store_buffer(png_with_size(8000, 8000))
	f.close()
	check(problems(t).contains("million pixels"), "too many pixels in total")
	f = FileAccess.open(t + "/huge.png", FileAccess.WRITE)
	f.store_string("not a picture at all")
	f.close()
	check(problems(t).contains("not a valid png"), "bytes that are no picture")
	f = FileAccess.open(t + "/huge.png", FileAccess.WRITE)
	f.store_buffer(png_with_size(64, 64))
	f.close()
	check(not problems(t).contains("huge.png"), "a normal size passes the header check")


func test_commission() -> void:
	var root := DIR + "/commissions"
	var doc := pomi()
	doc.document["source"] = {"psd": "../art/pomi.psd"}
	doc.document["nodes"][0]["source"] = {"name": "x"}
	doc.add_note("The eye is wrong", Vector2(1, 2), "head", {"mouth_smile": 0.5})
	var desc := "Give her a blink.\nUse ``` fences too and `ticks`."
	var r := PuppeteerCommission.create("Blink and sway!", "rig", desc, doc, "", root)
	check(r["ok"] and (r["dir"] as String).ends_with("/Blink-and-sway"), "a commission is written: %s" % str(r))
	var dir: String = r["dir"]
	check(FileAccess.get_file_as_string(root + "/.gitignore") == "*\n" and FileAccess.file_exists(root + "/.gdignore"), "the folder has its own .gitignore and .gdignore")
	for f in ["BRIEF.md", "FORMAT.md", "validate.gd", "input/figure.puppet"]:
		check(FileAccess.file_exists(dir + "/" + f), "%s exists" % f)
	check(DirAccess.dir_exists_absolute(dir + "/takes"), "the takes folder exists")
	var brief := FileAccess.get_file_as_string(dir + "/BRIEF.md")
	check(brief.contains(desc) and brief.contains("````"), "the person's words are copied word for word inside a longer fence")
	check(brief.contains("Work only inside this folder") and brief.contains("validate.gd") and brief.contains("takes/take-N") and brief.contains("no `res://`"), "the rules are in the brief")
	check(not brief.contains("input/notes.md"), "a rig brief does not mention notes")
	var copy := PuppeteerDocument.load_file(dir + "/input/figure.puppet")
	check(copy != null and not copy.document.has("source") and not copy.document.has("notes") and not (copy.document["nodes"][0] as Dictionary).has("source"), "the figure copy has no source links and no notes")
	check(doc.document.has("source") and doc.document["notes"].size() == 1, "the open figure is not changed")
	check(PuppeteerTakeCheck.check_take(dir + "/input")["errors"].size() >= 0 and not FileAccess.file_exists(dir + "/input/notes.md"), "no notes.md for a rig")
	var r2 := PuppeteerCommission.create("Blink and sway!", "revise", "Fix it", doc, PuppeteerNotes.brief(doc.document, "pomi"), root)
	check(r2["ok"] and (r2["dir"] as String).ends_with("Blink-and-sway-2") and FileAccess.get_file_as_string(r2["dir"] + "/input/notes.md").contains("The eye is wrong"), "a second one gets its own folder; a revision has notes.md")
	check(FileAccess.get_file_as_string(r2["dir"] + "/BRIEF.md").contains("input/notes.md"), "the revision brief points to the notes")
	check(not PuppeteerCommission.create("a", "rig", "   ", doc, "", root)["ok"] and not PuppeteerCommission.create("a", "rig", "x", null, "", root)["ok"] and not PuppeteerCommission.create("a", "revise", "x", doc, "", root)["ok"] and not PuppeteerCommission.create("a", "dance", "x", doc, "", root)["ok"], "refusals: empty request, no figure, no notes, unknown kind")
	check(PuppeteerCommission.folder_name("../../etc x!") == "..-etc-x".replace("..-", "") or PuppeteerCommission.folder_name("../../etc x!") == "etc-x", "a folder name cannot leave the folder: %s" % PuppeteerCommission.folder_name("../../etc x!"))
	check(PuppeteerCommission.folder_name("!!!") == "commission", "a name with nothing usable")
	check(PuppeteerCommission.list_commissions(root).size() == 2, "the commissions are listed")
	# takes
	for n in [2, 10, 1]:
		DirAccess.make_dir_recursive_absolute("%s/takes/take-%d" % [dir, n])
	DirAccess.make_dir_recursive_absolute(dir + "/takes/other")
	FileAccess.open(dir + "/takes/take-2/READY", FileAccess.WRITE).close()
	var names := []
	for t: Dictionary in PuppeteerCommission.list_takes(dir):
		names.append(t["name"])
	check(names == ["take-1", "take-2", "take-10"], "takes are listed in number order: %s" % str(names))
	check(PuppeteerCommission.list_takes(dir)[1]["ready"] and not PuppeteerCommission.list_takes(dir)[0]["ready"], "ready flag")
	check(PuppeteerCommission.mark_rejected(dir + "/takes/take-2") and PuppeteerCommission.list_takes(dir)[1]["rejected"], "rejecting")


func test_validate_script() -> void:
	var root := DIR + "/commissions"
	var dir := String(PuppeteerCommission.list_commissions(root)[0]["dir"])
	var script_path := ProjectSettings.globalize_path(dir + "/validate.gd")
	var exe := OS.get_executable_path()
	var project := ProjectSettings.globalize_path("res://")
	var good := ProjectSettings.globalize_path(make_take())
	var out := []
	var code := OS.execute(exe, ["--headless", "--path", project, "-s", script_path, "--", good], out, true)
	check(code == 0 and "\n".join(out).contains("OK") and not "\n".join(out).contains("NOT OK"), "validate.gd says OK for a good take (exit %d): %s" % [code, "\n".join(out).left(300)])
	var bad_dir := make_take()
	FileAccess.open(bad_dir + "/evil.gd", FileAccess.WRITE).close()
	out.clear()
	code = OS.execute(exe, ["--headless", "--path", project, "-s", script_path, "--", ProjectSettings.globalize_path(bad_dir)], out, true)
	check(code == 1 and "\n".join(out).contains("PROBLEM: evil.gd is not allowed") and "\n".join(out).contains("NOT OK"), "and prints the problem for a bad one (exit %d)" % code)
	out.clear()
	code = OS.execute(exe, ["--headless", "--path", project, "-s", script_path], out, true)
	check(code == 2 and "\n".join(out).contains("Usage"), "and a usage line without an argument")


func test_accept() -> void:
	var doc := pomi()
	doc.document["source"] = {"psd": "../art/pomi.psd"}
	doc.document["nodes"][1]["source"] = {"name": "keep me"}
	doc.add_note("keep this note", Vector2.ZERO, "", {})
	var node_id := String(doc.document["nodes"][1]["id"])
	var made := pomi()
	made.add_expression("shy", 0.4)
	made.set_expression_entry("shy", "cheek_blush", "add", 0.7)
	made.add_motion("wave", 2.0, true)
	made.set_motion_key("wave", "head_angle_z", 0.0, 0.0)
	made.set_motion_key("wave", "head_angle_z", 1.0, 10.0)
	var take := make_take(made)
	var before := doc.document.duplicate(true)
	var res := doc.accept_take(take)
	check(res["ok"], "a good take is accepted: %s" % str(res["errors"]))
	check(doc.find_parameter("cheek_blush") != {} and (doc.document["expressions"] as Array).size() == 4 and (doc.document["motions"] as Array).size() == 4, "the figure is now the take's figure")
	check(doc.document["source"]["psd"] == "../art/pomi.psd" and doc.find_node(node_id)["source"]["name"] == "keep me", "the PSD link stays")
	check(doc.document["notes"].size() == 1, "the notes stay")
	check(doc.is_dirty() and doc.can_undo(), "it is one undo step")
	doc.undo()
	check(str(doc.document) == str(before) and doc.validate().is_empty(), "undo brings back exactly the old figure")
	var bad := make_take()
	FileAccess.open(bad + "/evil.gd", FileAccess.WRITE).close()
	var steps_before := doc.get_undo_name()
	res = doc.accept_take(bad)
	check(not res["ok"] and not (res["errors"] as PackedStringArray).is_empty() and str(doc.document) == str(before) and doc.get_undo_name() == steps_before, "a bad take changes nothing")
	var lines := PuppeteerCommission.diff_summary(before, made.document, doc.images, made.images)
	check("\n".join(lines).contains("New expressions (1): shy") and "\n".join(lines).contains("New motions (1): wave"), "the summary names what is new: %s" % str(lines))
	check(PuppeteerCommission.diff_summary(before, before, doc.images, doc.images)[0].begins_with("No difference"), "and says so when nothing differs")


func test_revisions() -> void:
	var root := DIR + "/rev_commissions"
	var doc := pomi()
	var r := PuppeteerCommission.create("loop", "rig", "Add a blink", doc, "", root)
	var dir: String = r["dir"]
	check(FileAccess.get_file_as_string(dir + "/BRIEF.md").contains("revision-N.md"), "the brief tells the agent about revision files")
	check(PuppeteerCommission.latest_revision(dir) == 0 and PuppeteerCommission.next_take_number(dir) == 1, "no revision and no take yet")
	check(PuppeteerCommission.instruction_text(dir).contains("BRIEF.md") and not PuppeteerCommission.instruction_text(dir).contains("revision-"), "the instruction without revisions")
	check(not PuppeteerCommission.add_revision(dir, doc)["ok"], "no open notes: no revision")
	check(not PuppeteerCommission.add_revision(DIR, doc)["ok"] and not PuppeteerCommission.add_revision(dir, null)["ok"], "not a commission, no figure")
	var n1 := doc.add_note("Eye is too big", Vector2(3, 4), "head", {"mouth_open": 0.5})
	var n2 := doc.add_note("Leaf is jagged", Vector2(0, -80), "leaf", {})
	doc.set_note_done(n2, true)
	var pic := Image.create(16, 16, false, Image.FORMAT_RGB8)
	var rev := PuppeteerCommission.add_revision(dir, doc, "Please keep the style. ``` odd", {n1: pic}, "pomi")
	check(rev["ok"] and rev["number"] == 1 and FileAccess.file_exists(dir + "/revision-1.md") and FileAccess.file_exists(dir + "/input/figure-r1.puppet"), "revision 1 is written: %s" % str(rev))
	var text := FileAccess.get_file_as_string(dir + "/revision-1.md")
	check(text.contains("Eye is too big") and not text.contains("## 2. open") and text.contains("## Notes that are fixed") and text.contains("Note 2: Leaf is jagged") and text.contains("Keep that result"), "open notes as requests, done notes as keep-it lines")
	check(text.contains("Please keep the style. ``` odd") and text.contains("````"), "the person's words verbatim")
	check(text.contains("input/figure-r1.puppet") and text.contains("takes/take-1/") and text.contains("`input/pictures-r1/note-1.png`"), "start figure, take number and picture named")
	check(FileAccess.file_exists(dir + "/input/pictures-r1/note-1.png"), "the picture is written")
	var copy := PuppeteerDocument.load_file(dir + "/input/figure-r1.puppet")
	check(copy != null and not copy.document.has("notes") and not copy.document.has("source"), "the figure copy of the revision is plain")
	check(FileAccess.file_exists(dir + "/input/figure.puppet"), "the first copy stays")
	DirAccess.make_dir_recursive_absolute(dir + "/takes/take-1")
	DirAccess.make_dir_recursive_absolute(dir + "/takes/take-3")
	var rev2 := PuppeteerCommission.add_revision(dir, doc)
	check(rev2["ok"] and rev2["number"] == 2 and FileAccess.get_file_as_string(dir + "/revision-2.md").contains("takes/take-4/"), "revision 2 names the next free take")
	check(PuppeteerCommission.latest_revision(dir) == 2 and PuppeteerCommission.instruction_text(dir).contains("revision-2.md"), "the instruction names the newest revision")
	# a first commission with pictures
	var r3 := PuppeteerCommission.create("pics", "revise", "Fix", doc, PuppeteerCommission.notes_brief(doc, "pomi", {n1: pic}), root, {n1: pic})
	check(r3["ok"] and FileAccess.file_exists(r3["dir"] + "/input/pictures/note-1.png") and FileAccess.get_file_as_string(r3["dir"] + "/input/notes.md").contains("`input/pictures/note-1.png`"), "pictures for the first request too")
	# the strict check does not look at the input folder, and a revision file in a take is refused
	var t := make_take()
	FileAccess.open(t + "/revision-1.md", FileAccess.WRITE).close()
	check(problems(t).contains("revision-1.md is not allowed"), "a take cannot hold a revision file")


func test_frame_and_preview() -> void:
	var doc := pomi()
	var view := PuppeteerFramePicture.new(doc, Vector2i(256, 256))
	root.add_child(view)
	await process_frame
	view.set_pose({"head_angle_z": 10.0, "unknown": 1.0})
	check(is_equal_approx(view.figure.get_parameter("head_angle_z"), 10.0), "the picture takes a pose and ignores unknown sliders")
	var r := view.figure.get_figure_rect()
	var c := view.figure_to_picture(r.get_center())
	check(c.distance_to(Vector2(128, 128)) < 1.0 and view.figure.scale.x > 0.0, "the figure is framed in the middle: %s" % str(c))
	check(r.size.x * view.figure.scale.x <= 256.0 and r.size.y * view.figure.scale.y <= 256.0, "and fits")
	view.pin_point = Vector2(5, 6)
	check(view.figure_to_picture(Vector2(5, 6)) == view.figure.position + Vector2(5, 6) * view.figure.scale, "the pin place maps into the picture")
	view.queue_free()
	var note := {"id": "n1", "point": [0, 0], "pose": {}}
	var img: Variant = await PuppeteerFramePicture.capture(root, doc, note)
	check(img == null, "without a renderer a capture is null, not a crash")
	# the preview
	var made := pomi()
	made.add_expression("shy", 0.4)
	made.set_expression_entry("shy", "cheek_blush", "add", 0.7)
	made.add_motion("bow", 1.0, true)
	made.set_motion_key("bow", "head_angle_z", 0.0, 0.0)
	made.set_motion_key("bow", "head_angle_z", 0.5, 12.0)
	made.add_parameter("tail", "Tail", "Extra", 0.0, 1.0, 0.0)
	var cur := pomi()
	var p := PuppeteerTakePreview.new()
	root.add_child(p)
	p.setup(cur, made, "take-1", true)
	await process_frame
	await process_frame
	check(p.left != null and p.right != null and p.left.figure.get_parameter("head_angle_z") == 0.0, "two figures")
	p.set_parameter("head_angle_z", 15.0)
	check(is_equal_approx(p.left.figure.get_parameter("head_angle_z"), 15.0) and is_equal_approx(p.right.figure.get_parameter("head_angle_z"), 15.0), "one slider drives both")
	check(p._sliders["head_angle_z"].value == 15.0, "and the slider shows it")
	check(p._sliders.has("tail") and p._only_result.has("tail"), "a slider only the result has is listed and marked")
	p.set_parameter("tail", 0.5)
	check(p.left.figure.get_parameter("tail") == 0.0 and is_equal_approx(p.right.figure.get_parameter("tail"), 0.5), "and moves only the result")
	p.set_expression("shy")
	check(p.right.figure.expression == "shy" and p.left.figure.expression == "", "an expression applies where it exists")
	p.set_expression("")
	check(p.right.figure.expression == "", "and can be switched off")
	p.play("bow")
	check(p.right.figure.get_motions().has("bow") and not p.left.figure.get_motions().has("bow"), "a motion that only the result has plays there")
	p.play("")
	p.reset_sliders()
	check(p.right.figure.get_parameter("tail") == 0.0 and p.left.figure.get_parameter("head_angle_z") == 0.0, "reset puts both back")
	# compare two results: the left view can hold another take
	var earlier := pomi()
	earlier.add_expression("angry", 0.4)
	earlier.set_expression_entry("angry", "cheek_blush", "add", 0.2)
	var earlier_path := DIR + "/earlier_take.puppet"
	check(earlier.save(earlier_path) == OK, "an earlier result is saved")
	var q := PuppeteerTakePreview.new()
	root.add_child(q)
	q.setup(cur, made, "take-2", true, {"take-1": earlier_path, "take-0": DIR + "/missing.puppet"})
	await process_frame
	await process_frame
	check(q._left_pick != null and q._left_pick.item_count == 3 and p._left_pick == null, "with other results there is a choice for the left view, without there is none")
	q.set_parameter("head_angle_z", 10.0)
	check(q.show_on_left(1) and q._left_title.text == "take-1" and q._left_pick.selected == 1, "an earlier result goes into the left view")
	check(is_equal_approx(q.left.figure.get_parameter("head_angle_z"), 10.0), "it keeps the sliders")
	q.set_expression("angry")
	check(q.left.figure.expression == "angry" and q.right.figure.expression == "", "its own expression plays on the left only")
	check(not q.show_on_left(2) and not q.show_on_left(7), "a result that cannot be read, or no such choice, is refused")
	check(q.show_on_left(0) and q._left_title.text == "Current" and q.left.figure.get_parameter("head_angle_z") == 10.0, "and back to the current figure")
	q.queue_free()
	var got := [0]
	p.accept_requested.connect(func() -> void: got[0] += 1)
	p._accept.pressed.emit()
	check(got[0] == 1, "the Accept button asks the panel")
	p.queue_free()
	await process_frame


func test_panel() -> void:
	var root := DIR + "/panel_commissions"
	var doc := pomi()
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1200, 700)
	root_node_setup(studio)
	studio._timer.stop()
	await process_frame
	studio.set_document(doc)
	await process_frame
	var hp := studio.helper_panel
	hp.root = root
	hp._timer.stop()
	check(hp.name == "Helper" and hp.get_parent() is ScrollContainer, "the Helper tab exists")
	check(hp._off_box.visible and not hp._on_box.visible, "off: only the set-up button is shown")
	hp.enable()
	check(PuppeteerAiSettings.is_enabled() and hp._on_box.visible and not hp._off_box.visible, "turned on")
	hp._kind.select(0)
	hp._description.text = "Give her a blink."
	hp._title.text = "blink"
	PuppeteerAiSettings.confirm_first_send()
	var r := hp.write_commission()
	check(r["ok"] and hp._commissions.item_count == 1 and hp._commission_dir() == r["dir"], "a commission is written from the form and listed")
	check(hp._description.text == "", "the form is cleared")
	hp._kind.select(1)
	hp._description.text = "Fix"
	r = hp.write_commission()
	check(not r["ok"] and hp._status.text.contains("no open notes"), "a revision without notes says why")
	doc.add_note("Too big", Vector2.ZERO, "", {})
	r = hp.write_commission()
	check(r["ok"], "with an open note it works: %s" % hp._status.text)
	hp._description.text = "More please"
	var rr := hp.add_revision()
	check(rr["ok"] and rr["number"] == 1 and hp._commissions.get_item_text(hp._commissions.get_selected_items()[0]).contains("1 revision") and hp._description.text == "", "the panel adds a revision to the selected commission: %s" % hp._status.text)
	check(PuppeteerCommission.instruction_text(hp._commission_dir()).contains("revision-1.md"), "and the instruction names it")
	var none := hp.add_revision()
	check(none["ok"], "a second revision is fine")
	# a result arrives
	var dir: String = hp._commission_dir()
	hp._commissions.select(hp._commissions.item_count - 1)
	for i in hp._commissions.item_count:
		if hp._commissions.get_item_metadata(i) == String(PuppeteerCommission.list_commissions(root)[0]["dir"]):
			hp._commissions.select(i)
	hp._show_takes()
	dir = hp._commission_dir()
	var made := pomi()
	made.add_expression("shy", 0.4)
	made.set_expression_entry("shy", "cheek_blush", "add", 0.7)
	DirAccess.make_dir_recursive_absolute(dir + "/takes/take-1")
	made.save(dir + "/takes/take-1/figure.puppet")
	hp._poll_for_test()
	check(hp._takes.item_count == 1 and hp._takes.get_item_text(0).contains("working"), "a take without READY shows as working")
	check(hp._accept_btn.disabled == true, "and cannot be accepted")
	FileAccess.open(dir + "/takes/take-1/READY", FileAccess.WRITE).close()
	hp._poll_for_test()
	hp._takes.select(0)
	hp._show_detail()
	check(hp._takes.get_item_text(0).contains("ready") and not hp._accept_btn.disabled and hp._detail.text.contains("New expressions (1): shy"), "it shows as ready with what it changes: %s" % hp._detail.text)
	check(not hp._compare_btn.disabled, "a good take can be compared")
	hp._on_compare()
	await process_frame
	check(is_instance_valid(hp._preview) and hp._preview.right != null, "the comparison window opens")
	hp._preview.accept_requested.emit()
	check(doc.document["expressions"].size() == 4 and hp._status.text.contains("Accepted"), "Accept replaces the figure")
	doc.undo()
	check(doc.document["expressions"].size() == 3, "and Undo takes it back")
	# a bad take
	DirAccess.make_dir_recursive_absolute(dir + "/takes/take-2")
	made.save(dir + "/takes/take-2/figure.puppet")
	FileAccess.open(dir + "/takes/take-2/evil.gd", FileAccess.WRITE).close()
	FileAccess.open(dir + "/takes/take-2/READY", FileAccess.WRITE).close()
	hp._poll_for_test()
	hp._takes.select(1)
	hp._show_detail()
	check(hp._takes.get_item_text(1).contains("problems") and hp._accept_btn.disabled and hp._detail.text.contains("evil.gd"), "a bad take lists its problems and cannot be accepted")
	hp._on_reject()
	check(hp._takes.get_item_text(1).contains("rejected"), "Reject")
	hp._on_turn_off()
	check(not PuppeteerAiSettings.is_enabled() and hp._off_box.visible, "turned off again")
	studio.queue_free()
	await process_frame


func root_node_setup(node: Node) -> void:
	root.add_child(node)
