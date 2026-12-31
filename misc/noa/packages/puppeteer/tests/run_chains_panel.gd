extends SceneTree
## Checks of the Studio's Chains tab: the chains of a figure are listed and shown, every number is one undo step, chains can be added
## (bending a curve or writing a slider), inputs added, changed and removed, and refusals say why.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_chains_panel.gd
## (run `godot --headless --editor --quit` once before so the demo figures are imported)

var failures := 0
var checks := 0


func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	await test_hana()
	await test_edits_only()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures, " (%d checks)" % checks)
	quit(0 if failures == 0 else 1)


func _studio(path: String) -> Array:
	var doc := PuppeteerDocument.load_file(path)
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1200, 700)
	root.add_child(studio)
	studio._timer.stop()
	await process_frame
	studio.set_document(doc)
	await process_frame
	return [studio, doc]


func _pick(o: OptionButton, id: String) -> void:
	for i in o.item_count:
		if String(o.get_item_metadata(i)) == id:
			o.select(i)
			return
	check(false, "option %s exists" % id)


func test_hana() -> void:
	var r := await _studio("res://addons/puppeteer/demo/hana/hana.puppet")
	var studio: PuppeteerStudio = r[0]
	var doc: PuppeteerDocument = r[1]
	var cp := studio.chains_panel
	check(cp.get_parent() is ScrollContainer and cp.get_parent().get_parent() == studio._tabs, "the tab sits in the tab container")
	check(cp._list_chains.item_count == 3, "Hana's three chains are listed (%d)" % cp._list_chains.item_count)
	check(cp._list_chains.get_selected_items() == PackedInt32Array([0]), "the first one is selected")
	check(cp._list_chains.get_item_text(0).contains("hair_l") and cp._list_chains.get_item_text(0).contains("5 rods") and cp._list_chains.get_item_text(0).contains("bends"), "the list says what the chain does: %s" % cp._list_chains.get_item_text(0))
	check(is_equal_approx(cp._length.value, 560.0) and is_equal_approx(cp._drag.value, 0.3) and is_equal_approx(cp._reach.value, 110.0) and is_equal_approx(cp._tilt.value, 22.0), "numbers are shown")
	check(cp._stiffness.selected == 1 and cp._inputs.item_count == 3, "stiffness and inputs are shown")
	check(not cp._scale.editable, "a chain without outputs has no output scale")
	# one drag, one undo step
	cp._drag.value = 0.5
	cp._drag.value = 0.6
	check(is_equal_approx(doc.document["chains"][0]["drag"], 0.6), "a number changes the document")
	doc.undo()
	check(is_equal_approx(doc.document["chains"][0]["drag"], 0.3), "one drag is one undo step")
	cp._reach.value = 80.0
	check(is_equal_approx(doc.document["chains"][0]["reach"], 80.0), "reach")
	cp._stiffness.select(3)
	cp._on_stiffness(3)
	check(doc.document["chains"][0]["stiffness"] == "high", "stiffness")
	doc.undo()
	check(doc.document["chains"][0]["stiffness"] == "low", "stiffness undo")
	# inputs
	cp._inputs.select(1)
	cp._show_input()
	check(is_equal_approx(cp._weight.value, 1.2) and cp._kind.selected == 1, "the selected input is shown (weight, kind)")
	cp._weight.value = 0.5
	cp._weight.value = 0.6
	check(is_equal_approx(doc.document["chains"][0]["inputs"][1]["weight"], 0.6), "input weight")
	doc.undo()
	check(is_equal_approx(doc.document["chains"][0]["inputs"][1]["weight"], 1.2), "one drag of the weight is one undo step")
	cp._kind.select(0)
	cp._on_kind(0)
	check(doc.document["chains"][0]["inputs"][1]["kind"] == "x", "kind")
	doc.undo()
	_pick(cp._new_input, "ParamBreath")
	cp._on_add_input()
	check((doc.document["chains"][0]["inputs"] as Array).size() == 4, "Add input (%s)" % cp._status.text)
	cp._on_add_input()
	check(cp._status.text.begins_with("Not added") and (doc.document["chains"][0]["inputs"] as Array).size() == 4, "the same slider twice is refused with a reason")
	cp._inputs.select(3)
	cp._on_remove_input()
	check((doc.document["chains"][0]["inputs"] as Array).size() == 3, "Remove input")
	# a new chain: bends a curve
	var before := (doc.document["chains"] as Array).size()
	_pick(cp._new_input, "ParamAngleX")
	_pick(cp._new_curve, "curve")
	cp._on_add()
	check((doc.document["chains"] as Array).size() == before + 1 and doc.document["chains"][before]["bend"] == "curve", "a chain that bends a curve (%s)" % cp._status.text)
	doc.undo()
	check((doc.document["chains"] as Array).size() == before, "undo")
	cp._new_curve.select(0)
	cp._on_add()
	check(cp._status.text.contains("choose a curve") and (doc.document["chains"] as Array).size() == before, "a chain that does nothing is refused with a reason")
	# a chain that writes a slider
	_pick(cp._new_input, "ParamAngleX")
	_pick(cp._new_output, "ParamBrowY")
	cp._new_segments.value = 3
	cp._on_add()
	check((doc.document["chains"] as Array).size() == before + 1, "a chain that writes a slider: %s" % cp._status.text)
	var added: Dictionary = doc.document["chains"][before]
	check(added["id"] == "chain_ParamBrowY" and added["outputs"][0]["segment"] == "tip" and int(added["segments"]) == 3, "its values")
	check(cp._selected_meta(cp._list_chains) == "chain_ParamBrowY" and cp._scale.editable, "it is selected and has an output scale")
	cp._scale.value = 2.0
	check(is_equal_approx(doc.document["chains"][before]["outputs"][0]["scale"], 2.0), "output scale")
	cp._stiffness.select(0)
	cp._on_stiffness(0)
	check(doc.document["chains"][before]["stiffness"] == "soft", "stiffness of the new chain")
	# the figure follows
	await process_frame
	check(studio.view.figure.data != null, "the figure was rebuilt")
	cp._on_try()
	check(cp._tween != null and cp._tween.is_valid(), "Try swings the first input")
	cp._tween.kill()
	cp._on_remove()
	check((doc.document["chains"] as Array).size() == before and cp._list_chains.item_count == before, "Remove")
	doc.undo()
	check(cp._list_chains.item_count == before + 1, "undo brings it back and the list follows")
	studio.queue_free()
	await process_frame


func test_edits_only() -> void:
	var doc := {"parameters": [{"id": "a"}, {"id": "b"}, {"id": "c"}], "nodes": [], "physics": [{"id": "s", "inputs": [{"param": "a", "weight": 1.0}], "output": {"param": "c", "scale": 1.0}}], "chains": []}
	check(PuppeteerAnimEdits.add_chain(doc, "x", [{"param": "a", "weight": 1.0, "kind": "x"}], [{"segment": "tip", "param": "b", "scale": 1.0}], {}), "add chain")
	check(not PuppeteerAnimEdits.add_chain_input(doc, "x", "a", 1.0, "x"), "the same input is refused")
	check(not PuppeteerAnimEdits.add_chain_input(doc, "x", "c", 1.0, "x"), "the output of a spring is not an input")
	check(not PuppeteerAnimEdits.add_chain_input(doc, "x", "b", 1.0, "x"), "the output of the chain is not an input")
	check(not PuppeteerAnimEdits.add_chain_input(doc, "x", "zz", 1.0, "x") and not PuppeteerAnimEdits.add_chain_input(doc, "x", "a", 1.0, "up"), "unknown slider or kind")
	check(not PuppeteerAnimEdits.remove_chain_input(doc, "x", "a"), "the last input stays")
	check(not PuppeteerAnimEdits.set_chain_stiffness(doc, "x", "wobbly"), "unknown stiffness")
	doc["chains"][0]["frequency"] = 3.0
	check(PuppeteerAnimEdits.set_chain_stiffness(doc, "x", "low") and not doc["chains"][0].has("frequency"), "a stiffness replaces a frequency")
	check(not PuppeteerAnimEdits.set_chain_stiffness(doc, "x", "low"), "no change, no edit")
	check(not PuppeteerAnimEdits.set_chain_input(doc, "x", "a", 1.0), "no change, no edit (input)")
	check(PuppeteerAnimEdits.set_chain_input(doc, "x", "a", 2.0, "angle") and doc["chains"][0]["inputs"][0]["kind"] == "angle", "weight and kind")
