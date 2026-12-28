extends Node2D
## Demo: Pomi with a panel that is built from the figure's own parameter list (the same list the Inspector shows).
## Command line: -- --shot=out.png [--pose=neutral|turn|happy|asleep] [--frames=N]

const POMI := "res://addons/puppeteer/demo/pomi.puppet"

var figure: PuppeteerFigure
var sliders := {}
var log_label: Label


func _ready() -> void:
	RenderingServer.set_default_clear_color(Color("2b2d33"))
	var errors := []
	var data := PuppeteerFigureData.from_file(POMI, errors)
	if data == null:
		push_error(str(errors))
		return
	figure = PuppeteerFigure.new()
	figure.data = data
	figure.position = Vector2(300, 330)
	figure.scale = Vector2(0.85, 0.85)
	figure.look_at_mouse = true
	add_child(figure)
	_build_panel()
	figure.hit_area_pressed.connect(func(area: String, _p: Vector2) -> void: log_label.text = "Clicked: " + area)
	figure.motion_finished.connect(func(m: String) -> void: log_label.text = "Motion finished: " + m)
	var args := _args()
	if args.has("shot"):
		_shot(args)


func _args() -> Dictionary:
	var out := {}
	for a in OS.get_cmdline_user_args():
		var kv := a.trim_prefix("--").split("=", true, 1)
		out[kv[0]] = kv[1] if kv.size() > 1 else "1"
	return out


func _build_panel() -> void:
	var layer := CanvasLayer.new()
	add_child(layer)
	var panel := PanelContainer.new()
	panel.position = Vector2(620, 8)
	panel.size = Vector2(330, 620)
	layer.add_child(panel)
	var scroll := ScrollContainer.new()
	scroll.custom_minimum_size = Vector2(320, 600)
	panel.add_child(scroll)
	var box := VBoxContainer.new()
	box.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	scroll.add_child(box)
	var group := ""
	for p: PuppeteerParameter in figure.get_parameters():
		if p.get_group() != group:
			group = p.get_group()
			var l := Label.new()
			l.text = group
			l.add_theme_color_override("font_color", Color("d6b25e"))
			box.add_child(l)
		var row := HBoxContainer.new()
		var name_label := Label.new()
		name_label.text = p.get_display_name()
		name_label.custom_minimum_size.x = 120
		row.add_child(name_label)
		var s := HSlider.new()
		s.min_value = p.min_value
		s.max_value = p.max_value
		s.step = 0.001
		s.value = figure.get_parameter(p.id)
		s.custom_minimum_size.x = 170
		s.value_changed.connect(func(v: float) -> void: figure.set_parameter(p.id, v))
		row.add_child(s)
		sliders[p.id] = s
		box.add_child(row)
	var l2 := Label.new()
	l2.text = "Expressions"
	l2.add_theme_color_override("font_color", Color("d6b25e"))
	box.add_child(l2)
	var eb := HBoxContainer.new()
	box.add_child(eb)
	for e in [""] + Array(figure.get_expressions()):
		var b := Button.new()
		b.text = e if e != "" else "none"
		b.pressed.connect(func() -> void: figure.expression = e)
		eb.add_child(b)
	var l3 := Label.new()
	l3.text = "Motions"
	l3.add_theme_color_override("font_color", Color("d6b25e"))
	box.add_child(l3)
	var mb := HBoxContainer.new()
	box.add_child(mb)
	for m in figure.get_motions():
		var b := Button.new()
		b.text = m
		b.pressed.connect(func() -> void: figure.play_motion(m))
		mb.add_child(b)
	var stop := Button.new()
	stop.text = "stop"
	stop.pressed.connect(figure.stop_motion)
	mb.add_child(stop)
	var look := CheckBox.new()
	look.text = "Look at the mouse"
	look.button_pressed = true
	look.toggled.connect(func(on: bool) -> void: figure.look_at_mouse = on)
	box.add_child(look)
	log_label = Label.new()
	log_label.text = "Click Pomi's head, body or leaf."
	box.add_child(log_label)


func _process(_delta: float) -> void:
	# Show the values that motions, expressions and physics write, so the panel never lies.
	if figure != null and figure.get_backend() != null:
		for id: String in sliders:
			var eff: float = figure.get_backend().get_effective_parameter(id)
			if not (sliders[id] as HSlider).has_focus():
				(sliders[id] as HSlider).set_value_no_signal(eff)


func _shot(args: Dictionary) -> void:
	figure.look_at_mouse = false
	figure.auto_blink = false
	match args.get("pose", "neutral"):
		"turn":
			figure.set_parameter("head_angle_x", 24)
			figure.set_parameter("head_angle_y", -10)
			figure.set_parameter("eye_ball_x", 0.8)
		"happy":
			figure.expression = "happy"
			figure.set_parameter("head_angle_z", 8)
		"asleep":
			figure.expression = "sleepy"
			figure.set_parameter("head_angle_y", 12)
	for i in int(args.get("frames", "60")):
		await get_tree().process_frame
	get_viewport().get_texture().get_image().save_png(args["shot"])
	print("INFO: ", figure.get_backend().get_info())
	get_tree().quit()
