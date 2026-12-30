extends SceneTree
## Pictures of the chains: "Pomi (swing)" sways its head and body, its side tufts and frill swing on chains. Writes a montage of frames.
##   xvfb-run godot --rendering-driver opengl3 --rendering-method gl_compatibility --resolution 640x560 --path misc/noa/packages/puppeteer \
##     -s tests/shot_chains.gd -- /tmp/chains.png [still.png]
## With "still.png" the same frames are made with the chains off (the figure Pomi's own physics only), for comparison.

const FRAMES := [0.8, 1.15, 1.5, 1.85, 2.2, 2.6]


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	var out_path: String = args[0] if args.size() > 0 else "/tmp/chains.png"
	var chains_on := args.size() < 2
	var errors := []
	var data := PuppeteerFigureData.from_file("res://addons/puppeteer/demo/pomi_swing.puppet", errors)
	if data == null:
		print("FAIL: ", errors)
		quit(1)
		return
	if not chains_on:
		data.document.erase("chains")
	var bg := ColorRect.new()
	bg.color = Color("dfe8f2")
	bg.size = Vector2(640, 560)
	root.add_child(bg)
	var fig := PuppeteerFigure.new()
	fig.data = data
	fig.auto_blink = false
	fig.auto_breath = false
	fig.position = Vector2(320, 335)
	fig.scale = Vector2(0.88, 0.88)
	fig.set_process(false)
	root.add_child(fig)
	await process_frame
	fig.play_motion("sway", true)
	var shots: Array[Image] = []
	var t := 0.0
	var next := 0
	while next < FRAMES.size():
		fig._process(1.0 / 60.0)
		t += 1.0 / 60.0
		if t >= float(FRAMES[next]) - 1e-6:
			await RenderingServer.frame_post_draw
			shots.append(root.get_texture().get_image())
			next += 1
	var sheet := Image.create(3 * 320, 2 * 280, false, Image.FORMAT_RGBA8)
	for i in shots.size():
		var im: Image = shots[i]
		im.resize(320, 280, Image.INTERPOLATE_LANCZOS)
		sheet.blit_rect(im, Rect2i(0, 0, 320, 280), Vector2i((i % 3) * 320, (i / 3) * 280))
	sheet.save_png(out_path)
	print("Wrote ", out_path)
	quit()
