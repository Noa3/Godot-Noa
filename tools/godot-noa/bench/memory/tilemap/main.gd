extends Node2D
# How much texture memory a tile atlas costs, and whether the picture stays the same.
# Prepare once (needs res://atlas.png): godot --headless --path . -s make_atlas.gd; godot --headless --path . --import
# Run (needs a renderer, e.g. Xvfb + lavapipe):
#   godot --path . --rendering-driver vulkan --audio-driver Dummy -- tile=16 padding=1 free=1|0 [share=1] [shot=file.png]
# free=1 uses the setting godot_noa/memory/free_tileset_source_texture (drops the source atlas after the padded copy exists).

func tex_mb() -> float:
	return RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TEXTURE_MEM_USED) / 1048576.0

func _ready() -> void:
	var args := {}
	for a in OS.get_cmdline_user_args():
		if "=" in a:
			args[a.get_slice("=", 0)] = a.get_slice("=", 1)
	var tile := int(args.get("tile", 16))
	var padding := int(args.get("padding", 1)) == 1
	ProjectSettings.set_setting("godot_noa/memory/free_tileset_source_texture", int(args.get("free", 1)) == 1)
	await get_tree().process_frame
	var base := tex_mb()

	var tex: Texture2D = load("res://atlas.png")
	await get_tree().process_frame
	var atlas_only := tex_mb() - base
	var size := int(tex.get_size().x)

	var source := TileSetAtlasSource.new()
	source.texture = tex
	if int(args.get("share", 0)) == 0:
		tex = null # The atlas source is now the only holder; share=1 keeps another holder (then nothing is dropped).
	source.texture_region_size = Vector2i(tile, tile)
	source.use_texture_padding = padding
	var cells := size / tile
	for y in cells:
		for x in cells:
			source.create_tile(Vector2i(x, y))
	var ts := TileSet.new()
	ts.tile_size = Vector2i(tile, tile)
	ts.add_source(source)
	var layer := TileMapLayer.new()
	layer.tile_set = ts
	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	for y in 22:
		for x in 40:
			layer.set_cell(Vector2i(x, y), 0, Vector2i(rng.randi() % cells, rng.randi() % cells))
	layer.position = Vector2(0.37, 0.61) # Off the pixel grid on purpose.
	add_child(layer)
	for i in 6:
		await get_tree().process_frame
	var total := tex_mb() - base

	# What a script sees: the same texture file, same size and pixels, even if the engine dropped it.
	var t2 := source.texture
	var same_path := t2 != null and t2.resource_path == "res://atlas.png"
	var same_pixels := false
	if t2 != null:
		var from_file := Image.load_from_file("res://atlas.png")
		var from_tex := t2.get_image()
		same_pixels = from_tex != null and from_tex.get_size() == from_file.get_size() and from_tex.get_data() == from_file.get_data() if from_tex.get_format() == from_file.get_format() else false
	for i in 3:
		await get_tree().process_frame
	var after_script := tex_mb() - base # t2 is still held, so a dropped atlas is back in memory here.

	if args.has("shot"):
		await RenderingServer.frame_post_draw
		get_viewport().get_texture().get_image().save_png(args["shot"])
	var res := {"atlas": size, "tile": tile, "padding": padding, "free": int(args.get("free", 1)),
		"atlas_texture_mb": atlas_only, "with_tileset_mb": total, "extra_for_tileset_mb": total - atlas_only,
		"script_reads_texture": {"same_path": same_path, "same_pixels": same_pixels, "mb_after": after_script}}
	print(JSON.stringify(res))
	get_tree().quit()
