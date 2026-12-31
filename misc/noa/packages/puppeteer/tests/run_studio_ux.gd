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
	check(studio._next_btns.size() == 2 and studio._next_btns[0].disabled and studio._next_btns[1].disabled, "the Next buttons are off without a figure")
	check(not studio._layers_hint.visible and not studio._layers_info.text.contains("left"), "the Layers page does not talk about a list when there is none: %s" % studio._layers_info.text)
	check(studio._nav.active_steps() == ["layers"], "exactly one step looks active: %s" % str(studio._nav.active_steps()))
	check(studio._speak_btn.disabled, "the sample cannot be spoken without a figure")
	check(not studio._side.visible and not studio._tree_box.visible, "no side panel and no layer list while no figure is open")

	check(studio.open_figure("res://addons/puppeteer/demo/hana/hana.puppet"), "Hana opens")
	await process_frame
	check(not studio._start.visible and studio._side.visible, "the start screen goes away when a figure is open")
	check(not studio._next_btns[0].disabled and studio._psd_btn.text.begins_with("Update from "), "with a figure Next is on and the button names the source: %s" % studio._psd_btn.text)
	check(studio._layers_info.text.begins_with("21 layers") or studio._layers_info.text.contains("layers"), "the Layers page tells what it has: %s" % studio._layers_info.text)

	# rig groups are folded away
	var shown := _count(studio._tree.get_root())
	var presets := 0
	for n: Dictionary in studio.document.document["nodes"]:
		if String(n.get("preset", "")) != "":
			presets += 1
	check(presets > 10, "Hana has rig groups made by presets (%d)" % presets)
	var all_nodes: int = studio.document.document["nodes"].size()
	var single := 0 # a group around one layer is folded too
	for n: Dictionary in studio.document.document["nodes"]:
		if String(n["type"]) == "part" and String(n.get("preset", "")) == "" and studio.document.children_of(String(n["id"])).size() == 1:
			single += 1
			check(not studio._items.has(n["id"]), "the group around one layer is not in the tree: %s" % n["id"])
	check(single > 0, "Hana has groups around one layer (%d)" % single)
	check(shown == all_nodes - presets - single, "the tree shows layers and real groups only: %d of %d, %d preset groups and %d single groups folded" % [shown, all_nodes, presets, single])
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

	# one active step, the layer list only in Layers and Rig, the timeline only on the Motions page
	for step: String in ["layers", "rig", "motion", "test"]:
		studio._nav.select(step)
		check(studio._nav.active_steps() == [step], "only %s looks active: %s" % [step, str(studio._nav.active_steps())])
		var list_step := step == "layers" or step == "rig"
		check(studio._tree_box.visible == list_step, "the layer list is %s in %s" % ["shown" if list_step else "hidden", step])
	studio._nav.select("rig")
	studio._list_btn.button_pressed = false
	studio._update_layout()
	check(not studio._tree_box.visible, "the layer list can be folded away")
	studio._list_btn.button_pressed = true
	studio._update_layout()
	studio._nav.select("motion", 1)
	studio.document.add_motion("wave", 2.0, false)
	await process_frame
	studio.motion_panel._select_by_meta(studio.motion_panel._list_motions, "wave")
	studio.motion_panel._show_selected()
	check(studio.motion_panel.timeline_box.get_parent() == studio._centre and studio.motion_panel.timeline_box.visible, "the timeline is below the figure on the Motions page")
	check(studio.motion_panel._details.visible and not studio.motion_panel.timeline_box.get_parent() == studio.motion_panel, "the details show for a selected motion")
	studio._nav.select("motion", 0)
	check(not studio.motion_panel.timeline_box.visible, "the timeline is hidden on the other pages")
	studio._nav.select("motion", 1)
	studio.motion_panel._list_motions.deselect_all()
	studio.motion_panel._show_selected()
	check(not studio.motion_panel._details.visible and not studio.motion_panel.timeline_box.visible, "without a selected motion the details and the timeline are folded away")

	var mp = studio.motion_panel
	check(mp._name_edit.placeholder_text.length() <= 14, "the placeholder of the name field is short: %s" % mp._name_edit.placeholder_text)
	# the Test step: life runs only there
	var f: PuppeteerFigure = studio.view.figure
	check(not f.preview_life and not f.calm_idle and not f.auto_blink, "no life outside the Test step")
	studio._nav.select("test")
	check(f.preview_life and f.auto_blink and f.auto_breath and f.calm_idle and not f.look_at_mouse, "the Test step starts blink, breath and the calm idle")
	var std := f.get_backend().get_standard_parameters()
	f._breath_time = 0.0 # outside the editor the life also runs before the Test step, so the clock depends on how long the test ran
	f._process(0.9)
	check(absf(f.get_parameter(String(std["breath"])) - 1.0) < 0.05, "the figure breathes in the editor while testing")
	studio._life_checks["mouse"].button_pressed = true
	check(f.look_at_mouse, "Eyes follow the mouse can be switched on")
	studio._life_checks["mouse"].button_pressed = false
	studio._on_speak()
	check(studio._speaker.is_speaking(), "Speak a sample plays the sound")
	f._process(0.05)
	studio._nav.select("rig")
	check(not studio._speaker.is_speaking() and not f.preview_life and not f.calm_idle, "leaving the Test step stops the life and the sample")
	var sample := PuppeteerStudio.make_sample()
	check(sample.data.size() > 22050 * 2 and sample.format == AudioStreamWAV.FORMAT_16_BITS, "the sample is a made-up sound of about two seconds")

	# nothing is cut: the nav fits the panel
	studio.size = Vector2(1280, 720)
	await process_frame
	await process_frame
	var panel_w: float = studio._nav.size.x
	check(studio._nav.get_combined_minimum_size().x <= panel_w + 1.0, "the step buttons fit the side panel (%.0f of %.0f)" % [studio._nav.get_combined_minimum_size().x, panel_w])
	# the figure is fitted again when the view changes size, until the person zooms
	studio._nav.select("layers")
	studio.view.frame_figure()
	var zoom0: float = studio.view.zoom
	studio.size = Vector2(1280, 560)
	await process_frame
	await process_frame
	check(not is_equal_approx(studio.view.zoom, zoom0) and not studio.view.user_view, "a smaller view fits the figure again: %.3f -> %.3f" % [zoom0, studio.view.zoom])
	studio.view.user_view = true
	var zoom1: float = studio.view.zoom
	studio.size = Vector2(1280, 720)
	await process_frame
	await process_frame
	check(is_equal_approx(studio.view.zoom, zoom1), "after the person zoomed, the view keeps its zoom")
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


func _count(item: TreeItem) -> int:
	var n := 0
	var c := item.get_first_child() if item != null else null
	while c != null:
		n += 1 + _count(c)
		c = c.get_next()
	return n
