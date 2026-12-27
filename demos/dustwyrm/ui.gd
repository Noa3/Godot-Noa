extends CanvasLayer
## All 2D: HUD, menu, game over, touch controls. Built from code so the project
## stays a handful of text files.

const I18n = preload("res://i18n.gd")
const Worm = preload("res://worm.gd")

signal play_pressed(player_name: String)
signal again_pressed
signal menu_pressed
signal setting_changed
signal dive_requested

const GOLD := Color(1.0, 0.8, 0.36)
const GOLD_DIM := Color(1.0, 0.77, 0.27, 0.55)
const INK := Color(0.93, 0.91, 0.87)
const PANEL := Color(0.1, 0.1, 0.11, 0.74)

var root: Control
var theme_: Theme
var hud: Control
var menu: Control
var over: Control
var touch_mode := false

# input state exposed to main
var stick_x := 0.0
var surge_held := false
var drift_held := false
var stick_active := false

var _stick_id := -99
var _stick_origin := Vector2.ZERO
var _stick_pos := Vector2.ZERO
var _roles := {}

# hud nodes
var lbl_len: Label
var lbl_score: Label
var energy_bar: ProgressBar
var board_rows: Array[Label] = []
var board_title: Label
var feed_box: VBoxContainer
var center_msg: Label
var minimap: Control
var btn_surge: Control
var btn_dive: Control
var btn_drift: Control
var stick_draw: Control
var vignette: ColorRect
var speed_lines: ColorRect
var score_panel: Control
var board_panel: Control

# menu nodes
var name_edit: LineEdit
var menu_title: Label
var menu_tag: Label
var menu_goal: Label
var menu_how: Label
var menu_how_title: Label
var play_btn: Button
var lang_btn: Button
var qual_btn: Button
var snd_btn: Button
var best_lbl: Label
var fan_lbl: Label
var name_lbl: Label
var menu_panel: Control

# game over nodes
var over_title: Label
var over_stats: Label
var over_best: Label
var again_btn: Button
var menu_btn: Button

var quality := 0
var sound_on := true
var best_score := 0
var _feed: Array = []
var _msg_t := 0.0
var _last_board := ""
var _shake := 0.0
var lbl_dbg: Label
var debug_on := false


func _ready() -> void:
	layer = 10
	touch_mode = DisplayServer.is_touchscreen_available()
	_make_theme()
	root = Control.new()
	root.set_anchors_preset(Control.PRESET_FULL_RECT)
	root.mouse_filter = Control.MOUSE_FILTER_IGNORE
	root.theme = theme_
	add_child(root)
	_build_fx()
	_build_hud()
	_build_menu()
	_build_over()
	show_menu()


func _make_theme() -> void:
	theme_ = Theme.new()
	theme_.default_font_size = 20
	var sb := StyleBoxFlat.new()
	sb.bg_color = Color(0.17, 0.17, 0.18, 0.92)
	sb.set_border_width_all(2)
	sb.border_color = GOLD_DIM
	sb.set_corner_radius_all(10)
	sb.content_margin_left = 22
	sb.content_margin_right = 22
	sb.content_margin_top = 10
	sb.content_margin_bottom = 10
	var sbh := sb.duplicate() as StyleBoxFlat
	sbh.bg_color = Color(0.24, 0.23, 0.2, 0.96)
	sbh.border_color = GOLD
	var sbp := sb.duplicate() as StyleBoxFlat
	sbp.bg_color = GOLD
	theme_.set_stylebox("normal", "Button", sb)
	theme_.set_stylebox("hover", "Button", sbh)
	theme_.set_stylebox("pressed", "Button", sbp)
	theme_.set_stylebox("focus", "Button", StyleBoxEmpty.new())
	theme_.set_color("font_color", "Button", INK)
	theme_.set_color("font_hover_color", "Button", Color(1, 0.92, 0.7))
	theme_.set_color("font_pressed_color", "Button", Color(0.12, 0.1, 0.06))
	var le := sb.duplicate() as StyleBoxFlat
	le.bg_color = Color(0.07, 0.07, 0.08, 0.85)
	theme_.set_stylebox("normal", "LineEdit", le)
	theme_.set_stylebox("focus", "LineEdit", sbh)
	theme_.set_color("font_color", "LineEdit", INK)
	theme_.set_color("caret_color", "LineEdit", GOLD)
	theme_.set_color("font_color", "Label", INK)
	var pb_bg := StyleBoxFlat.new()
	pb_bg.bg_color = Color(0.05, 0.05, 0.06, 0.7)
	pb_bg.set_corner_radius_all(4)
	var pb_fill := StyleBoxFlat.new()
	pb_fill.bg_color = GOLD
	pb_fill.set_corner_radius_all(4)
	theme_.set_stylebox("background", "ProgressBar", pb_bg)
	theme_.set_stylebox("fill", "ProgressBar", pb_fill)


func _panel_style(alpha := 0.74, border := true) -> StyleBoxFlat:
	var s := StyleBoxFlat.new()
	s.bg_color = Color(0.1, 0.1, 0.11, alpha)
	s.set_corner_radius_all(12)
	s.content_margin_left = 14
	s.content_margin_right = 14
	s.content_margin_top = 8
	s.content_margin_bottom = 8
	if border:
		s.set_border_width_all(1)
		s.border_color = GOLD_DIM
	return s


func _label(text: String, size: int, color := INK, outline := 0) -> Label:
	var l := Label.new()
	l.text = text
	l.add_theme_font_size_override("font_size", size)
	l.add_theme_color_override("font_color", color)
	if outline > 0:
		l.add_theme_constant_override("outline_size", outline)
		l.add_theme_color_override("font_outline_color", Color(0.06, 0.05, 0.04, 0.9))
	l.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return l


# --- fx overlay ------------------------------------------------------------

func _build_fx() -> void:
	var sh := Shader.new()
	sh.code = """
shader_type canvas_item;
uniform float strength = 0.55;
uniform float surge = 0.0;
uniform float t = 0.0;
void fragment() {
	vec2 uv = UV - 0.5;
	float r = length(uv * vec2(1.0, 0.85));
	float v = smoothstep(0.35, 0.95, r) * strength;
	vec3 col = vec3(0.12, 0.05, 0.02);
	float a = v;
	// speed streaks while surging
	float ang = atan(uv.y, uv.x);
	float streak = pow(abs(sin(ang * 38.0 + t * 0.5)), 6.0) * smoothstep(0.25, 0.7, r) * surge;
	col = mix(col, vec3(1.0, 0.85, 0.6), streak);
	a = max(a, streak * 0.35);
	COLOR = vec4(col, a);
}
"""
	var mat := ShaderMaterial.new()
	mat.shader = sh
	vignette = ColorRect.new()
	vignette.set_anchors_preset(Control.PRESET_FULL_RECT)
	vignette.mouse_filter = Control.MOUSE_FILTER_IGNORE
	vignette.material = mat
	root.add_child(vignette)


func set_fx(surge: float, t: float) -> void:
	var m := vignette.material as ShaderMaterial
	m.set_shader_parameter("surge", surge)
	m.set_shader_parameter("t", t)


# --- HUD ----------------------------------------------------------------------

class AbilityButton:
	extends Control
	var title := ""
	var key_hint := ""
	var show_hint := true
	var cooldown := 0.0 # 0 ready .. 1 just used
	var held := false
	var big := false
	var ready_color := Color(1.0, 0.8, 0.36)

	func _draw() -> void:
		var c := size * 0.5
		var r := minf(size.x, size.y) * 0.5 - 3.0
		var bg := Color(0.1, 0.1, 0.11, 0.7)
		if held:
			bg = Color(1.0, 0.8, 0.36, 0.5)
		draw_circle(c, r, bg)
		draw_arc(c, r, 0.0, TAU, 48, Color(1, 0.8, 0.36, 0.35), 3.0, true)
		var col := ready_color if cooldown <= 0.001 else Color(0.6, 0.55, 0.45)
		if cooldown > 0.001:
			draw_arc(c, r, -PI * 0.5, -PI * 0.5 + TAU * (1.0 - cooldown), 48, col, 5.0, true)
		else:
			draw_arc(c, r, 0.0, TAU, 48, col, 5.0, true)
		var f := ThemeDB.fallback_font
		var fs := 22 if big else 17
		var tw := f.get_string_size(title, HORIZONTAL_ALIGNMENT_CENTER, -1, fs)
		while tw.x > r * 1.55 and fs > 9:
			fs -= 1
			tw = f.get_string_size(title, HORIZONTAL_ALIGNMENT_CENTER, -1, fs)
		draw_string(f, Vector2(c.x - tw.x * 0.5, c.y + fs * 0.25), title, HORIZONTAL_ALIGNMENT_LEFT, -1, fs, Color(1, 0.95, 0.85))
		if key_hint != "" and show_hint:
			var kw := f.get_string_size(key_hint, HORIZONTAL_ALIGNMENT_CENTER, -1, 13)
			draw_string(f, Vector2(c.x - kw.x * 0.5, c.y + r * 0.62), key_hint, HORIZONTAL_ALIGNMENT_LEFT, -1, 13, Color(1, 0.9, 0.7, 0.7))


class Minimap:
	extends Control
	var worms: Array = []
	var player: Worm
	var arena := 440.0

	func _draw() -> void:
		var c := size * 0.5
		var r := minf(size.x, size.y) * 0.5 - 2.0
		draw_circle(c, r, Color(0.08, 0.08, 0.09, 0.65))
		draw_arc(c, r, 0.0, TAU, 64, Color(1, 0.8, 0.36, 0.6), 2.0, true)
		draw_arc(c, r * 0.5, 0.0, TAU, 48, Color(1, 0.8, 0.36, 0.1), 1.0, true)
		if player == null:
			return
		for w in worms:
			if not w.alive or w == player:
				continue
			var p := Vector2(w.pos.x, w.pos.z) / arena * (r - 4.0)
			draw_circle(c + p, 3.0 + minf(w.length / 150.0, 2.5), Color(w.accent, 0.95))
		var pp := Vector2(player.pos.x, player.pos.z) / arena * (r - 4.0)
		var f := Vector2(cos(player.heading), sin(player.heading))
		var s := Vector2(-f.y, f.x)
		var o := c + pp
		draw_colored_polygon(PackedVector2Array([o + f * 7.0, o - f * 5.0 + s * 4.5, o - f * 5.0 - s * 4.5]), Color(1.0, 0.85, 0.4))


class StickDraw:
	extends Control
	var active := false
	var origin := Vector2.ZERO
	var pos := Vector2.ZERO

	func _draw() -> void:
		if not active:
			return
		draw_circle(origin, 62.0, Color(1, 0.85, 0.5, 0.1))
		draw_arc(origin, 62.0, 0.0, TAU, 48, Color(1, 0.85, 0.5, 0.45), 3.0, true)
		draw_circle(pos, 26.0, Color(1, 0.85, 0.5, 0.5))


func _build_hud() -> void:
	hud = Control.new()
	hud.set_anchors_preset(Control.PRESET_FULL_RECT)
	hud.mouse_filter = Control.MOUSE_FILTER_IGNORE
	root.add_child(hud)

	score_panel = PanelContainer.new()
	score_panel.add_theme_stylebox_override("panel", _panel_style())
	score_panel.position = Vector2(14, 14)
	score_panel.mouse_filter = Control.MOUSE_FILTER_IGNORE
	hud.add_child(score_panel)
	var vb := VBoxContainer.new()
	vb.add_theme_constant_override("separation", 2)
	score_panel.add_child(vb)
	lbl_len = _label("", 26, GOLD, 5)
	lbl_score = _label("", 17, INK, 3)
	vb.add_child(lbl_len)
	vb.add_child(lbl_score)
	energy_bar = ProgressBar.new()
	energy_bar.custom_minimum_size = Vector2(190, 9)
	energy_bar.show_percentage = false
	energy_bar.max_value = 100.0
	energy_bar.mouse_filter = Control.MOUSE_FILTER_IGNORE
	vb.add_child(energy_bar)

	board_panel = PanelContainer.new()
	board_panel.add_theme_stylebox_override("panel", _panel_style())
	board_panel.mouse_filter = Control.MOUSE_FILTER_IGNORE
	hud.add_child(board_panel)
	var bv := VBoxContainer.new()
	bv.add_theme_constant_override("separation", 0)
	board_panel.add_child(bv)
	board_title = _label(I18n.L("worms"), 14, GOLD)
	bv.add_child(board_title)
	for i in 7:
		var l := _label("", 16, INK, 2)
		l.custom_minimum_size = Vector2(190, 0)
		bv.add_child(l)
		board_rows.append(l)

	feed_box = VBoxContainer.new()
	feed_box.mouse_filter = Control.MOUSE_FILTER_IGNORE
	feed_box.add_theme_constant_override("separation", 2)
	hud.add_child(feed_box)

	center_msg = _label("", 30, Color(1, 0.55, 0.3), 8)
	center_msg.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	center_msg.set_anchors_preset(Control.PRESET_CENTER_TOP)
	center_msg.position = Vector2(-300, 110)
	center_msg.size = Vector2(600, 40)
	hud.add_child(center_msg)

	minimap = Minimap.new()
	minimap.custom_minimum_size = Vector2(140, 140)
	minimap.size = Vector2(140, 140)
	minimap.mouse_filter = Control.MOUSE_FILTER_IGNORE
	hud.add_child(minimap)

	btn_surge = AbilityButton.new()
	btn_surge.title = I18n.L("surge")
	btn_surge.key_hint = "Shift"
	btn_surge.big = true
	btn_surge.size = Vector2(118, 118)
	btn_dive = AbilityButton.new()
	btn_dive.title = I18n.L("dive")
	btn_dive.key_hint = "Space"
	btn_dive.size = Vector2(88, 88)
	btn_drift = AbilityButton.new()
	btn_drift.title = I18n.L("drift")
	btn_drift.key_hint = "Q"
	btn_drift.size = Vector2(88, 88)
	for b in [btn_surge, btn_dive, btn_drift]:
		b.mouse_filter = Control.MOUSE_FILTER_IGNORE
		b.show_hint = not touch_mode
		hud.add_child(b)

	stick_draw = StickDraw.new()
	stick_draw.set_anchors_preset(Control.PRESET_FULL_RECT)
	stick_draw.mouse_filter = Control.MOUSE_FILTER_IGNORE
	hud.add_child(stick_draw)
	lbl_dbg = _label("", 14, Color(0.7, 1.0, 0.7), 3)
	lbl_dbg.position = Vector2(220, 14)
	lbl_dbg.visible = false
	root.add_child(lbl_dbg)
	hud.visible = false


func set_debug(text: String) -> void:
	lbl_dbg.visible = debug_on
	if debug_on:
		lbl_dbg.text = text


func _layout() -> void:
	var vs := root.size
	board_panel.position = Vector2(vs.x - board_panel.size.x - 14, 14)
	feed_box.position = Vector2(vs.x - 330, board_panel.position.y + board_panel.size.y + 10)
	feed_box.size = Vector2(316, 10)
	minimap.position = Vector2(14, vs.y - 154)
	btn_surge.position = Vector2(vs.x - 118 - 26, vs.y - 118 - 26)
	btn_dive.position = Vector2(vs.x - 118 - 26 - 88 - 14, vs.y - 88 - 26)
	btn_drift.position = Vector2(vs.x - 118 - 26 - 10, vs.y - 118 - 26 - 88 - 14)
	center_msg.position = Vector2(vs.x * 0.5 - 300, vs.y * 0.18)
	var show_btns := touch_mode or true
	btn_surge.visible = show_btns
	btn_dive.visible = show_btns
	btn_drift.visible = show_btns
	if not touch_mode:
		# keyboard players get small hints instead of big targets
		btn_surge.scale = Vector2(0.8, 0.8)
		btn_dive.scale = Vector2(0.8, 0.8)
		btn_drift.scale = Vector2(0.8, 0.8)


func update_hud(game: Node, player: Worm, dt: float) -> void:
	lbl_len.text = "%s  %d m" % [I18n.L("length"), int(player.length)]
	lbl_score.text = "%s  %d" % [I18n.L("score"), player.score()]
	energy_bar.value = player.energy
	btn_surge.cooldown = 0.0 if player.energy > 20.0 else 1.0 - player.energy / 20.0
	btn_surge.held = player.surging
	btn_dive.cooldown = (player.dive_cd / Worm.DIVE_COOLDOWN) if player.dive_cd > 0.0 else 0.0
	btn_dive.held = player.is_diving()
	btn_drift.held = player.drifting
	btn_surge.queue_redraw()
	btn_dive.queue_redraw()
	btn_drift.queue_redraw()
	var minimap_ := minimap as Minimap
	minimap_.worms = game.worms
	minimap_.player = player
	minimap.queue_redraw()
	# leaderboard (only repaint text when it changed)
	var rank: Array = game.ranking()
	var txt := ""
	for i in board_rows.size():
		var l := board_rows[i]
		if i < rank.size():
			var w: Worm = rank[i]
			var line := "%d  %s  %d" % [i + 1, w.wname if not w.is_player else I18n.L("you"), int(w.length)]
			l.text = line
			l.add_theme_color_override("font_color", GOLD if w.is_player else INK)
			txt += line
		else:
			l.text = ""
	# a feed entry fades after a few seconds
	for i in range(_feed.size() - 1, -1, -1):
		_feed[i].t -= dt
		var lab: Label = _feed[i].l
		lab.modulate.a = clampf(_feed[i].t, 0.0, 1.0)
		if _feed[i].t <= 0.0:
			lab.queue_free()
			_feed.remove_at(i)
	if _msg_t > 0.0:
		_msg_t -= dt
		center_msg.modulate.a = clampf(_msg_t * 2.0, 0.0, 1.0)
	else:
		center_msg.text = ""
	_layout()


func feed(text: String, mine := false) -> void:
	var l := _label(text, 16, GOLD if mine else INK, 4)
	l.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	feed_box.add_child(l)
	_feed.append({"l": l, "t": 6.0})
	while _feed.size() > 4:
		_feed[0].l.queue_free()
		_feed.pop_front()


func message(text: String, secs := 2.0) -> void:
	center_msg.text = text
	_msg_t = secs
	center_msg.modulate.a = 1.0


# --- menu ---------------------------------------------------------------------

func _build_menu() -> void:
	menu = Control.new()
	menu.set_anchors_preset(Control.PRESET_FULL_RECT)
	menu.mouse_filter = Control.MOUSE_FILTER_PASS
	root.add_child(menu)
	var dim := ColorRect.new()
	dim.set_anchors_preset(Control.PRESET_FULL_RECT)
	dim.color = Color(0.05, 0.04, 0.04, 0.28)
	dim.mouse_filter = Control.MOUSE_FILTER_IGNORE
	menu.add_child(dim)

	var center := CenterContainer.new()
	center.set_anchors_preset(Control.PRESET_FULL_RECT)
	center.mouse_filter = Control.MOUSE_FILTER_IGNORE
	menu.add_child(center)
	var panel := PanelContainer.new()
	panel.add_theme_stylebox_override("panel", _panel_style(0.8))
	panel.custom_minimum_size = Vector2(560, 0)
	center.add_child(panel)
	menu_panel = panel
	var vb := VBoxContainer.new()
	vb.add_theme_constant_override("separation", 12)
	panel.add_child(vb)
	menu_title = _label(I18n.L("title"), 74, GOLD, 12)
	menu_title.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	menu_title.add_theme_color_override("font_outline_color", Color(0.25, 0.12, 0.04, 0.95))
	vb.add_child(menu_title)
	menu_tag = _label(I18n.L("tagline"), 22, INK, 3)
	menu_tag.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	vb.add_child(menu_tag)
	var sep := HSeparator.new()
	vb.add_child(sep)
	name_lbl = _label(I18n.L("name"), 15, GOLD)
	vb.add_child(name_lbl)
	name_edit = LineEdit.new()
	name_edit.max_length = 14
	name_edit.text = ""
	name_edit.placeholder_text = "Rider"
	name_edit.add_theme_font_size_override("font_size", 24)
	vb.add_child(name_edit)
	play_btn = Button.new()
	play_btn.text = I18n.L("play")
	play_btn.add_theme_font_size_override("font_size", 34)
	play_btn.custom_minimum_size = Vector2(0, 66)
	vb.add_child(play_btn)
	play_btn.pressed.connect(func() -> void: play_pressed.emit(name_edit.text.strip_edges()))
	menu_goal = _label(I18n.L("goal"), 16, Color(0.85, 0.82, 0.76))
	menu_goal.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	vb.add_child(menu_goal)
	menu_how_title = _label(I18n.L("how_title"), 14, GOLD)
	vb.add_child(menu_how_title)
	menu_how = _label("", 16, INK)
	menu_how.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	vb.add_child(menu_how)
	var row := HBoxContainer.new()
	row.add_theme_constant_override("separation", 8)
	vb.add_child(row)
	lang_btn = Button.new()
	qual_btn = Button.new()
	snd_btn = Button.new()
	for b in [lang_btn, qual_btn, snd_btn]:
		b.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		b.add_theme_font_size_override("font_size", 16)
		row.add_child(b)
	lang_btn.pressed.connect(func() -> void:
		I18n.lang = "de" if I18n.lang == "en" else "en"
		relocalize()
		setting_changed.emit())
	qual_btn.pressed.connect(func() -> void:
		quality = (quality + 1) % 3
		relocalize()
		setting_changed.emit())
	snd_btn.pressed.connect(func() -> void:
		sound_on = not sound_on
		relocalize()
		setting_changed.emit())
	best_lbl = _label("", 15, Color(0.8, 0.77, 0.7))
	best_lbl.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	vb.add_child(best_lbl)
	fan_lbl = _label(I18n.L("fan"), 13, Color(0.7, 0.67, 0.6))
	fan_lbl.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	vb.add_child(fan_lbl)


func relocalize() -> void:
	menu_title.text = I18n.L("title")
	menu_tag.text = I18n.L("tagline")
	name_lbl.text = I18n.L("name")
	play_btn.text = I18n.L("play")
	menu_goal.text = I18n.L("goal")
	menu_how_title.text = I18n.L("how_title")
	if touch_mode:
		menu_how.text = I18n.L("t_steer") + "\n" + I18n.L("t_buttons")
	else:
		menu_how.text = "%s\n%s\n%s\n%s" % [I18n.L("c_steer"), I18n.L("c_surge"), I18n.L("c_dive"), I18n.L("c_drift")]
	lang_btn.text = "Sprache: Deutsch" if I18n.lang == "de" else "Language: English"
	var qn := [I18n.L("q_auto"), I18n.L("q_high"), I18n.L("q_low")]
	qual_btn.text = "%s: %s" % [I18n.L("quality"), qn[quality]]
	snd_btn.text = "%s: %s" % [I18n.L("sound"), I18n.L("on") if sound_on else I18n.L("off")]
	best_lbl.text = I18n.L("best") % best_score if best_score > 0 else ""
	fan_lbl.text = I18n.L("fan")
	board_title.text = I18n.L("worms")
	btn_surge.title = I18n.L("surge")
	btn_dive.title = I18n.L("dive")
	btn_drift.title = I18n.L("drift")
	if over_title != null:
		again_btn.text = I18n.L("again")
		menu_btn.text = I18n.L("menu")


# --- game over ------------------------------------------------------------------

func _build_over() -> void:
	over = Control.new()
	over.set_anchors_preset(Control.PRESET_FULL_RECT)
	over.mouse_filter = Control.MOUSE_FILTER_PASS
	root.add_child(over)
	var dim := ColorRect.new()
	dim.set_anchors_preset(Control.PRESET_FULL_RECT)
	dim.color = Color(0.08, 0.04, 0.02, 0.4)
	dim.mouse_filter = Control.MOUSE_FILTER_IGNORE
	over.add_child(dim)
	var center := CenterContainer.new()
	center.set_anchors_preset(Control.PRESET_FULL_RECT)
	center.mouse_filter = Control.MOUSE_FILTER_IGNORE
	over.add_child(center)
	var panel := PanelContainer.new()
	panel.add_theme_stylebox_override("panel", _panel_style(0.82))
	panel.custom_minimum_size = Vector2(520, 0)
	center.add_child(panel)
	var vb := VBoxContainer.new()
	vb.add_theme_constant_override("separation", 14)
	panel.add_child(vb)
	over_title = _label("", 30, GOLD, 8)
	over_title.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	over_title.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	vb.add_child(over_title)
	over_stats = _label("", 19, INK, 3)
	over_stats.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	over_stats.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	vb.add_child(over_stats)
	over_best = _label("", 16, Color(0.85, 0.8, 0.7))
	over_best.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	vb.add_child(over_best)
	again_btn = Button.new()
	again_btn.text = I18n.L("again")
	again_btn.add_theme_font_size_override("font_size", 28)
	again_btn.custom_minimum_size = Vector2(0, 60)
	again_btn.pressed.connect(func() -> void: again_pressed.emit())
	vb.add_child(again_btn)
	menu_btn = Button.new()
	menu_btn.text = I18n.L("menu")
	menu_btn.add_theme_font_size_override("font_size", 20)
	menu_btn.pressed.connect(func() -> void: menu_pressed.emit())
	vb.add_child(menu_btn)
	over.visible = false


func show_menu() -> void:
	relocalize()
	menu.visible = true
	over.visible = false
	hud.visible = false
	_release_all()


func show_play() -> void:
	menu.visible = false
	over.visible = false
	hud.visible = true
	_release_all()


func show_over(title: String, stats: String, best_text: String) -> void:
	over_title.text = title
	over_stats.text = stats
	over_best.text = best_text
	again_btn.text = I18n.L("again")
	menu_btn.text = I18n.L("menu")
	over.visible = true
	hud.visible = true


func _release_all() -> void:
	_roles.clear()
	stick_active = false
	stick_x = 0.0
	surge_held = false
	drift_held = false
	_stick_id = -99
	(stick_draw as StickDraw).active = false
	stick_draw.queue_redraw()


# --- touch / pointer controls ----------------------------------------------------

func _btn_rect(b: Control) -> Rect2:
	var r := Rect2(b.global_position, b.size * b.scale)
	return r.grow(14.0)


func _input(event: InputEvent) -> void:
	if not hud.visible or over.visible:
		return
	if event is InputEventScreenTouch:
		var e := event as InputEventScreenTouch
		if e.pressed:
			if not touch_mode:
				for b in [btn_surge, btn_dive, btn_drift]:
					b.show_hint = false
					b.queue_redraw()
			touch_mode = true
			var role := _role_at(e.position)
			if role == "":
				if e.position.x < root.size.x * 0.6 and _stick_id == -99:
					role = "stick"
				else:
					return
			_roles[e.index] = role
			_apply_role(role, true, e.position, e.index)
			get_viewport().set_input_as_handled()
		else:
			if _roles.has(e.index):
				_apply_role(_roles[e.index], false, e.position, e.index)
				_roles.erase(e.index)
	elif event is InputEventScreenDrag:
		var d := event as InputEventScreenDrag
		if _roles.get(d.index, "") == "stick":
			_stick_move(d.position)
	elif event is InputEventMouseButton:
		var m := event as InputEventMouseButton
		if m.button_index == MOUSE_BUTTON_LEFT:
			if m.pressed:
				var role := _role_at(m.position)
				if role != "":
					_roles[-1] = role
					_apply_role(role, true, m.position, -1)
					get_viewport().set_input_as_handled()
			elif _roles.has(-1):
				_apply_role(_roles[-1], false, m.position, -1)
				_roles.erase(-1)


func _role_at(p: Vector2) -> String:
	if btn_surge.visible and _btn_rect(btn_surge).has_point(p):
		return "surge"
	if btn_dive.visible and _btn_rect(btn_dive).has_point(p):
		return "dive"
	if btn_drift.visible and _btn_rect(btn_drift).has_point(p):
		return "drift"
	return ""


func _apply_role(role: String, down: bool, p: Vector2, idx: int) -> void:
	match role:
		"surge":
			surge_held = down
		"drift":
			drift_held = down
		"dive":
			if down:
				dive_requested.emit()
		"stick":
			if down:
				_stick_id = idx
				_stick_origin = p
				_stick_pos = p
				stick_active = true
				var sd := stick_draw as StickDraw
				sd.active = true
				sd.origin = p
				sd.pos = p
				sd.queue_redraw()
			else:
				_stick_id = -99
				stick_active = false
				stick_x = 0.0
				(stick_draw as StickDraw).active = false
				stick_draw.queue_redraw()


func _stick_move(p: Vector2) -> void:
	var d := p - _stick_origin
	var maxr := 62.0
	var v := d.limit_length(maxr)
	stick_x = clampf(d.x / maxr, -1.0, 1.0)
	if absf(stick_x) < 0.12:
		stick_x = 0.0
	var sd := stick_draw as StickDraw
	sd.pos = _stick_origin + v
	sd.queue_redraw()
