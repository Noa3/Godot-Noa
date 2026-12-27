extends SceneTree
## The Studio's navigation and start screen: the four steps, the start screen, the folded rig groups and the Advanced switch.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_studio_ux.gd

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	PuppeteerStudio.advanced_fallback = false
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1280, 720)
	root.add_child(studio)
	studio._timer.stop()
	await process_frame
	check(studio._start.visible, "the start screen shows while no figure is open")
	check(studio._nav.current_step() == "layers", "the first step is Layers")
	check(studio._nav.step_ids() == ["layers", "rig", "motion", "test"], "four steps: %s" % str(studio._nav.step_ids()))
	check(not studio._tabs.tabs_visible, "the tab bar is hidden: the steps are the navigation")
	check(not studio._iki_btn.visible and not studio._groups_check.visible and not studio._rig_menu.visible, "expert controls are hidden by default")
	check(studio._psd_btn.disabled, "there is nothing to update without a figure")

	check(studio.open_figure("res://addons/puppeteer/demo/hana/hana.puppet"), "Hana opens")
	await process_frame
	check(not studio._start.visible, "the start screen goes away when a figure is open")
	check(studio._layers_info.text.begins_with("21 layers") or studio._layers_info.text.contains("layers"), "the Layers page tells what it has: %s" % studio._layers_info.text)

	# rig groups are folded away
	var shown := _count(studio._tree.get_root())
	var presets := 0
	for n: Dictionary in studio.document.document["nodes"]:
		if String(n.get("preset", "")) != "":
			presets += 1
	check(presets > 10, "Hana has rig groups made by presets (%d)" % presets)
	var all_nodes: int = studio.document.document["nodes"].size()
	check(shown == all_nodes - presets, "the tree shows layers and real groups only: %d of %d, %d folded" % [shown, all_nodes, presets])
	check(studio._items.has("head.eye_l") and not studio._items.has("preset_blink"), "a layer is in the tree, a preset group is not")
	studio._groups_check.button_pressed = true
	await process_frame
	check(_count(studio._tree.get_root()) == all_nodes, "Show rig groups shows everything again")
	studio._groups_check.button_pressed = false

	# steps and sections
	studio._nav.select("rig", 1)
	check(studio._tabs.get_current_tab_control() == studio.keys, "Rig, section Key shapes shows the key shape panel")
	studio._nav.select("motion", 1)
	check(studio._tabs.get_current_tab_control() == studio.motion_panel.get_parent(), "Motion, section Motions shows the motion panel")
	studio._nav.select("test")
	check(studio._tabs.get_current_tab_control() == studio._params_page, "Test shows the sliders")
	studio._nav.show_page(studio.notes_panel.get_parent())
	check(studio._tabs.get_current_tab_control() == studio.notes_panel.get_parent(), "the Notes button shows the notes")
	studio._nav.show_page(studio.keys)
	check(studio._nav.current_step() == "rig", "showing a page selects its step")

	# the rig page makes presets and says so
	var fresh := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet", [])
	studio.set_document(fresh)
	studio._on_rig_item(PuppeteerStudio.RigItem.PRESETS)
	check(studio.document.can_undo(), "Add rig from layer names is an undo step")

	# Advanced
	studio._adv_check.button_pressed = true
	await process_frame
	check(studio._iki_btn.visible and studio._groups_check.visible and studio._rig_menu.visible and studio._watch.visible, "Advanced shows the expert controls")
	check(PuppeteerStudio.load_advanced(), "and it is remembered")
	studio._adv_check.button_pressed = false
	check(not studio._iki_btn.visible and not PuppeteerStudio.load_advanced(), "switching it off hides them again")

	# nothing is cut: the nav fits the panel
	studio.size = Vector2(1280, 720)
	await process_frame
	await process_frame
	var panel_w: float = studio._nav.size.x
	check(studio._nav.get_combined_minimum_size().x <= panel_w + 1.0, "the step buttons fit the side panel (%.0f of %.0f)" % [studio._nav.get_combined_minimum_size().x, panel_w])
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


func _count(item: TreeItem) -> int:
	var n := 0
	var c := item.get_first_child() if item != null else null
	while c != null:
		n += 1 + _count(c)
		c = c.get_next()
	return n
