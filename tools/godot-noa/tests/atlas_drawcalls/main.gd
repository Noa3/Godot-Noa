extends Node2D
# Counts 2D draw calls for N sprites: separate textures vs. one atlas, random vs. sorted draw order.
# Usage: godot --path . -- [count] [textures]   (add --rendering-method mobile|forward_plus|gl_compatibility)
# Draw calls are exact on any GPU; the ms values only mean something on a real graphics card.

const TILE := 32
var count := 600
var textures := 24

func _calls() -> int:
	return RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME)

func _make_tile(i: int) -> Image:
	var img := Image.create(TILE, TILE, false, Image.FORMAT_RGBA8)
	img.fill(Color.from_hsv(float(i) / textures, 0.8, 0.9))
	for k in range(TILE):
		img.set_pixel(k, k, Color.BLACK)
	return img

func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() > 0:
		count = int(args[0])
	if args.size() > 1:
		textures = int(args[1])
	var cols := 8
	var rows := ceili(float(textures) / cols)
	var atlas_img := Image.create(cols * TILE, rows * TILE, false, Image.FORMAT_RGBA8)
	var separate: Array[Texture2D] = []
	var regions: Array[Texture2D] = []
	var atlas: ImageTexture
	var tiles: Array[Image] = []
	for i in range(textures):
		var img := _make_tile(i)
		tiles.append(img)
		separate.append(ImageTexture.create_from_image(img))
		atlas_img.blit_rect(img, Rect2i(0, 0, TILE, TILE), Vector2i((i % cols) * TILE, (i / cols) * TILE))
	atlas = ImageTexture.create_from_image(atlas_img)
	for i in range(textures):
		var at := AtlasTexture.new()
		at.atlas = atlas
		at.region = Rect2((i % cols) * TILE, (i / cols) * TILE, TILE, TILE)
		regions.append(at)

	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	var order_random: Array[int] = []
	for n in range(count):
		order_random.append(rng.randi() % textures)
	var order_sorted := order_random.duplicate()
	order_sorted.sort()
	var positions: Array[Vector2] = []
	for n in range(count):
		positions.append(Vector2(rng.randf_range(20, 1260), rng.randf_range(20, 700)))

	var cases := {
		"separate textures, random order": [separate, order_random],
		"separate textures, sorted by texture": [separate, order_sorted],
		"one atlas (AtlasTexture), random order": [regions, order_random],
		"one atlas (AtlasTexture), sorted by texture": [regions, order_sorted],
	}
	print("renderer=", RenderingServer.get_current_rendering_method(), " sprites=", count, " textures=", textures)
	for label in cases:
		var holder := Node2D.new()
		add_child(holder)
		var tex_list: Array = cases[label][0]
		var order: Array = cases[label][1]
		for n in range(count):
			var s := Sprite2D.new()
			s.texture = tex_list[order[n]]
			s.position = positions[n]
			holder.add_child(s)
		for f in range(10):
			await get_tree().process_frame
		await RenderingServer.frame_post_draw
		var calls := _calls()
		# Average render time over 120 frames (CPU = recording the frame, GPU = drawing it).
		var vp := get_viewport().get_viewport_rid()
		RenderingServer.viewport_set_measure_render_time(vp, true)
		var cpu := 0.0
		var gpu := 0.0
		for f in range(120):
			await RenderingServer.frame_post_draw
			cpu += RenderingServer.viewport_get_measured_render_time_cpu(vp)
			gpu += RenderingServer.viewport_get_measured_render_time_gpu(vp)
		print("%-48s draw calls: %4d   render CPU %.3f ms   GPU %.3f ms" % [label, calls, cpu / 120.0, gpu / 120.0])
		holder.queue_free()
		await get_tree().process_frame
	get_tree().quit()
