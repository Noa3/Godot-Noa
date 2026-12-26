@tool
extends EditorPlugin

func _setup(d: FileDialog) -> void:
	d.title = "Open a script"
	d.file_mode = FileDialog.FILE_MODE_OPEN_FILE
	d.access = FileDialog.ACCESS_RESOURCES
	d.use_native_dialog = false
	d.clear_filters()
	d.add_filter("*.gd", "Scripts")
	d.current_dir = "res://addons/t"

func _shot(base: Control, path: String) -> Image:
	for i in 4:
		await get_tree().process_frame
	RenderingServer.force_draw(false)
	var img := base.get_viewport().get_texture().get_image()
	img.save_png(path)
	return img

func _enter_tree() -> void:
	await get_tree().create_timer(2.0).timeout
	var ei := get_editor_interface()
	var base := ei.get_base_control()
	var ok := true

	var e := EditorFileDialog.new()
	var f := FileDialog.new()
	_setup(e)
	_setup(f)
	base.add_child(e)
	base.add_child(f)

	# 1. Hidden: the editor dialog keeps its widgets out of the tree and still answers.
	print("editor dialog vbox in tree before show: ", e.get_vbox().is_inside_tree())
	print("plain dialog vbox in tree before show: ", f.get_vbox().is_inside_tree())
	ok = ok and not e.get_vbox().is_inside_tree() and f.get_vbox().is_inside_tree()
	print("current_dir: ", e.current_dir, " filters: ", e.filters)
	ok = ok and e.current_dir == "res://addons/t" and e.filters.size() == 1
	ok = ok and e.get_line_edit() != null and e.get_line_edit().get_parent() != null

	# 2. Shown: attached, visible, same size and look as the plain dialog.
	e.popup_centered(Vector2i(900, 560))
	await get_tree().process_frame
	print("editor dialog vbox in tree after show: ", e.get_vbox().is_inside_tree(), " visible: ", e.visible)
	ok = ok and e.visible and e.get_vbox().is_inside_tree()
	var img_e := await _shot(base, "res://e.png")
	var rect_e := Rect2i(e.position, e.size)
	e.hide()
	await get_tree().process_frame

	f.popup_centered(Vector2i(900, 560))
	var img_f := await _shot(base, "res://f.png")
	var rect_f := Rect2i(f.position, f.size)
	f.hide()
	print("rects: ", rect_e, " ", rect_f)
	ok = ok and rect_e.size == rect_f.size
	# Compare the dialog area (the second dialog shows the same list of files; the title bar is the same too).
	var region := rect_e.intersection(Rect2i(Vector2i.ZERO, img_e.get_size()))
	var diff := 0
	var total := 0
	var a := img_e.get_region(region)
	var b := img_f.get_region(region)
	for y in range(0, region.size.y, 2):
		for x in range(0, region.size.x, 2):
			total += 1
			var pa := a.get_pixel(x, y)
			var pb := b.get_pixel(x, y)
			if absf(pa.r - pb.r) + absf(pa.g - pb.g) + absf(pa.b - pb.b) > 0.06:
				diff += 1
	print("pixels that differ: ", diff, " of ", total)
	ok = ok and total > 0 and diff * 100 < total  # under 1 percent

	# 3. Shown again after hiding; free a dialog that was never shown (frees its detached widgets).
	e.popup_file_dialog()
	await get_tree().process_frame
	ok = ok and e.visible
	e.hide()
	var never_shown := EditorFileDialog.new()
	base.add_child(never_shown)
	never_shown.queue_free()
	await get_tree().process_frame
	e.queue_free()
	f.queue_free()
	await get_tree().process_frame

	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit(0 if ok else 1)
