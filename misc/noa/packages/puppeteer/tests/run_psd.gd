extends SceneTree
## Checks of the PSD import without a window:
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_psd.gd
## A small layered PSD is written by this script (no file from anyone else), imported, changed like an artist would,
## and imported again: the rig must survive.

const DIR := "user://psd_test"

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	DirAccess.make_dir_recursive_absolute(DIR)
	test_reader()
	test_first_import()
	test_reimport()
	test_report_text()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


# ---------------------------------------------------------------------------------------------------------------
# A minimal PSD writer (8 bit RGB, layers with alpha, groups, ids, unicode names)

func ellipse(w: int, h: int, color: Color) -> Image:
	var img := Image.create(w, h, false, Image.FORMAT_RGBA8)
	img.fill(Color(0, 0, 0, 0))
	for y in h:
		for x in w:
			var q := Vector2((x + 0.5) / w * 2.0 - 1.0, (y + 0.5) / h * 2.0 - 1.0)
			if q.length() <= 1.0:
				img.set_pixel(x, y, color)
	return img


func u16(v: int) -> PackedByteArray:
	return PackedByteArray([(v >> 8) & 255, v & 255])


func u32(v: int) -> PackedByteArray:
	return PackedByteArray([(v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255])


func packbits(row: PackedByteArray) -> PackedByteArray:
	var out := PackedByteArray()
	var i := 0
	while i < row.size():
		var n := mini(128, row.size() - i)
		out.append(n - 1)
		out.append_array(row.slice(i, i + n))
		i += n
	return out


## layer: {name, rect: Rect2i, image: Image or null, id, visible, section (0 layer, 1 folder, 3 divider), rle}
func write_psd(width: int, height: int, layers: Array) -> PackedByteArray:
	var out := PackedByteArray()
	out.append_array("8BPS".to_ascii_buffer())
	out.append_array(u16(1))
	out.append_array(PackedByteArray([0, 0, 0, 0, 0, 0]))
	out.append_array(u16(3))
	out.append_array(u32(height))
	out.append_array(u32(width))
	out.append_array(u16(8))
	out.append_array(u16(3))
	out.append_array(u32(0))
	out.append_array(u32(0))
	var records := PackedByteArray()
	var data := PackedByteArray()
	for l: Dictionary in layers:
		var rect: Rect2i = l["rect"]
		var img: Image = l["image"]
		var chans := PackedByteArray()
		var planes: Array = []
		var ids := [0, 1, 2, -1]
		for ci in 4:
			var comp := 0
			var body := PackedByteArray()
			if img != null:
				var plane := PackedByteArray()
				var raw := img.get_data()
				for i in rect.size.x * rect.size.y:
					plane.append(raw[i * 4 + [0, 1, 2, 3][ci]])
				if l.get("rle", false):
					comp = 1
					var counts := PackedByteArray()
					var rows := PackedByteArray()
					for y in rect.size.y:
						var packed := packbits(plane.slice(y * rect.size.x, (y + 1) * rect.size.x))
						counts.append_array(u16(packed.size()))
						rows.append_array(packed)
					body = counts + rows
				else:
					body = plane
			planes.append(u16(comp) + body)
			chans.append_array(u16(ids[ci] & 0xFFFF))
			chans.append_array(u32(planes[ci].size()))
		var rec := PackedByteArray()
		rec.append_array(u32(rect.position.y))
		rec.append_array(u32(rect.position.x))
		rec.append_array(u32(rect.end.y))
		rec.append_array(u32(rect.end.x))
		rec.append_array(u16(4))
		rec.append_array(chans)
		rec.append_array("8BIMnorm".to_ascii_buffer())
		rec.append(255)
		rec.append(0)
		rec.append(0 if l.get("visible", true) else 2)
		rec.append(0)
		var extra := PackedByteArray()
		extra.append_array(u32(0))
		extra.append_array(u32(0))
		var nm := String(l["name"]).to_ascii_buffer() if String(l["name"]).is_valid_ascii_identifier() or true else PackedByteArray()
		var pascal := PackedByteArray([mini(nm.size(), 255)]) + nm
		while pascal.size() % 4 != 0:
			pascal.append(0)
		extra.append_array(pascal)
		# unicode name
		var uni := PackedByteArray()
		var s: String = l["name"]
		uni.append_array(u32(s.length()))
		for ch in s:
			uni.append_array(u16(ch.unicode_at(0)))
		if uni.size() % 2 == 1:
			uni.append(0)
		extra.append_array("8BIMluni".to_ascii_buffer() + u32(uni.size()) + uni)
		if int(l.get("id", -1)) >= 0:
			extra.append_array("8BIMlyid".to_ascii_buffer() + u32(4) + u32(int(l["id"])))
		if int(l.get("section", 0)) != 0:
			extra.append_array("8BIMlsct".to_ascii_buffer() + u32(4) + u32(int(l["section"])))
		rec.append_array(u32(extra.size()))
		rec.append_array(extra)
		records.append_array(rec)
		for p: PackedByteArray in planes:
			data.append_array(p)
	var layer_info := u16(layers.size()) + records + data
	if layer_info.size() % 2 == 1:
		layer_info.append(0)
	var section := u32(layer_info.size()) + layer_info + u32(0)
	out.append_array(u32(section.size()))
	out.append_array(section)
	# merged picture: raw, 3 channels
	out.append_array(u16(0))
	var merged := PackedByteArray()
	merged.resize(width * height * 3)
	merged.fill(128)
	out.append_array(merged)
	return out


func hero_layers(face_x := 60, eye_size := 24, with_body := true, face_name := "Face", face_id := 11) -> Array:
	var layers: Array = []
	if with_body:
		layers.append({"name": "Body", "rect": Rect2i(40, 120, 120, 120), "image": ellipse(120, 120, Color.RED), "id": 10, "rle": true})
	layers.append({"name": "</Layer group>", "rect": Rect2i(), "image": null, "section": 3, "id": 20})
	layers.append({"name": face_name, "rect": Rect2i(face_x, 20, 100, 100), "image": ellipse(100, 100, Color("f7e9c9")), "id": face_id})
	layers.append({"name": "Eye L", "rect": Rect2i(80, 50, eye_size, eye_size), "image": ellipse(eye_size, eye_size, Color.BLUE), "id": 12, "rle": true})
	layers.append({"name": "Hidden guide", "rect": Rect2i(0, 0, 50, 50), "image": ellipse(50, 50, Color.GREEN), "id": 13, "visible": false})
	layers.append({"name": "Head", "rect": Rect2i(), "image": null, "section": 1, "id": 21})
	return layers


# ---------------------------------------------------------------------------------------------------------------

func test_reader() -> void:
	var psd := PuppeteerPsd.read(write_psd(256, 256, hero_layers()))
	check(psd["error"] == "", "reader reads the test file: %s" % psd["error"])
	var by_path := {}
	for l: Dictionary in psd["layers"]:
		by_path[l["path"]] = l
	check(psd["layers"].size() == 5, "5 layers and groups (the divider is no layer), got %d" % psd["layers"].size())
	check(by_path.has("Body") and by_path.has("Head") and by_path.has("Head/Face") and by_path.has("Head/Eye L"), "group paths: %s" % str(by_path.keys()))
	check(by_path["Head"]["is_group"] and not by_path["Head/Face"]["is_group"], "group flag")
	check(by_path["Head/Face"]["id"] == 11 and by_path["Body"]["id"] == 10, "layer ids")
	check(by_path["Head/Face"]["rect"] == Rect2i(60, 20, 100, 100), "layer rectangle")
	var body: Image = by_path["Body"]["image"]
	check(body != null and body.get_size() == Vector2i(120, 120), "RLE layer decoded to its size")
	check(body.get_pixel(60, 60).is_equal_approx(Color.RED) and body.get_pixel(0, 0).a == 0.0, "RLE pixels: red inside, clear in the corner")
	var face: Image = by_path["Head/Face"]["image"]
	check(face.get_pixel(50, 50).is_equal_approx(Color("f7e9c9")), "raw layer pixels")
	check(not by_path["Head/Hidden guide"]["visible"], "hidden layer is flagged")
	check(psd["layers"][0]["name"] == "Body", "bottom layer first")
	check(PuppeteerPsd.read(PackedByteArray([1, 2, 3]))["error"] != "", "garbage is refused with a message")
	var cut := write_psd(256, 256, hero_layers()).slice(0, 400)
	check(PuppeteerPsd.read(cut)["error"] != "", "a cut-off file is refused")


func import(psd_bytes: PackedByteArray, name := "hero") -> Dictionary:
	var f := FileAccess.open("%s/%s.psd" % [DIR, name], FileAccess.WRITE)
	f.store_buffer(psd_bytes)
	f.close()
	return PuppeteerRigBuilder.import_psd("%s/%s.psd" % [DIR, name], "%s/%s.puppet" % [DIR, name])


func load_doc(name := "hero") -> Dictionary:
	return JSON.parse_string(FileAccess.get_file_as_string("%s/%s.puppet" % [DIR, name]))


func node_of(doc: Dictionary, id: String) -> Dictionary:
	for n: Dictionary in doc["nodes"]:
		if n["id"] == id:
			return n
	return {}


func test_first_import() -> void:
	DirAccess.remove_absolute("%s/hero.puppet" % DIR)
	var rep := import(write_psd(256, 256, hero_layers()))
	check(rep["ok"], "import works: %s" % rep["error"])
	check(rep["created"] and rep["added"].size() == 4, "4 new nodes (hidden layer left out), got %s" % str(rep["added"]))
	var doc := load_doc()
	check(PuppeteerFigureData.validate(doc).is_empty(), "the figure validates: %s" % str(PuppeteerFigureData.validate(doc)))
	check(node_of(doc, "head")["type"] == "part", "group is a part")
	check(node_of(doc, "head.face")["parent"] == "head" and node_of(doc, "head.eye_l")["parent"] == "head" and node_of(doc, "body")["parent"] == "", "parents follow the groups")
	var face := node_of(doc, "head.face")
	check(face["vertices"].size() >= 12 and face["indices"].size() >= 9, "face mesh has %d vertices" % (face["vertices"].size() / 2))
	check(face["draw_order"] > node_of(doc, "body")["draw_order"], "draw order follows the layer order")
	check(face["source"]["layer_id"] == 11 and doc["source"]["psd"] == "hero.psd", "source is recorded")
	check(doc["textures"].size() == 1 and FileAccess.file_exists("%s/hero_atlas.png" % DIR), "atlas picture written")
	var data := PuppeteerFigureData.from_file("%s/hero.puppet" % DIR)
	check(data != null, "the figure loads with its picture")
	if data != null:
		var fig := PuppeteerFigure.new()
		fig.data = data
		root.add_child(fig)
		fig.get_backend().advance(0.016)
		check(fig.get_figure_rect().size.x > 100.0, "the figure draws: rect %s" % str(fig.get_figure_rect()))
		# the mesh covers the layer: its vertices lie inside the layer rectangle (canvas center is the origin)
		var v: PackedVector2Array = (fig.get_backend() as PuppeteerRuntime).get_mesh_vertices("head.face")
		var inside := true
		for p in v:
			if p.x < 60 - 128 - 1 or p.x > 160 - 128 + 1 or p.y < 20 - 128 - 1 or p.y > 120 - 128 + 1:
				inside = false
		check(inside and v.size() >= 6, "mesh vertices lie on the layer")
		fig.queue_free()


func test_reimport() -> void:
	# The rig author adds a slider, a key shape, a warp deformer, moves the face mesh under it, and edits a vertex.
	var doc := load_doc()
	doc["parameters"].append({"id": "turn", "name": "Turn", "group": "Head", "min": -1, "max": 1, "default": 0})
	doc["bindings"].append({"node": "head", "property": "rotate", "params": ["turn"], "keys": [-1, 0, 1], "values": [-10, 0, 10]})
	doc["nodes"].append({"id": "face_warp", "type": "warp", "parent": "head", "rect": [-70, -110, 140, 140], "cols": 2, "rows": 2})
	var face := node_of(doc, "head.face")
	face["parent"] = "face_warp"
	var eye := node_of(doc, "head.eye_l")
	var eye_vertex_count: int = eye["vertices"].size() / 2
	doc["bindings"].append({"node": "head.eye_l", "property": "offsets", "params": ["turn"], "keys": [0, 1], "values": [_zeros(eye_vertex_count), _zeros(eye_vertex_count)]})
	doc["bindings"].append({"node": "head.face", "property": "offsets", "params": ["turn"], "keys": [0, 1], "values": [_zeros(face["vertices"].size() / 2), _zeros(face["vertices"].size() / 2)]})
	var old_face_x: float = face["vertices"][0]
	face["vertices"][0] = old_face_x + 3.0 # an edited vertex
	var old_face_vertices: Array = face["vertices"].duplicate()
	var f := FileAccess.open("%s/hero.puppet" % DIR, FileAccess.WRITE)
	f.store_string(JSON.stringify(doc, "\t"))
	f.close()
	# The artist moves the face 10 px right, makes the eye bigger, renames Face (same layer id), removes the Body and adds a Mouth.
	var layers := hero_layers(70, 30, false, "Face (big)", 11)
	layers.insert(4, {"name": "Mouth", "rect": Rect2i(90, 90, 30, 14), "image": ellipse(30, 14, Color.MAROON), "id": 14})
	var rep := import(write_psd(256, 256, layers))
	check(rep["ok"] and not rep["created"], "update works: %s" % rep["error"])
	var after := load_doc()
	check(PuppeteerFigureData.validate(after).is_empty(), "the updated figure validates: %s" % str(PuppeteerFigureData.validate(after)))
	check(after["parameters"].size() == 1 and after["parameters"][0]["id"] == "turn", "sliders survive")
	var kept_binding := false
	var eye_binding := false
	var face_binding := false
	for b: Dictionary in after["bindings"]:
		if b["node"] == "head" and b["property"] == "rotate":
			kept_binding = true
		if b["node"] == "head.eye_l" and b["property"] == "offsets":
			eye_binding = true
		if b["node"] == "head.face" and b["property"] == "offsets":
			face_binding = true
	check(kept_binding, "the key shape of the part survives")
	check(not eye_binding, "the eye got a new size: its vertex key shape is dropped")
	check(face_binding, "the face kept its size: vertex key shape stays")
	check(node_of(after, "face_warp").size() > 0 and node_of(after, "head.face")["parent"] == "face_warp", "the deformer and the parent the author gave survive")
	var nf := node_of(after, "head.face")
	check(nf["name"] == "Face (big)" and nf["source"]["path"] == "Head/Face (big)", "renamed layer is matched by its id and keeps its node")
	check(is_equal_approx(nf["vertices"][0], old_face_vertices[0] + 10.0), "moved layer: edited vertex kept and shifted by 10 (%s)" % str(nf["vertices"][0]))
	check(nf["vertices"].size() == old_face_vertices.size(), "vertex count kept")
	check(rep["moved"].size() == 1 and rep["resized"].size() == 1, "report: 1 moved, 1 resized, got %s / %s" % [rep["moved"], rep["resized"]])
	check("Head/Mouth" in rep["added"], "report: Mouth is new")
	check("Body" in rep["removed"] and node_of(after, "body")["hidden"], "report: Body is gone and hidden (node kept)")
	check(node_of(after, "head.mouth")["parent"] == "head", "the new layer sits in its group")
	# It still plays.
	var data := PuppeteerFigureData.from_file("%s/hero.puppet" % DIR)
	check(data != null, "the updated figure loads")
	if data != null:
		var fig := PuppeteerFigure.new()
		fig.data = data
		root.add_child(fig)
		fig.set_parameter("turn", 1.0)
		fig.get_backend().advance(0.016)
		check((fig.get_backend() as PuppeteerRuntime).get_mesh_vertices("head.face").size() > 3, "it plays")
		fig.queue_free()
	# A second update with nothing changed changes nothing.
	var before := FileAccess.get_file_as_string("%s/hero.puppet" % DIR)
	var rep2 := import(write_psd(256, 256, layers))
	var same := FileAccess.get_file_as_string("%s/hero.puppet" % DIR)
	check(rep2["added"].is_empty() and rep2["resized"].is_empty() and rep2["moved"].is_empty(), "no changes reported the second time: %s" % str(rep2))
	if before != same:
		FileAccess.open("/tmp/before.puppet", FileAccess.WRITE).store_string(before)
		FileAccess.open("/tmp/same.puppet", FileAccess.WRITE).store_string(same)
	check(before == same, "the file is identical after an update without changes")


func _zeros(count: int) -> Array:
	var out := []
	out.resize(count * 2)
	out.fill(0.0)
	return out


func test_report_text() -> void:
	var text := preload("res://addons/puppeteer/editor/psd_tools.gd").describe_report({"ok": false, "error": "boom"})
	check(text.contains("boom"), "error text")
