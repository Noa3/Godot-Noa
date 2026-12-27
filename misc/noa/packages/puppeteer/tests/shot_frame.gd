extends SceneTree
## Needs a renderer (xvfb-run, GL Compatibility): the picture of a note for a revision request, and the take preview.
##   xvfb-run godot --rendering-driver opengl3 --rendering-method gl_compatibility --resolution 1280x720 --path . -s tests/shot_frame.gd -- note.png preview.png
## Checks that the note picture is really drawn (the figure is not background-coloured everywhere, the ring is there), and
## saves both pictures for a look.

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	var note_out: String = args[0] if args.size() > 0 else "/tmp/note.png"
	var preview_out: String = args[1] if args.size() > 1 else "/tmp/preview.png"
	await process_frame
	var doc := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")
	var id := doc.add_note("The mouth looks too big.", Vector2(0, 40), "mouth_open", {"mouth_open": 0.8, "head_angle_z": 12.0})
	var note: Dictionary = PuppeteerNotes.find(doc.document, id)
	var img: Image = await PuppeteerFramePicture.capture(root, doc, note)
	check(img != null and img.get_size() == Vector2i(512, 512), "a picture is made")
	if img != null:
		img.save_png(note_out)
		var ring := 0
		var other := 0
		for y in range(0, 512, 2):
			for x in range(0, 512, 2):
				var c := img.get_pixel(x, y)
				if c.is_equal_approx(PuppeteerFramePicture.RING) or (absf(c.r - 1.0) < 0.05 and absf(c.g - 0.78) < 0.05 and absf(c.b - 0.2) < 0.08):
					ring += 1
				elif not c.is_equal_approx(PuppeteerFramePicture.BACKGROUND):
					other += 1
		check(ring > 20, "the ring is drawn (%d pixels)" % ring)
		check(other > 4000, "the figure is drawn (%d pixels)" % other)
	var made := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")
	made.add_expression("shy", 0.4)
	made.set_expression_entry("shy", "cheek_blush", "add", 0.7)
	var p := PuppeteerTakePreview.new()
	p.size = Vector2(1000, 640)
	root.add_child(p)
	p.setup(doc, made, "take-1", true)
	for i in 4:
		await process_frame
	p.set_parameter("head_angle_z", 10.0)
	p.set_expression("shy")
	for i in 6:
		await process_frame
	root.get_texture().get_image().save_png(preview_out)
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)
