extends Control
# Checks the HDRCalibration panel: values, keys, signals, saving and loading, and draws it once.
#   --out=<png>   screenshot path

var _changes := 0
var _confirmed := false
var _canceled := false
var _failures := 0

func _check(ok: bool, what: String) -> void:
	print(("PASS " if ok else "FAIL ") + what)
	if not ok:
		_failures += 1

func _ready() -> void:
	var out := "/tmp/hdr_cal.png"
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out = a.substr(6)
	var p := HDRCalibration.new()
	p.settings_changed.connect(func(_r, _m): _changes += 1)
	p.confirmed.connect(func(): _confirmed = true)
	p.canceled.connect(func(): _canceled = true)
	add_child(p)
	p.grab_focus()
	await get_tree().process_frame

	_check(p.reference_luminance == -1.0 and p.max_luminance == -1.0, "defaults use the system values")
	_check(not p.is_hdr_output_active(), "no HDR output under the software driver")

	p.reference_luminance = 300.0
	_check(is_equal_approx(p.reference_luminance, 300.0), "reference luminance is stored")
	p.reference_luminance = 5000.0
	_check(is_equal_approx(p.reference_luminance, 500.0), "reference luminance is limited to 500")
	p.max_luminance = 1000.0
	_check(is_equal_approx(p.get_linear_value_for_nits(1000.0), 1000.0 / 500.0), "linear value of 1000 nits at 500 nit white")
	p.reference_luminance = 200.0
	_check(is_equal_approx(p.get_linear_value_for_nits(1000.0), 5.0), "linear value of 1000 nits at 200 nit white")
	_check(_changes == 4, "settings_changed fired for every change (%d)" % _changes)

	# Keys go through the same path as the player's input.
	p.section = HDRCalibration.SECTION_PEAK
	p.max_luminance = 1000.0
	_press(p, KEY_RIGHT)
	_check(is_equal_approx(p.max_luminance, 1500.0), "right arrow raises the peak step")
	_press(p, KEY_LEFT)
	_press(p, KEY_LEFT)
	_check(is_equal_approx(p.max_luminance, 800.0), "left arrow lowers the peak step")
	_press(p, KEY_TAB)
	_check(p.section == HDRCalibration.SECTION_PAPER_WHITE, "tab switches to paper white")
	p.reference_luminance = 200.0
	_press(p, KEY_RIGHT)
	_check(is_equal_approx(p.reference_luminance, 210.0), "right arrow raises paper white by 10")
	_press(p, KEY_RIGHT, true)
	_check(is_equal_approx(p.reference_luminance, 211.0), "ctrl makes it a fine step")
	_press(p, KEY_ENTER)
	_press(p, KEY_ESCAPE)
	_check(_confirmed and _canceled, "enter and escape emit their signals")

	var path := "user://hdr_test.cfg"
	p.reference_luminance = 250.0
	p.max_luminance = 2000.0
	_check(p.save_settings(path) == OK, "settings are saved")
	p.reset_to_system()
	_check(p.reference_luminance == -1.0 and p.max_luminance == -1.0, "reset goes back to the system values")
	_check(p.load_settings(path) == OK, "settings are loaded")
	_check(is_equal_approx(p.reference_luminance, 250.0) and is_equal_approx(p.max_luminance, 2000.0), "loaded values match")
	_check(p.load_settings("user://missing.cfg") != OK, "a missing file reports an error")
	DirAccess.remove_absolute(ProjectSettings.globalize_path(path))

	p.section = HDRCalibration.SECTION_PEAK
	p.max_luminance = 1000.0
	p.reference_luminance = 203.0
	for i in 3:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	img.save_png(out)
	print("SAVED ", out)
	print("RESULT ", "OK" if _failures == 0 else "FAILED %d" % _failures)
	get_tree().quit(_failures)

func _press(p: HDRCalibration, keycode: Key, ctrl := false) -> void:
	# Goes through the viewport like real input and lands in the focused panel.
	var e := InputEventKey.new()
	e.keycode = keycode
	e.pressed = true
	e.ctrl_pressed = ctrl
	get_viewport().push_input(e)
