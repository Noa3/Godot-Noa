extends Node2D
# How much texture memory a tile atlas costs with and without texture padding.
# Run (needs a renderer, e.g. Xvfb + lavapipe):
#   godot --path . --rendering-driver vulkan -- atlas=2048 tile=16 padding=1|0 [out=file.json]

func tex_mb() -> float:
	return RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TEXTURE_MEM_USED) / 1048576.0

func _ready() -> void:
	var args := {}
	for a in OS.get_cmdline_user_args():
		if "=" in a:
			args[a.get_slice("=", 0)] = a.get_slice("=", 1)
	var size := int(args.get("atlas", 2048))
	var tile := int(args.get("tile", 16))
	var padding := int(args.get("padding", 1)) == 1
	await get_tree().process_frame
	var base := tex_mb()

	var img := Image.create(size, size, false, Image.FORMAT_RGBA8)
	var rng := RandomNumberGenerator.new()
	rng.seed = 3
	for y in range(0, size, 4):
		for x in range(0, size, 4):
			img.fill_rect(Rect2i(x, y, 4, 4), Color(rng.randf(), rng.randf(), rng.randf(), 1.0))
	var tex := ImageTexture.create_from_image(img)
	img = null
	await get_tree().process_frame
	var atlas_only := tex_mb() - base

	var source := TileSetAtlasSource.new()
	source.texture = tex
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
	for i in 64:
		layer.set_cell(Vector2i(i, 0), 0, Vector2i(i, 0))
	add_child(layer)
	for i in 4:
		await get_tree().process_frame
	var total := tex_mb() - base
	var res := {"atlas": size, "tile": tile, "padding": padding, "atlas_texture_mb": atlas_only, "with_tileset_mb": total, "extra_for_tileset_mb": total - atlas_only}
	print(JSON.stringify(res))
	get_tree().quit()
