@tool
class_name PuppeteerStudio
extends VBoxContainer
## The Puppeteer Studio: one window (a main-screen tab of the editor) to look at and rig a figure.
##
## Left the parts of the figure as a tree (with a checkbox to show or hide each), in the middle the figure with zoom and pan,
## right the sliders of the parameters by group. Above: open, save, undo, redo, and the link to the PSD the figure was made
## from: when the PSD is saved by the painting program the figure is updated by itself (unsaved changes in the Studio are kept
## because the update merges into them; if there are unsaved changes the Studio asks first).
##
## The window only shows a [PuppeteerDocument] and calls its functions; all editing logic lives there.
## Editor code: it is not part of an exported game.

const _Tools := preload("res://addons/puppeteer/editor/psd_tools.gd")

const POLL_SECONDS := 1.0
const PSD_RETRIES := 10 # a PSD that cannot be read this many checks in a row is reported

var document: PuppeteerDocument
var view: PuppeteerStudioView
var keys: PuppeteerKeyPanel
var physics_panel: PuppeteerPhysicsPanel
var chains_panel: PuppeteerChainsPanel
var expression_panel: PuppeteerExpressionPanel
var motion_panel: PuppeteerMotionPanel
var notes_panel: PuppeteerNotesPanel
var helper_panel: PuppeteerHelperPanel

var _tree: Tree
var _params_box: VBoxContainer
var _tabs: TabContainer
var _param_sig := 0
var _tree_sig := 0
var _status: Label
var _nav: PuppeteerStepNav
var _start: Control
var _groups_check: CheckBox
var _adv_check: CheckButton
var _iki_btn: Button
var _layers_page: Control
var _rig_page: Control
var _params_page: Control
var _layers_info: Label
var _psd_dialog: FileDialog
var _advanced := false
var _advanced_nodes: Array[Control] = []
var _save_btn: Button
var _undo_btn: Button
var _redo_btn: Button
var _psd_btn: Button
var _coverage_btn: Button
var _coverage_dialog: FileDialog
var _watch: CheckBox
var _banner: PanelContainer
var _banner_label: Label
var _open_dialog: FileDialog
var _report_dialog: AcceptDialog
var _replace_dialog: ConfirmationDialog
var _occlusion_dialog: PuppeteerOcclusionDialog
var _occlusion_layer := ""
var _sliders := {} # parameter id -> HSlider
var _values := {} # parameter id -> float (what the sliders show; kept when the figure is rebuilt)
var _items := {} # node id -> TreeItem
var _building := false

var _psd_applied := 0 # modified time of the PSD the figure is up to date with
var _psd_candidate := Vector2i.ZERO # (time, size) seen on the last check, waiting to stay the same
var _psd_unreadable := 0
var _psd_pending := false # a changed PSD waits for the person (unsaved changes)
var _timer: Timer
var _rig_menu: MenuButton
var _iki_dialog: FileDialog
var _tree_box: VBoxContainer
var _side: VBoxContainer # the side panel: steps and pages (not shown without a figure)
var _list_btn: Button # shows or hides the layer list (Layers and Rig steps only)
var _max_btn: Button
var _centre: VBoxContainer # the figure with the motion timeline below it
var _next_btns: Array[Button] = []
var _life_checks := {} # "blink" | "breath" | "idle" | "mouse" -> CheckBox
var _speak_btn: Button
var voice_box: PuppeteerVoiceBox
var _speaker: PuppeteerSpeaker
var _layers_hint: Label

enum RigItem { LATTICE_3, LATTICE_5, CURVE_H, CURVE_V, GROUP, REMOVE, PRESETS, OCCLUDE, UNOCCLUDE, MASK_ONLY, CHECK, PRESET_FIRST = 100 }


func _init() -> void:
	name = "Puppeteer"
	size_flags_horizontal = Control.SIZE_EXPAND_FILL
	size_flags_vertical = Control.SIZE_EXPAND_FILL
	_advanced = load_advanced()
	var bar := HBoxContainer.new()
	add_child(bar)
	bar.add_child(_button("Open...", "Open a .puppet figure (or an .iki model)", _show_open, "Load"))
	bar.add_child(_button("New from PSD...", "Make a figure from a layered PSD: every layer becomes a part of the figure", _show_new_psd, "New"))
	bar.add_child(VSeparator.new())
	_save_btn = _button("Save", "Save the figure and its pictures", _on_save, "Save")
	bar.add_child(_save_btn)
	_undo_btn = _button("Undo", "Undo the last change", _on_undo, "UndoRedo")
	bar.add_child(_undo_btn)
	_redo_btn = _button("Redo", "Redo", _on_redo, "Redo")
	bar.add_child(_redo_btn)
	bar.add_child(VSeparator.new())
	bar.add_child(_button("Fit", "Show the whole figure", func() -> void: view.frame_figure(), "CenterView"))
	_list_btn = _button("Layer list", "Show or hide the list of layers (it is shown in the Layers and Rig steps)", func() -> void: _update_layout(), "AnimationTrackList")
	_list_btn.toggle_mode = true
	_list_btn.button_pressed = true
	bar.add_child(_list_btn)
	var spacer := Control.new()
	spacer.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	bar.add_child(spacer)
	_iki_btn = _button("Save as .iki...", "Save a copy for tools that read the Iki format; the report says what it cannot carry", _show_save_iki, "Save")
	bar.add_child(_iki_btn)
	_max_btn = _button("Maximize", "Give the Studio the whole editor window (hides the docks); press again to go back", _on_maximise, "DistractionFree")
	_max_btn.toggle_mode = true
	bar.add_child(_max_btn)
	_adv_check = CheckButton.new()
	_adv_check.text = "Advanced"
	_adv_check.tooltip_text = "Show the expert controls: rig groups in the layer list, deformers and masks, PSD watching, .iki export, names (ids) of layers"
	_adv_check.button_pressed = _advanced
	_adv_check.toggled.connect(_on_advanced_toggled)
	bar.add_child(_adv_check)

	_banner = PanelContainer.new()
	_banner.visible = false
	var banner_row := HBoxContainer.new()
	_banner.add_child(banner_row)
	_banner_label = Label.new()
	_banner_label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	banner_row.add_child(_banner_label)
	banner_row.add_child(_button("Update now", "Merge the changed PSD into the figure. You can undo it.", _on_update_psd))
	banner_row.add_child(_button("Later", "", func() -> void: _banner.visible = false))
	add_child(_banner)

	var split := HSplitContainer.new()
	split.size_flags_vertical = Control.SIZE_EXPAND_FILL
	add_child(split)
	var tree_box := VBoxContainer.new()
	_tree_box = tree_box
	split.add_child(tree_box)
	_tree = Tree.new()
	_tree.custom_minimum_size = Vector2(150, 0)
	_tree.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_tree.columns = 2
	_tree.set_column_expand(1, false)
	_tree.set_column_custom_minimum_width(1, 28)
	_tree.hide_root = true
	_tree.item_selected.connect(_on_tree_selected)
	_tree.item_edited.connect(_on_tree_edited)
	tree_box.add_child(_tree)
	_groups_check = CheckBox.new()
	_groups_check.text = "Show rig groups"
	_groups_check.tooltip_text = "The groups and lattices that the presets made around the layers (Head turn, Blink, ...) are folded away; show them to edit their key shapes"
	_groups_check.toggled.connect(func(_on: bool) -> void:
		_tree_sig = 0
		_rebuild_tree())
	tree_box.add_child(_groups_check)
	var inner := HSplitContainer.new()
	inner.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	split.add_child(inner)
	_centre = VBoxContainer.new()
	_centre.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_centre.add_theme_constant_override("separation", 4)
	inner.add_child(_centre)
	view = PuppeteerStudioView.new()
	view.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	view.size_flags_vertical = Control.SIZE_EXPAND_FILL
	view.picked.connect(_on_view_picked)
	_centre.add_child(view)
	_build_start_screen()
	var side := VBoxContainer.new()
	_side = side
	side.custom_minimum_size = Vector2(300, 0)
	inner.add_child(side)
	_nav = PuppeteerStepNav.new()
	side.add_child(_nav)
	_tabs = TabContainer.new()
	_tabs.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_tabs.theme_type_variation = &"TabContainerOdd"
	side.add_child(_tabs)
	_nav.setup(_tabs)
	var scroll := ScrollContainer.new()
	scroll.name = "Parameters"
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	_params_page = scroll
	var test_box := _page_box()
	scroll.add_child(test_box)
	_make_life_box(test_box)
	var slider_head := Label.new()
	slider_head.text = "Sliders"
	slider_head.add_theme_font_size_override("font_size", 15)
	slider_head.add_theme_color_override("font_color", _accent())
	test_box.add_child(slider_head)
	_params_box = VBoxContainer.new()
	_params_box.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	test_box.add_child(_params_box)
	_tabs.add_child(scroll)
	keys = PuppeteerKeyPanel.new()
	keys.view = view
	keys.values_of = _slider_values_of
	keys.set_slider = _set_slider
	_tabs.add_child(keys)
	view.handles_dragged.connect(keys.on_handles_dragged)
	_tabs.tab_changed.connect(func(_i: int) -> void:
		keys.set_node(view.selected)
		_update_physics_pause()
		if _tabs.get_current_tab_control() != motion_panel.get_parent():
			motion_panel.stop_preview())
	physics_panel = PuppeteerPhysicsPanel.new()
	chains_panel = PuppeteerChainsPanel.new()
	expression_panel = PuppeteerExpressionPanel.new()
	motion_panel = PuppeteerMotionPanel.new()
	notes_panel = PuppeteerNotesPanel.new()
	helper_panel = PuppeteerHelperPanel.new()
	helper_panel.notes_text = _open_notes_text
	notes_panel.current_motion = _paused_motion
	view.pin_placed.connect(notes_panel.on_pin_placed)
	view.pin_clicked.connect(notes_panel.on_pin_clicked)
	view.arrow_placed.connect(notes_panel.on_arrow_placed)
	for panel: PuppeteerTimedPanel in _timed_panels():
		panel.view = view
		panel.values_of = _slider_values_of
		panel.set_slider = _set_slider
		panel.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		var scroller := ScrollContainer.new()
		scroller.name = panel.name
		scroller.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
		scroller.add_child(panel)
		_tabs.add_child(scroller)
	_layers_page = _make_layers_page()
	_tabs.add_child(_layers_page)
	_rig_page = _make_rig_page()
	_tabs.add_child(_rig_page)
	_nav.add_step("layers", "Layers", "1. The parts of the figure: where they come from and which are shown", _icon("Image"), [["Layers", _layers_page]])
	_nav.add_step("rig", "Rig", "2. Give the layers sliders: head turn, blink, mouth, key shapes, springs, hair chains", _icon("Skeleton2D"), [["Start", _rig_page], ["Key shapes", keys], ["Physics", physics_panel.get_parent()], ["Chains", chains_panel.get_parent()]])
	_nav.add_step("motion", "Motion", "3. Faces (expressions) and motions that change sliders over time", _icon("Animation"), [["Faces", expression_panel.get_parent()], ["Motions", motion_panel.get_parent()]])
	_nav.add_step("test", "Test", "4. See the figure alive: blink, breath, idle, eyes that follow the mouse, a spoken sample, and the sliders", _icon("Play"), [["Play", _params_page]])
	_nav.add_side("Notes", "Notes pinned on a frame of the figure", _icon("Edit"), notes_panel.get_parent())
	_nav.add_side("AI helper", "Optional: let an AI agent of your own choice work on the figure", _icon("NodeInfo"), helper_panel.get_parent())
	motion_panel.remove_child(motion_panel.timeline_box)
	_centre.add_child(motion_panel.timeline_box)
	motion_panel.timeline_box.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	motion_panel.timeline_active = false
	_nav.page_selected.connect(_on_page_selected)
	_speaker = PuppeteerSpeaker.new()
	_speaker.name = "SamplePlayer"
	_speaker.figure = view.figure
	add_child(_speaker)
	voice_box.speaker = _speaker
	voice_box.prepare = func() -> void:
		_speaker.figure = view.figure
		view.figure.preview_life = true

	_status = Label.new()
	_status.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	_status.add_theme_font_size_override("font_size", 13)
	add_child(_status)

	_timer = Timer.new()
	_timer.wait_time = POLL_SECONDS
	_timer.timeout.connect(_poll_psd)
	add_child(_timer)
	_apply_advanced()
	_refresh_buttons()
	_nav.select("layers")
	_set_status("Open a figure to start.")


func _ready() -> void:
	_timer.start()


## The motion that is selected in the Motions tab and where its playhead is ({} if none): what a note pinned now refers to.
func _paused_motion() -> Dictionary:
	var id := motion_panel._selected_meta(motion_panel._list_motions) if motion_panel != null else ""
	if id.is_empty() or motion_panel._playing or _tabs.get_current_tab_control() != motion_panel.get_parent():
		return {}
	return {"id": id, "time": motion_panel._timeline.time}


## The open notes as text for a revision commission ("" if there are none).
func _open_notes_text() -> String:
	if document == null:
		return ""
	for n: Dictionary in document.document.get("notes", []):
		if not bool(n.get("done", false)):
			return PuppeteerNotes.brief(document.document, document.path.get_file().get_basename())
	return ""


func _timed_panels() -> Array[PuppeteerTimedPanel]:
	return [physics_panel, chains_panel, expression_panel, motion_panel, notes_panel, helper_panel]


func _button(text: String, tip: String, callback: Callable, icon_name := "") -> Button:
	var b := Button.new()
	b.text = text
	b.tooltip_text = tip
	b.pressed.connect(callback)
	if icon_name != "":
		b.icon = _icon(icon_name)
	return b


## An icon of the editor's theme (null outside the editor or when the editor has no such icon).
func _icon(icon_name: String) -> Texture2D:
	if Engine.is_editor_hint() and EditorInterface != null:
		var theme := EditorInterface.get_editor_theme()
		if theme != null and theme.has_icon(icon_name, "EditorIcons"):
			return theme.get_icon(icon_name, "EditorIcons")
	return null


func _accent() -> Color:
	if has_theme_color("accent_color", "Editor"):
		return get_theme_color("accent_color", "Editor")
	return Color(1.0, 0.78, 0.3)


## Whether the expert controls are shown. Kept in the editor settings (a plain flag outside the editor, for tests).
static var advanced_fallback := false


static func load_advanced() -> bool:
	if Engine.is_editor_hint() and EditorInterface != null:
		var es := EditorInterface.get_editor_settings()
		if es != null and es.has_setting("puppeteer/studio/advanced"):
			return bool(es.get_setting("puppeteer/studio/advanced"))
	return advanced_fallback


static func save_advanced(on: bool) -> void:
	advanced_fallback = on
	if Engine.is_editor_hint() and EditorInterface != null:
		var es := EditorInterface.get_editor_settings()
		if es != null:
			es.set_setting("puppeteer/studio/advanced", on)


func _on_advanced_toggled(on: bool) -> void:
	_advanced = on
	save_advanced(on)
	_apply_advanced()
	_tree_sig = 0
	_rebuild_tree()


func _apply_advanced() -> void:
	_iki_btn.visible = _advanced
	_groups_check.visible = _advanced
	if not _advanced:
		_groups_check.set_pressed_no_signal(false)
	for c in _advanced_nodes:
		c.visible = _advanced
	if motion_panel != null:
		motion_panel.show_ids = _advanced
		motion_panel.refresh()


# ---------------------------------------------------------------------------------------------------------------
# The start screen and the pages of the side panel

func _build_start_screen() -> void:
	var scroll := ScrollContainer.new() # scrolls where the window is too small for the whole start screen
	scroll.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_AUTO
	view.add_child(scroll)
	_start = scroll
	var center := CenterContainer.new()
	center.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	center.size_flags_vertical = Control.SIZE_EXPAND_FILL
	center.mouse_filter = Control.MOUSE_FILTER_PASS
	scroll.add_child(center)
	var panel := PanelContainer.new()
	var style := StyleBoxFlat.new()
	style.bg_color = Color(0.12, 0.13, 0.15, 1.0)
	style.set_content_margin_all(18)
	style.set_corner_radius_all(6)
	style.set_border_width_all(1)
	style.border_color = Color(1, 1, 1, 0.12)
	panel.add_theme_stylebox_override("panel", style)
	center.add_child(panel)
	var box := VBoxContainer.new()
	box.custom_minimum_size = Vector2(400, 0)
	box.add_theme_constant_override("separation", 8)
	panel.add_child(box)
	var title := Label.new()
	title.text = "Puppeteer Studio"
	title.add_theme_font_size_override("font_size", 22)
	title.add_theme_color_override("font_color", _accent())
	box.add_child(title)
	box.add_child(_wrapped("Make a 2D figure that moves: a head that turns, eyes that blink, a mouth, hair that swings."))
	box.add_child(_button("Open a figure...", "A .puppet figure, or an .iki model", _show_open, "Load"))
	box.add_child(_button("New figure from a layered PSD...", "Every layer of the PSD becomes a part of the figure; name the layers by what they are (Face, Eye L, Hair front, ...)", _show_new_psd, "New"))
	box.add_child(_button("Try Hana, the demo figure", "Opens the demo character that comes with the package", _open_demo, "Play"))
	box.add_child(HSeparator.new())
	var note := _wrapped("A flat picture cannot be rigged as it is: the figure needs its parts (face, eyes, mouth, hair in front and behind, arms, clothes) on separate layers, "
			+ "with the hidden parts drawn too. Cut the picture into layers in a painting program and save a PSD, or let an AI agent of your own choice do it with the create-figure skill that comes with the package.")
	note.add_theme_font_size_override("font_size", 13)
	box.add_child(note)
	var path := _wrapped("The path:  1 Layers  >  2 Rig  >  3 Motion  >  4 Test")
	path.add_theme_color_override("font_color", _accent())
	box.add_child(path)


func _wrapped(text: String) -> Label:
	var l := Label.new()
	l.text = text
	l.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	l.custom_minimum_size = Vector2(380, 0)
	return l


func _open_demo() -> void:
	var path := "res://addons/puppeteer/demo/hana/hana.puppet"
	if not FileAccess.file_exists(path):
		path = "res://addons/puppeteer/demo/pomi.puppet"
	if not open_figure(path):
		_set_status("The demo figure is not in this project.")


func _page_box() -> VBoxContainer:
	var box := VBoxContainer.new()
	box.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	box.add_theme_constant_override("separation", 8)
	return box


func _scroll_page(page_name: String, content: Control) -> ScrollContainer:
	var scroll := ScrollContainer.new()
	scroll.name = page_name
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	scroll.add_child(content)
	return scroll


func _make_layers_page() -> Control:
	var box := _page_box()
	_layers_hint = _wrapped("Tick a layer in the layer list to show or hide it, click it to select it.")
	box.add_child(_layers_hint)
	_layers_info = _wrapped("")
	box.add_child(_layers_info)
	_psd_btn = _button("Update from the source", "Read the PSD (or layers.json) the figure was made from again and merge it into the figure. You can undo it.", _on_update_psd, "Reload")
	box.add_child(_psd_btn)
	_coverage_btn = _button("Check the layers against the picture", "Compares the layers with the picture they were cut from: how much of the character is in a layer, where the gaps are (a missing body or wing), and whether layers lie on plain background. Writes a picture next to the figure with the gaps in red.", _on_check_coverage, "Search")
	box.add_child(_coverage_btn)
	_watch = CheckBox.new()
	_watch.text = "Update by itself when the PSD is saved"
	_watch.tooltip_text = "Update the figure when the painting program saves the PSD (unsaved changes are kept; the update merges into them)"
	_watch.button_pressed = true
	_watch.visible = false
	_advanced_nodes.append(_watch)
	box.add_child(_watch)
	var next := _button("Next: rig the figure", "Go to step 2", func() -> void: _nav.select("rig"), "Forward")
	_next_btns.append(next)
	box.add_child(next)
	return _scroll_page("Layers", box)


func _make_rig_page() -> Control:
	var box := _page_box()
	box.add_child(_wrapped("Rigging gives the layers sliders: head turn and nod, blink, looking around, mouth, breathing, hair sway. The presets find the layers by their names."))
	box.add_child(_button("Add rig from layer names", "Adds all presets. One undo step undoes all of it.", func() -> void: _on_rig_item(RigItem.PRESETS), "Add"))
	box.add_child(_button("Check deformation", "Poses the figure into its extreme poses and motions and measures every layer (folded or stretched triangles)", func() -> void: _on_rig_item(RigItem.CHECK), "Search"))
	box.add_child(_wrapped("Then shape what the sliders do in Key shapes, and add springs in Physics."))
	_rig_menu = MenuButton.new()
	_rig_menu.text = "Deformers, masks, single presets"
	_rig_menu.tooltip_text = "Lattices, curves and groups around the selected layer, and starting rigs made from layer names"
	var rig_popup := _rig_menu.get_popup()
	rig_popup.add_item("Lattice 3 x 3 around selection", RigItem.LATTICE_3)
	rig_popup.add_item("Lattice 5 x 5 around selection", RigItem.LATTICE_5)
	rig_popup.add_item("Curve, horizontal, around selection", RigItem.CURVE_H)
	rig_popup.add_item("Curve, vertical, around selection", RigItem.CURVE_V)
	rig_popup.add_item("Group selection", RigItem.GROUP)
	rig_popup.add_item("Remove selected lattice, curve or group", RigItem.REMOVE)
	rig_popup.add_separator()
	rig_popup.add_item("Hide selected layer behind other layers...", RigItem.OCCLUDE)
	rig_popup.add_item("Remove occlusion of selected layer", RigItem.UNOCCLUDE)
	rig_popup.add_check_item("Selected layer only masks and occludes (not drawn)", RigItem.MASK_ONLY)
	rig_popup.add_separator()
	rig_popup.add_item("Check deformation...", RigItem.CHECK)
	rig_popup.add_separator()
	rig_popup.add_item("Add all presets from layer names", RigItem.PRESETS)
	for i in PuppeteerPresets.KINDS.size():
		rig_popup.add_item("Preset: " + String(PuppeteerPresets.TITLES[PuppeteerPresets.KINDS[i]]), RigItem.PRESET_FIRST + i)
	rig_popup.id_pressed.connect(_on_rig_item)
	rig_popup.about_to_popup.connect(func() -> void:
		var n := document.find_node(view.selected) if document != null else {}
		rig_popup.set_item_checked(rig_popup.get_item_index(RigItem.MASK_ONLY), bool(n.get("mask_only", false))))
	_rig_menu.visible = false
	_advanced_nodes.append(_rig_menu)
	box.add_child(_rig_menu)
	var next_motion := _button("Next: motions", "Go to step 3", func() -> void: _nav.select("motion"), "Forward")
	_next_btns.append(next_motion)
	box.add_child(next_motion)
	return _scroll_page("Rig", box)


## The "Play" box at the top of the Test step: life that runs at once, and a spoken sample.
func _make_life_box(box: VBoxContainer) -> void:
	var head := Label.new()
	head.text = "Life"
	head.add_theme_font_size_override("font_size", 15)
	head.add_theme_color_override("font_color", _accent())
	box.add_child(head)
	var texts := {
		"blink": ["Blinks", "The eyes blink every few seconds", true],
		"breath": ["Breathes", "Slow breathing", true],
		"idle": ["Calm idle", "Slow glances and small head gestures", true],
		"mouse": ["Eyes follow the mouse", "The eyes and the head follow the pointer (the calm idle rests meanwhile)", false],
	}
	for key: String in texts:
		var c := CheckBox.new()
		c.text = texts[key][0]
		c.tooltip_text = texts[key][1]
		c.button_pressed = texts[key][2]
		c.toggled.connect(func(_on: bool) -> void: _apply_life())
		_life_checks[key] = c
		box.add_child(c)
	_speak_btn = _button("Speak a sample", "Plays a short made-up sound and moves the mouth with it, as a figure does that speaks in a game", _on_speak, "Play")
	box.add_child(_speak_btn)
	voice_box = PuppeteerVoiceBox.new()
	voice_box.status = _set_status
	voice_box.set_accent(_accent())
	box.add_child(voice_box)


## Starts or stops the life behaviors of the figure on screen: they run only while the Test step is shown, and the figure goes
## back to the slider values when it is left.
func _apply_life() -> void:
	var on := _nav != null and _nav.current_page() == _params_page
	var f := view.figure
	var was := f.preview_life
	f.preview_life = on
	f.auto_blink = on and _life_checks["blink"].button_pressed
	f.auto_breath = on and _life_checks["breath"].button_pressed
	f.calm_idle = on and _life_checks["idle"].button_pressed
	f.look_at_mouse = on and _life_checks["mouse"].button_pressed
	if not on:
		_speaker.stop()
		if was:
			_restore_sliders()


## Puts every parameter of the figure on screen back to its slider.
func _restore_sliders() -> void:
	if document == null:
		return
	for p: Dictionary in document.document.get("parameters", []):
		view.figure.set_parameter(String(p["id"]), float(_values.get(String(p["id"]), p["default"])))


func _on_speak() -> void:
	if document == null:
		return
	_speaker.figure = view.figure
	view.figure.preview_life = true
	if _speaker.is_speaking():
		_speaker.stop()
		_set_status("Sample stopped.")
	else:
		_speaker.speak(make_sample())
		_set_status("Speaking a sample: the mouth follows the loudness of the sound.")


## A made-up sound of about two seconds (a voiced tone in five syllables) for the Test step. Made by code, so nothing is shipped.
static func make_sample() -> AudioStreamWAV:
	var rate := 22050
	var seconds := 2.2
	var count := int(rate * seconds)
	var data := PackedByteArray()
	data.resize(count * 2)
	var syllables := [[0.05, 0.38, 130.0], [0.50, 0.30, 150.0], [0.88, 0.45, 120.0], [1.45, 0.25, 160.0], [1.80, 0.38, 125.0]]
	for i in count:
		var t := float(i) / rate
		var v := 0.0
		for s: Array in syllables:
			var u := (t - float(s[0])) / float(s[1])
			if u >= 0.0 and u < 1.0:
				var env := sin(u * PI)
				env *= env
				var f := float(s[2]) * (1.0 + 0.15 * u)
				v += env * (sin(TAU * f * t) + 0.5 * sin(TAU * 2.0 * f * t) + 0.25 * sin(TAU * 3.0 * f * t)) * 0.45
		data.encode_s16(i * 2, int(clampf(v, -1.0, 1.0) * 30000.0))
	var wav := AudioStreamWAV.new()
	wav.format = AudioStreamWAV.FORMAT_16_BITS
	wav.mix_rate = rate
	wav.stereo = false
	wav.data = data
	return wav


## Which side panels the layout shows: the layer list in the Layers and Rig steps (when it is not switched off), the timeline
## below the figure on the Motions page.
func _update_layout() -> void:
	var step := _nav.current_step() if _nav != null else ""
	var has := document != null
	var list_step := has and (step == "layers" or step == "rig")
	_list_btn.visible = list_step
	_tree_box.visible = list_step and _list_btn.button_pressed
	_side.visible = has # the start screen gets the whole width
	motion_panel.timeline_active = _nav.current_page() == motion_panel.get_parent()


func _on_page_selected(_page: Control) -> void:
	_update_layout()
	_apply_life()


func _on_maximise() -> void:
	if Engine.is_editor_hint() and EditorInterface != null:
		EditorInterface.set_distraction_free_mode(_max_btn.button_pressed)


# ---------------------------------------------------------------------------------------------------------------
# Opening, saving

## Opens a figure in the window. Returns false (and says why in the status line) if it cannot be read.
func open_figure(path: String) -> bool:
	if path.get_extension().to_lower() == "iki":
		return open_iki(path)
	var errors := []
	var doc := PuppeteerDocument.load_file(path, errors)
	if doc == null:
		_set_status("Cannot open %s: %s" % [path, "; ".join(PackedStringArray(errors))])
		return false
	set_document(doc)
	_set_status("Opened %s" % path)
	return true


## Reads an ".iki" model of the Iki project into a new figure (saved as a ".puppet" next to it when you press Save) and shows
## what could not be carried over.
func open_iki(path: String) -> bool:
	var result := PuppeteerDocument.from_iki(path)
	var report: Dictionary = result["report"]
	if result["document"] == null:
		_set_status("Cannot open %s: %s" % [path, report.get("error", "")])
		_show_text(PuppeteerIkiImport.describe(report))
		return false
	set_document(result["document"])
	var carried := (report["skipped"] as Array).size() + (report["approximated"] as Array).size()
	_set_status("Imported %s. Save writes %s.%s" % [path.get_file(), document.path.get_file(), " Some things were not carried over, see the report." if carried > 0 else ""])
	if carried > 0 or not (report["warnings"] as Array).is_empty():
		_show_text(PuppeteerIkiImport.describe(report))
	return true


func set_document(doc: PuppeteerDocument) -> void:
	if document != null:
		document.changed.disconnect(_on_document_changed)
		document.saved.disconnect(_refresh_buttons)
	motion_panel.stop_preview()
	document = doc
	document.changed.connect(_on_document_changed)
	document.saved.connect(_refresh_buttons)
	view.document = document
	keys.document = document
	for panel in _timed_panels():
		panel.document = document
	_values.clear()
	_param_sig = 0
	_tree_sig = 0
	_rebuild_all()
	view.frame_figure()
	_psd_applied = _psd_time()
	_psd_candidate = Vector2i.ZERO
	_psd_pending = false
	_banner.visible = false


func _show_open() -> void:
	if _open_dialog == null:
		_open_dialog = FileDialog.new()
		_open_dialog.access = FileDialog.ACCESS_RESOURCES
		_open_dialog.file_mode = FileDialog.FILE_MODE_OPEN_FILE
		_open_dialog.title = "Open a figure"
		_open_dialog.add_filter("*.puppet, *.iki ; Figures (Puppeteer and Iki)")
		_open_dialog.file_selected.connect(open_figure)
		add_child(_open_dialog)
	_open_dialog.popup_centered_ratio(0.6)


func _show_new_psd() -> void:
	if _psd_dialog == null:
		_psd_dialog = FileDialog.new()
		_psd_dialog.access = FileDialog.ACCESS_RESOURCES
		_psd_dialog.file_mode = FileDialog.FILE_MODE_OPEN_FILE
		_psd_dialog.title = "Choose the layered PSD"
		_psd_dialog.add_filter("*.psd ; Photoshop files")
		_psd_dialog.file_selected.connect(new_from_psd)
		add_child(_psd_dialog)
	_psd_dialog.popup_centered_ratio(0.6)


## Makes a figure from the layers of a PSD (saved as a ".puppet" next to it) and opens it.
func new_from_psd(path: String) -> bool:
	var target := path.get_basename() + ".puppet"
	var report := PuppeteerRigBuilder.import_psd(path, target)
	if not bool(report.get("ok", false)):
		_set_status("Cannot make a figure from %s: %s" % [path.get_file(), report.get("error", "")])
		_show_text(_Tools.describe_report(report))
		return false
	if Engine.is_editor_hint() and target.begins_with("res://"):
		EditorInterface.get_resource_filesystem().scan()
	return open_figure(target)


func _show_save_iki() -> void:
	if document == null:
		_set_status("Open a figure first.")
		return
	if _iki_dialog == null:
		_iki_dialog = FileDialog.new()
		_iki_dialog.access = FileDialog.ACCESS_FILESYSTEM
		_iki_dialog.file_mode = FileDialog.FILE_MODE_SAVE_FILE
		_iki_dialog.title = "Save a copy as .iki"
		_iki_dialog.add_filter("*.iki ; Iki models")
		_iki_dialog.file_selected.connect(func(p: String) -> void: save_iki(p))
		add_child(_iki_dialog)
	if document.path != "":
		_iki_dialog.current_path = ProjectSettings.globalize_path(document.path.get_basename() + ".iki") if document.path.begins_with("res://") else document.path.get_basename() + ".iki"
	_iki_dialog.popup_centered_ratio(0.6)


## Saves a copy of the open figure as an ".iki" model and shows what it could not carry over. The figure itself is not changed.
func save_iki(path: String) -> bool:
	if document == null:
		return false
	var result := PuppeteerIkiExport.export_file(document, path)
	var report: Dictionary = result["report"]
	if not result["ok"]:
		_set_status("Could not save %s: %s" % [path.get_file(), result["error"]])
		_show_text(PuppeteerIkiExport.describe(report))
		return false
	var carried := (report["skipped"] as Array).size() + (report["approximated"] as Array).size()
	_set_status("Saved %s.%s" % [path.get_file(), " Some things were not carried over, see the report." if carried > 0 else ""])
	if carried > 0:
		_show_text(PuppeteerIkiExport.describe(report))
	return true


func _on_save() -> void:
	if document == null:
		return
	if document.never_saved and FileAccess.file_exists(document.path):
		if _replace_dialog == null:
			_replace_dialog = ConfirmationDialog.new()
			_replace_dialog.confirmed.connect(_save_now)
			add_child(_replace_dialog)
		_replace_dialog.dialog_text = "%s exists. Replace it with the imported figure?" % document.path.get_file()
		_replace_dialog.popup_centered()
		return
	_save_now()


func _save_now() -> void:
	var err := document.save()
	_set_status("Saved %s" % document.path if err == OK else "Cannot save: error %d" % err)
	if err == OK:
		var fs := EditorInterface.get_resource_filesystem() if Engine.is_editor_hint() and document.path.begins_with("res://") else null
		if fs != null:
			fs.scan()


func _on_undo() -> void:
	if document != null:
		document.undo()


func _on_redo() -> void:
	if document != null:
		document.redo()


# ---------------------------------------------------------------------------------------------------------------
# Showing the document

func _on_document_changed(what: String) -> void:
	# Dragging a point only changes the values of a key shape: update the figure in place (a rebuild of a figure with hundreds
	# of meshes costs more than a frame). If anything else changed with it, the figure says no and is rebuilt.
	if what == "bindings" and document != null and view.figure.apply_binding_values(document.document.get("bindings", [])):
		_refresh_buttons()
		view.queue_redraw()
		return
	_rebuild_all()


func _rebuild_all() -> void:
	_building = true
	_rebuild_figure()
	var tree_sig := str(_tree_signature()).hash()
	if tree_sig != _tree_sig:
		_tree_sig = tree_sig
		_rebuild_tree()
	var param_sig := str(document.document.get("parameters", [])).hash() if document != null else 0
	if param_sig != _param_sig:
		_param_sig = param_sig
		_rebuild_sliders()
	_building = false
	keys.refresh()
	for panel in _timed_panels():
		panel.refresh()
	_refresh_buttons()


## What the tree shows (so that moving a vertex does not rebuild the tree and the sliders).
func _tree_signature() -> Array:
	var out := []
	if document != null:
		for n: Dictionary in document.document.get("nodes", []):
			out.append([n["id"], n.get("name", ""), n.get("parent", ""), n.get("draw_order", 0), n.get("hidden", false)])
	return out


## The springs rest while the Key shapes tab is open: a point on a spring (a leaf) would keep swinging away from the mouse.
func _update_physics_pause() -> void:
	view.figure.physics_enabled = _tabs.get_current_tab_control() != keys


func _rebuild_figure() -> void:
	view.figure.data = document.make_figure_data() if document != null else null
	_update_physics_pause()
	if document == null:
		return
	for id: String in _values:
		if not document.find_parameter(id).is_empty():
			view.figure.set_parameter(id, _values[id])
	view.queue_redraw()


func _rebuild_tree() -> void:
	var keep := view.selected
	_tree.clear()
	_items.clear()
	if document == null:
		return
	var root := _tree.create_item()
	_add_children(root, "")
	if keep != "" and _items.has(keep):
		(_items[keep] as TreeItem).select(0)
	else:
		view.set_selected("")


## The children of [param parent_id] as the tree shows them: the groups and lattices made by presets are folded away (their
## children take their place) unless "Show rig groups" is on.
func _shown_children(parent_id: String) -> Array:
	var out := []
	for n: Dictionary in document.children_of(parent_id):
		var folded := false
		if not _groups_check.button_pressed:
			if String(n.get("preset", "")) != "":
				folded = true
			elif String(n["type"]) == "part" and document.children_of(String(n["id"])).size() == 1:
				folded = true # a group around one layer ("Mouth group > Mouth") only adds a level
		if folded:
			out.append_array(_shown_children(String(n["id"])))
		else:
			out.append(n)
	return out


func _add_children(parent_item: TreeItem, parent_id: String) -> void:
	var nodes := _shown_children(parent_id)
	nodes.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return int(a.get("draw_order", 0)) > int(b.get("draw_order", 0)))
	for n: Dictionary in nodes:
		var item := _tree.create_item(parent_item)
		var label := String(n.get("name", n["id"]))
		if _advanced and label != String(n["id"]):
			label += "  (%s)" % n["id"]
		item.set_text(0, label)
		item.set_metadata(0, n["id"])
		item.set_tooltip_text(0, "%s (%s)" % [n["id"], n["type"]])
		item.set_cell_mode(1, TreeItem.CELL_MODE_CHECK)
		item.set_checked(1, not bool(n.get("hidden", false)))
		item.set_editable(1, true)
		item.set_tooltip_text(1, "Visible")
		if bool(n.get("hidden", false)):
			item.set_custom_color(0, Color(1, 1, 1, 0.45))
		_items[n["id"]] = item
		_add_children(item, n["id"])


func _rebuild_sliders() -> void:
	for c in _params_box.get_children():
		c.queue_free()
	_sliders.clear()
	if document == null:
		return
	var groups := {}
	var order: Array = []
	for p: Dictionary in document.document.get("parameters", []):
		var g := String(p.get("group", ""))
		if not groups.has(g):
			groups[g] = []
			order.append(g)
		groups[g].append(p)
	for g: String in order:
		var head := Label.new()
		head.text = g if g != "" else "Parameters"
		head.add_theme_color_override("font_color", Color(1.0, 0.78, 0.3))
		_params_box.add_child(head)
		for p: Dictionary in groups[g]:
			_params_box.add_child(_slider_row(p))


func _slider_row(p: Dictionary) -> Control:
	var id := String(p["id"])
	var row := HBoxContainer.new()
	var label := Label.new()
	label.text = String(p.get("name", id))
	label.custom_minimum_size = Vector2(110, 0)
	label.tooltip_text = id
	row.add_child(label)
	var slider := HSlider.new()
	slider.min_value = float(p["min"])
	slider.max_value = float(p["max"])
	slider.step = (float(p["max"]) - float(p["min"])) / 200.0
	slider.value = float(_values.get(id, p["default"]))
	slider.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	slider.tooltip_text = "%s: %s to %s, default %s. Double-click the name to reset." % [id, p["min"], p["max"], p["default"]]
	var value_label := Label.new()
	value_label.custom_minimum_size = Vector2(48, 0)
	value_label.text = "%.2f" % slider.value
	slider.value_changed.connect(func(v: float) -> void:
		value_label.text = "%.2f" % v
		if _building:
			return
		_values[id] = v
		view.figure.set_parameter(id, v)
		keys.refresh())
	row.add_child(slider)
	row.add_child(value_label)
	label.mouse_filter = Control.MOUSE_FILTER_STOP
	label.gui_input.connect(func(e: InputEvent) -> void:
		if e is InputEventMouseButton and e.double_click and e.button_index == MOUSE_BUTTON_LEFT:
			slider.value = float(p["default"]))
	_sliders[id] = slider
	return row


func _slider_values_of(ids: Array) -> Array:
	var out := []
	for id in ids:
		out.append(float(_values.get(String(id), float(document.find_parameter(String(id)).get("default", 0.0)))))
	return out


func _set_slider(id: String, value: float) -> void:
	if _sliders.has(id):
		(_sliders[id] as HSlider).value = value


func _on_tree_selected() -> void:
	if _building:
		return
	var item := _tree.get_selected()
	view.set_selected(String(item.get_metadata(0)) if item != null else "")
	keys.set_node(view.selected)


func _on_tree_edited() -> void:
	if _building:
		return
	var item := _tree.get_edited()
	if item != null and document != null:
		document.set_node_hidden(String(item.get_metadata(0)), not item.is_checked(1))


## Poses the figure into its stress poses and motions and measures every mesh (flipped, stretched and jittering triangles).
## Returns the report of [method PuppeteerRigCheck.check_data]. The figure on screen is not touched.
func check_deformation(options := {}) -> Dictionary:
	return PuppeteerRigCheck.check_data(document.make_figure_data(), self, options)


## The menu "Rig": works on the node selected in the tree (a layer, group, lattice or curve).
func _on_rig_item(item_id: int) -> void:
	if document == null:
		return
	var sel := view.selected
	if item_id == RigItem.CHECK:
		var report := check_deformation()
		_set_status("Deformation check: %d errors, %d warnings." % [report["errors"], report["warnings"]])
		_show_text(PuppeteerRigCheck.describe(report))
		return
	if item_id == RigItem.PRESETS or item_id >= RigItem.PRESET_FIRST:
		var kinds: Array = [] if item_id == RigItem.PRESETS else [PuppeteerPresets.KINDS[item_id - RigItem.PRESET_FIRST]]
		var report := document.apply_presets(kinds)
		_set_status("Presets: %d added. Undo is available." % (report["applied"] as Array).size())
		_show_text(PuppeteerPresets.describe(report))
		return
	if sel == "":
		_set_status("Select a layer in the list first.")
		return
	if item_id == RigItem.OCCLUDE or item_id == RigItem.UNOCCLUDE or item_id == RigItem.MASK_ONLY:
		_on_occlusion_item(item_id, sel)
		return
	var made := ""
	match item_id:
		RigItem.LATTICE_3: made = document.add_lattice([sel], 3, 3)
		RigItem.LATTICE_5: made = document.add_lattice([sel], 5, 5)
		RigItem.CURVE_H: made = document.add_curve([sel], 5, false)
		RigItem.CURVE_V: made = document.add_curve([sel], 5, true)
		RigItem.GROUP:
			var box := PuppeteerDeformers.bounds_of(document.document, [sel])
			made = document.add_group([sel], "Group", box.get_center())
		RigItem.REMOVE:
			var node := document.find_node(sel)
			if not node.is_empty() and node["type"] != "mesh" and document.remove_deformer(sel):
				_set_status("Removed %s; its layers stay where they are." % sel)
			else:
				_set_status("Select a lattice, curve or group to remove.")
			return
	if made == "":
		_set_status("That did not work: the layer needs to be in the figure and have a size.")
		return
	_on_view_picked(made)
	_nav.show_page(keys)
	_set_status("Added %s. Pick a slider in Key shapes and move its points to shape it." % made)


## Occlusion and mask-only layers (menu "Rig"): a layer hidden where others cover it, e.g. a pout under the face when the mouth opens.
func _on_occlusion_item(item_id: int, sel: String) -> void:
	var node := document.find_node(sel)
	if node.is_empty() or node["type"] != "mesh":
		_set_status("Select a picture layer (not a lattice, curve or group) in the list first.")
		return
	match item_id:
		RigItem.OCCLUDE:
			if not (node.get("masks", []) as Array).is_empty():
				_set_status("%s is masked; a layer cannot be masked and occluded." % sel)
				return
			var layers := []
			for oid: String in PuppeteerOcclusionTools.candidates(document.document, sel):
				layers.append([oid, String(document.find_node(oid).get("name", ""))])
			if layers.is_empty():
				_set_status("There is no other layer that could hide %s." % sel)
				return
			if _occlusion_dialog == null:
				_occlusion_dialog = PuppeteerOcclusionDialog.new()
				_occlusion_dialog.chosen.connect(_on_occlusion_chosen)
				add_child(_occlusion_dialog)
			var now := PuppeteerOcclusionTools.state_of(document.document, sel)
			_occlusion_dialog.setup(sel, layers, now["by"], now["amount"])
			_occlusion_layer = sel
			if DisplayServer.get_name() == "headless":
				_occlusion_dialog.show()
			else:
				_occlusion_dialog.popup_centered(Vector2i(440, 470))
		RigItem.UNOCCLUDE:
			if document.set_occlusion(sel, []):
				_set_status("Removed the occlusion of %s." % sel)
			else:
				_set_status("%s is not hidden behind other layers." % sel)
		RigItem.MASK_ONLY:
			var make := not bool(node.get("mask_only", false))
			if document.set_mask_only(sel, make):
				_set_status("%s %s." % [sel, "is not drawn any more but still masks and occludes" if make else "is drawn again"])


func _on_occlusion_chosen(ids: Array, amount: float) -> void:
	if document == null or _occlusion_layer == "":
		return
	if document.set_occlusion(_occlusion_layer, ids, amount):
		_set_status("%s is hidden where %s cover it. Undo is available." % [_occlusion_layer, ", ".join(PackedStringArray(ids))] if not ids.is_empty() else "Removed the occlusion of %s." % _occlusion_layer)
	else:
		_set_status("Nothing changed.")


func _on_view_picked(id: String) -> void:
	if id != "" and _items.has(id):
		_building = true
		(_items[id] as TreeItem).select(0)
		_building = false
	view.set_selected(id)
	keys.set_node(id)


func _refresh_buttons() -> void:
	var has := document != null
	_save_btn.disabled = not has or not document.is_dirty()
	_undo_btn.disabled = not has or not document.can_undo()
	_redo_btn.disabled = not has or not document.can_redo()
	_psd_btn.disabled = not has or document.get_psd_path() == ""
	_coverage_btn.disabled = _psd_btn.disabled
	if _start != null:
		_start.visible = not has
		_update_layout()
	if _layers_info != null:
		_layers_info.text = _layers_summary()
		_layers_hint.visible = has
		var psd := document.get_psd_path() if has else ""
		_psd_btn.text = "Update from %s" % psd.get_file() if psd != "" else "Update from the source"
		for b in _next_btns:
			b.disabled = not has
		_speak_btn.disabled = not has
		voice_box.set_enabled(has)
	_undo_btn.tooltip_text = "Undo: %s" % document.get_undo_name() if has and document.can_undo() else "Nothing to undo"
	_save_btn.text = "Save*" if has and document.is_dirty() else "Save"


func _layers_summary() -> String:
	if document == null:
		return "No figure is open. Open one, or make one from a PSD, to see its layers here."
	var layers := 0
	for n: Dictionary in document.document.get("nodes", []):
		if String(n["type"]) == "mesh":
			layers += 1
	var psd := document.get_psd_path()
	return "%d layers. %s" % [layers, ("Made from %s." % psd.get_file()) if psd != "" else "Not made from a PSD or layers.json, so there is nothing to update."]


func _set_status(text: String) -> void:
	_status.text = text
	_status.tooltip_text = text


# ---------------------------------------------------------------------------------------------------------------
# PSD

func _psd_time() -> int:
	if document == null or document.get_psd_path() == "":
		return 0
	return FileAccess.get_modified_time(document.get_psd_path())


func _on_update_psd() -> void:
	if document == null:
		return
	_banner.visible = false
	_psd_pending = false
	var report := document.update_from_psd()
	_psd_applied = _psd_time()
	_psd_candidate = Vector2i.ZERO
	_show_report(report)


## The coverage check of the Layers step: uses the "picture" of the layers.json, otherwise asks for the picture the layers were cut from.
func _on_check_coverage() -> void:
	if document == null:
		return
	var source := document.get_psd_path()
	if source == "" or not FileAccess.file_exists(source):
		_show_text("This figure has no PSD or layers.json to compare: the check needs the layers and the picture they were cut from.")
		return
	var picture := ""
	if source.get_extension().to_lower() == "json":
		picture = String(PuppeteerRigBuilder.read_layers(source).get("picture", ""))
	if picture != "" and FileAccess.file_exists(picture):
		check_coverage(picture)
		return
	if _coverage_dialog == null:
		_coverage_dialog = FileDialog.new()
		_coverage_dialog.access = FileDialog.ACCESS_FILESYSTEM
		_coverage_dialog.file_mode = FileDialog.FILE_MODE_OPEN_FILE
		_coverage_dialog.title = "Choose the picture the layers were cut from"
		_coverage_dialog.add_filter("*.png, *.jpg, *.jpeg, *.webp ; Pictures")
		_coverage_dialog.file_selected.connect(check_coverage)
		add_child(_coverage_dialog)
	_coverage_dialog.popup_centered_ratio(0.6)


## Runs the coverage check against [param picture_path], shows the result and writes `<figure>.coverage.png` next to the source.
## Returns the result of [method PuppeteerCoverage.from_files].
func check_coverage(picture_path: String) -> Dictionary:
	if document == null:
		return {"ok": false, "error": "No figure is open."}
	var source := document.get_psd_path()
	var result := PuppeteerCoverage.from_files(source, picture_path)
	var lines := PackedStringArray([PuppeteerCoverage.describe(result)])
	for note in PuppeteerCoverage.notes(result):
		lines.append("")
		lines.append(note)
	if result.get("ok", false):
		var out := source.get_base_dir().path_join(source.get_file().get_basename() + ".coverage.png")
		if (result["overlay"] as Image).save_png(out) == OK:
			lines.append("")
			lines.append("A picture of it is saved as %s (the character that is in no layer is red, layers on plain background are blue)." % out)
		_set_status("Coverage: %d %% of the character is in a layer." % roundi(float(result["covered"]) * 100.0))
	_show_text("\n".join(lines))
	return result


func _show_text(text: String) -> void:
	if _report_dialog == null:
		_report_dialog = AcceptDialog.new()
		_report_dialog.title = "Puppeteer"
		add_child(_report_dialog)
	_report_dialog.dialog_text = text
	_report_dialog.popup_centered(Vector2i(640, 420))


func _show_report(report: Dictionary) -> void:
	var text: String = _Tools.describe_report(_with_target(report))
	if report.get("ok", false):
		_set_status("Updated from the PSD: %d new, %d gone, %d resized. Undo is available." % [(report["added"] as Array).size(), (report["removed"] as Array).size(), (report["resized"] as Array).size()])
		if (report["added"] as Array).is_empty() and (report["removed"] as Array).is_empty() and (report["resized"] as Array).is_empty() and (report["moved"] as Array).is_empty() and (report["warnings"] as PackedStringArray).is_empty():
			return # nothing to tell: pictures and positions were refreshed
	else:
		_set_status("PSD update failed: %s" % report.get("error", ""))
	if _report_dialog == null:
		_report_dialog = AcceptDialog.new()
		_report_dialog.title = "Puppeteer"
		add_child(_report_dialog)
	_report_dialog.dialog_text = text
	_report_dialog.popup_centered(Vector2i(560, 360))


func _with_target(report: Dictionary) -> Dictionary:
	var r := report.duplicate()
	r["target"] = document.path if document != null and document.path != "" else "the figure"
	return r


## Called every second. A PSD counts as changed when its time differs from the one the figure is up to date with; it is
## read only when time and size were the same on two checks in a row (the painting program has finished writing) and the
## file can be read completely.
func _poll_psd() -> void:
	if document == null or not _watch.button_pressed or _psd_pending:
		return
	var psd_path := document.get_psd_path()
	if psd_path == "" or not FileAccess.file_exists(psd_path):
		return
	var t := FileAccess.get_modified_time(psd_path)
	if t == _psd_applied:
		_psd_candidate = Vector2i.ZERO
		_psd_unreadable = 0
		return
	var f := FileAccess.open(psd_path, FileAccess.READ)
	if f == null:
		return
	var seen := Vector2i(t, f.get_length())
	f.close()
	if seen != _psd_candidate:
		_psd_candidate = seen
		return
	if PuppeteerPsd.read(FileAccess.get_file_as_bytes(psd_path), true)["error"] != "":
		_psd_unreadable += 1
		if _psd_unreadable == PSD_RETRIES:
			_set_status("The PSD cannot be read yet; still waiting for the painting program.")
		return
	_psd_unreadable = 0
	if document.is_dirty():
		_psd_pending = true
		_banner_label.text = "The PSD was saved. The figure has unsaved changes; updating merges the PSD into them and can be undone."
		_banner.visible = true
		return
	_on_update_psd()
