extends SceneTree
## A mesh that is hidden where other meshes cover it ("occluded_by", an inverted mask; what Iki calls occlusion).
## Without a window only the data and the evaluation are checked; with one (xvfb-run, GL Compatibility) the picture is read back:
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_occlusion.gd
##   xvfb-run godot --rendering-driver opengl3 --rendering-method gl_compatibility --path misc/noa/packages/puppeteer -s tests/run_occlusion.gd -- out.png

var failures := 0
var checks := 0


func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	test_format()
	await test_runtime()
	test_edits()
	await test_studio()
	if DisplayServer.get_name() != "headless":
		await test_picture()
	else:
		print("(no window: the picture is not checked)")
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures, " (%d checks)" % checks)
	quit(0 if failures == 0 else 1)


func quad(id: String, x0: float, y0: float, x1: float, y1: float, order: float, extra := {}) -> Dictionary:
	var n := {"id": id, "type": "mesh", "texture": 0, "draw_order": order,
			"vertices": [x0, y0, x1, y0, x1, y1, x0, y1], "uvs": [0.1, 0.1, 0.9, 0.1, 0.9, 0.9, 0.1, 0.9], "indices": [0, 1, 2, 0, 2, 3]}
	n.merge(extra, true)
	return n


## A 16 x 16 white picture; the shown part is the red body, the occluders are hidden helpers.
func make_doc(nodes: Array, with_param := true) -> PuppeteerDocument:
	var img := Image.create(16, 16, false, Image.FORMAT_RGBA8)
	img.fill(Color.WHITE)
	var doc := {"format": "puppeteer-figure", "version": 1, "name": "occ", "textures": ["occ_atlas.png"], "nodes": nodes,
			"parameters": [{"id": "p", "name": "P", "group": "", "min": 0.0, "max": 1.0, "default": 0.0}] if with_param else [],
			"bindings": [], "expressions": [], "motions": [], "physics": []}
	return PuppeteerDocument.from_parts(doc, [img] as Array[Image], "")


func test_format() -> void:
	var good := make_doc([quad("a", -50, -50, 50, 50, 1, {"occluded_by": ["b"]}), quad("b", 0, -50, 50, 50, 2)])
	check(PuppeteerFigureData.validate(good.document).is_empty(), "a mesh occluded by another mesh is fine")
	var unknown := make_doc([quad("a", -50, -50, 50, 50, 1, {"occluded_by": ["zzz"]})])
	check(not PuppeteerFigureData.validate(unknown.document).is_empty(), "an unknown occluder is refused")
	var itself := make_doc([quad("a", -50, -50, 50, 50, 1, {"occluded_by": ["a"]})])
	check(not PuppeteerFigureData.validate(itself.document).is_empty(), "a mesh cannot occlude itself")
	var both := make_doc([quad("a", -50, -50, 50, 50, 1, {"occluded_by": ["b"], "masks": ["b"]}), quad("b", 0, -50, 50, 50, 2)])
	check(not PuppeteerFigureData.validate(both.document).is_empty(), "masks and occluded_by together are refused")
	var not_list := make_doc([quad("a", -50, -50, 50, 50, 1, {"occluded_by": "b"}), quad("b", 0, -50, 50, 50, 2)])
	check(not PuppeteerFigureData.validate(not_list.document).is_empty(), "occluded_by must be a list")
	check(PuppeteerKeyShapes.properties_of("mesh").has("occlusion") and PuppeteerKeyShapes.rest_value("occlusion", {"type": "mesh"}) == 1.0, "the key shape property exists")


## The document edits behind the Studio's menu: one undoable step each, refused when Iki's and our rules say no.
func test_edits() -> void:
	var doc := make_doc([quad("a", -50, -50, 50, 50, 1), quad("b", 0, -50, 50, 50, 2), quad("c", -50, -50, 0, 50, 3),
			{"id": "g", "type": "part", "name": "Group", "parent": ""}])
	check(PuppeteerOcclusionTools.candidates(doc.document, "a") == ["b", "c"], "candidates are the other meshes: %s" % str(PuppeteerOcclusionTools.candidates(doc.document, "a")))
	check(doc.set_occlusion("a", ["b", "c"], 0.6), "a layer can be hidden behind two others")
	var a := doc.find_node("a")
	check(a["occluded_by"] == ["b", "c"] and is_equal_approx(float(a["occlusion"]), 0.6), "the layer has the occluders and the amount")
	check(PuppeteerOcclusionTools.candidates(doc.document, "b") == ["c"], "an occluded layer cannot occlude another one: %s" % str(PuppeteerOcclusionTools.candidates(doc.document, "b")))
	check(PuppeteerFigureData.validate(doc.document).is_empty(), "the figure stays valid")
	check(doc.set_occlusion("a", ["b"], 1.0) and not doc.find_node("a").has("occlusion"), "an amount of 1 is the default and is not written")
	check(doc.set_occlusion("a", []) and not doc.find_node("a").has("occluded_by"), "an empty list removes the occlusion")
	check(not doc.set_occlusion("a", []), "removing what is not there changes nothing")
	check(not doc.set_occlusion("a", ["a"]) and not doc.set_occlusion("a", ["g"]) and not doc.set_occlusion("a", ["zzz"]) and not doc.set_occlusion("g", ["b"]), "itself, a group, an unknown id, and a group as the layer are refused")
	var masked := make_doc([quad("a", -50, -50, 50, 50, 1, {"masks": ["b"]}), quad("b", 0, -50, 50, 50, 2)])
	check(not masked.set_occlusion("a", ["b"]), "a masked layer cannot be occluded")
	# undo and redo
	check(doc.set_occlusion("a", ["c"], 0.5), "again")
	doc.undo()
	check(not doc.find_node("a").has("occluded_by"), "undo takes it back")
	doc.redo()
	check(doc.find_node("a")["occluded_by"] == ["c"], "redo brings it back")
	check(doc.set_mask_only("b", true) and doc.find_node("b")["mask_only"] and not doc.set_mask_only("b", true) and doc.set_mask_only("b", false) and not doc.find_node("b").has("mask_only"), "mask-only on and off")
	check(not doc.set_mask_only("g", true), "a group is not mask-only")


func test_studio() -> void:
	var doc := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1200, 700)
	root.add_child(studio)
	studio._timer.stop()
	await process_frame
	studio.set_document(doc)
	await process_frame
	var meshes := []
	for n: Dictionary in doc.document["nodes"]:
		if n["type"] == "mesh":
			meshes.append(n["id"])
	var layer: String = meshes[0]
	var other: String = meshes[1]
	studio._on_view_picked(layer)
	studio._on_rig_item(PuppeteerStudio.RigItem.OCCLUDE)
	check(studio._occlusion_dialog != null and studio._occlusion_dialog._ids.has(other) and not studio._occlusion_dialog._ids.has(layer), "the dialog lists the other layers")
	studio._occlusion_dialog._list.select(studio._occlusion_dialog._ids.find(other), false)
	studio._occlusion_dialog._amount.value = 0.7
	studio._occlusion_dialog.confirmed.emit()
	await process_frame
	var n := doc.find_node(layer)
	check(n.get("occluded_by", []) == [other] and is_equal_approx(float(n.get("occlusion", 1.0)), 0.7), "the dialog's choice reaches the document: %s" % str(n.get("occluded_by")))
	check(studio.view.figure.get_backend() != null and (studio.view.figure.get_backend() as PuppeteerRuntime)._groups.any(func(g: Dictionary) -> bool: return g.get("kind", "") == "occlusion"), "and the figure draws it")
	studio._on_rig_item(PuppeteerStudio.RigItem.UNOCCLUDE)
	check(not doc.find_node(layer).has("occluded_by"), "the menu removes it")
	doc.undo()
	check(doc.find_node(layer).has("occluded_by"), "undo brings it back")
	studio._on_rig_item(PuppeteerStudio.RigItem.MASK_ONLY)
	check(bool(doc.find_node(layer).get("mask_only", false)), "the menu makes the layer mask-only")
	studio.queue_free()


func make_figure(doc: PuppeteerDocument) -> PuppeteerFigure:
	var f := PuppeteerFigure.new()
	f.auto_blink = false
	f.auto_breath = false
	f.data = doc.make_figure_data()
	root.add_child(f)
	return f


func test_runtime() -> void:
	var doc := make_doc([quad("a", -50, -50, 50, 50, 1, {"occluded_by": ["b", "c"], "occlusion": 0.8}), quad("b", 0, -50, 50, 50, 2, {"mask_only": true}), quad("c", -50, -50, -20, 50, 3, {"mask_only": true})])
	var f := make_figure(doc)
	await process_frame
	var rt := f.get_backend() as PuppeteerRuntime
	check(rt != null and rt._groups.size() == 1 and rt._groups[0]["kind"] == "occlusion", "one occlusion group")
	check((rt._groups[0]["erasers"] as Array).size() == 2 and (rt._groups[0]["masks"] as Array).size() == 2, "with one eraser per occluder")
	check(is_equal_approx(rt._nodes[0]["occlusion"], 0.8), "the amount starts at the mesh's own occlusion")
	check(is_equal_approx(float((rt._groups[0]["material"] as ShaderMaterial).get_shader_parameter("amount")), 0.8), "and so does the shader")
	f.queue_free()
	# a key shape on occlusion
	var keyed := make_doc([quad("a", -50, -50, 50, 50, 1, {"occluded_by": ["b"]}), quad("b", 0, -50, 50, 50, 2, {"mask_only": true})])
	check(keyed.add_key("a", "occlusion", ["p"], [1.0]), "a key shape can be made on the property")
	check(keyed.set_key_value("a", "occlusion", ["p"], [1.0], 0.0), "and set")
	var f2 := make_figure(keyed)
	await process_frame
	var rt2 := f2.get_backend() as PuppeteerRuntime
	f2.set_parameter("p", 1.0)
	rt2.advance(0.0)
	check(is_equal_approx(rt2._nodes[0]["occlusion"], 0.0), "the slider at 1 gives amount 0 (the key's value)")
	f2.set_parameter("p", 0.25)
	rt2.advance(0.0)
	check(is_equal_approx(rt2._nodes[0]["occlusion"], 0.75), "and in between it blends: %f" % rt2._nodes[0]["occlusion"])
	check(is_equal_approx(float((rt2._groups[0]["material"] as ShaderMaterial).get_shader_parameter("amount")), 0.75), "and the shader follows")
	f2.queue_free()
	# a figure that names an occluder that does not exist is refused like any other invalid figure (it warns, nothing is drawn)
	var broken := make_doc([quad("a", -50, -50, 50, 50, 1)])
	broken.document["nodes"][0]["occluded_by"] = ["nope"]
	var f3 := make_figure(broken)
	await process_frame
	check(f3.get_backend() == null, "an unknown occluder: the figure is not built")
	f3.queue_free()


func region_color(img: Image, view: PuppeteerFramePicture, p: Vector2) -> Color:
	var q := view.figure_to_picture(p)
	return img.get_pixelv(Vector2i(q))


func render(doc: PuppeteerDocument, param := {}) -> Array:
	var view := PuppeteerFramePicture.new(doc, Vector2i(256, 256))
	root.add_child(view)
	await process_frame
	for id: String in param:
		view.figure.set_parameter(id, param[id])
	for i in 4:
		await process_frame
	view.frame()
	await RenderingServer.frame_post_draw
	await RenderingServer.frame_post_draw
	var img := view.get_texture().get_image()
	return [view, img]


func test_picture() -> void:
	var bg := PuppeteerFramePicture.BACKGROUND
	var red := Color(1, 0, 0)
	var nodes := [quad("a", -50, -50, 50, 50, 1, {"occluded_by": ["b"], "color": [1, 0, 0, 1]}),
			quad("b", 0, -50, 70, 50, 2, {"mask_only": true})]
	var doc := make_doc(nodes)
	var r: Array = await render(doc)
	var view: PuppeteerFramePicture = r[0]
	var img: Image = r[1]
	var out := OS.get_cmdline_user_args()
	if out.size() > 0:
		img.save_png(out[0])
	var left := region_color(img, view, Vector2(-25, 0))
	var right := region_color(img, view, Vector2(25, 0))
	var outside := region_color(img, view, Vector2(55, 0))
	check(left.is_equal_approx(red) or (left.r > 0.95 and left.g < 0.05 and left.b < 0.05), "the part shows where the occluder is not: %s" % str(left))
	check(right.is_equal_approx(bg) or (absf(right.r - bg.r) < 0.03 and absf(right.g - bg.g) < 0.03), "and is gone where the occluder covers it: %s" % str(right))
	check(absf(outside.r - bg.r) < 0.03, "nothing is drawn by the occluder itself (mask_only): %s" % str(outside))
	view.queue_free()
	# half the amount: half hidden
	var half_nodes := nodes.duplicate(true)
	half_nodes[0]["occlusion"] = 0.5
	r = await render(make_doc(half_nodes))
	var h := region_color(r[1], r[0], Vector2(25, 0))
	check(h.r > bg.r + 0.2 and h.r < 0.95 and h.g < 0.5, "an amount of 0.5 hides half of it: %s" % str(h))
	(r[0] as Node).queue_free()
	# a slider that fades the occlusion
	var keyed := make_doc(nodes.duplicate(true))
	keyed.add_key("a", "occlusion", ["p"], [1.0])
	keyed.set_key_value("a", "occlusion", ["p"], [1.0], 0.0)
	r = await render(keyed, {"p": 1.0})
	var shown := region_color(r[1], r[0], Vector2(25, 0))
	check(shown.r > 0.95 and shown.g < 0.05, "the key shape at 1 brings it back: %s" % str(shown))
	(r[0] as Node).queue_free()
	r = await render(keyed, {"p": 0.0})
	var gone := region_color(r[1], r[0], Vector2(25, 0))
	check(absf(gone.r - bg.r) < 0.03, "and at 0 it is hidden: %s" % str(gone))
	(r[0] as Node).queue_free()
	# two occluders: their union hides it
	var two := [quad("a", -50, -50, 50, 50, 1, {"occluded_by": ["b", "c"], "color": [1, 0, 0, 1]}),
			quad("b", 0, -50, 50, 0, 2, {"mask_only": true}), quad("c", -50, 0, 0, 50, 3, {"mask_only": true})]
	r = await render(make_doc(two))
	var t := r[1] as Image
	var tv := r[0] as PuppeteerFramePicture
	var tl := region_color(t, tv, Vector2(-25, -25)) # free
	var tb := region_color(t, tv, Vector2(25, -25)) # under b
	var tc := region_color(t, tv, Vector2(-25, 25)) # under c
	var td := region_color(t, tv, Vector2(25, 25)) # free
	check(tl.r > 0.95 and td.r > 0.95 and absf(tb.r - bg.r) < 0.03 and absf(tc.r - bg.r) < 0.03, "two occluders hide both places: %s" % str([tl, tb, tc, td]))
	tv.queue_free()
	# an occluder that is see-through hides nothing
	var faint := nodes.duplicate(true)
	faint[1]["opacity"] = 0.0
	r = await render(make_doc(faint))
	var nothing := region_color(r[1], r[0], Vector2(25, 0))
	check(nothing.r > 0.95 and nothing.g < 0.05, "a see-through occluder hides nothing: %s" % str(nothing))
	(r[0] as Node).queue_free()
	# something drawn behind shows through where the part is hidden
	var behind := [quad("z", -50, -50, 50, 50, 0, {"color": [0, 0, 1, 1]})] + nodes.duplicate(true)
	r = await render(make_doc(behind))
	var through := region_color(r[1], r[0], Vector2(25, 0))
	check(through.b > 0.95 and through.r < 0.05, "what is drawn behind shows where the part is hidden: %s" % str(through))
	(r[0] as Node).queue_free()
