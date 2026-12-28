extends Node2D
# Tile map scale check. Arguments after "--": layers cells_per_side [quadrant] [density_mode]
#   layers          number of TileMapLayer nodes (default 1)
#   cells_per_side  every layer is cells_per_side x cells_per_side (default 500)
#   quadrant        physics_quadrant_size (default 16)
#   merge           1 = also time a script-level merge of the collision tiles into polygons (default 0)
#   bodies          number of falling RigidBody2D on the first layer (default 50)
#   collision       1 = tile collision on (default), 0 = off
# Prints one RESULT line with times in ms. Run with: --headless --fixed-fps 60 -- <arguments>

func _ms(t0: int) -> float:
	return (Time.get_ticks_usec() - t0) / 1000.0

func _make_tileset() -> TileSet:
	var img := Image.create(16, 16, false, Image.FORMAT_RGBA8)
	img.fill(Color(0.4, 0.7, 0.3))
	var ts := TileSet.new()
	ts.tile_size = Vector2i(16, 16)
	ts.add_physics_layer()
	var src := TileSetAtlasSource.new()
	src.texture = ImageTexture.create_from_image(img)
	src.texture_region_size = Vector2i(16, 16)
	src.create_tile(Vector2i(0, 0))
	# The source has to belong to the tile set before the tile data knows its physics layer.
	ts.add_source(src)
	var data := src.get_tile_data(Vector2i(0, 0), 0)
	data.add_collision_polygon(0)
	data.set_collision_polygon_points(0, 0, PackedVector2Array([Vector2(-8, -8), Vector2(8, -8), Vector2(8, 8), Vector2(-8, 8)]))
	return ts

func _filled(x: int, y: int, layer: int) -> bool:
	# Smooth blobs, roughly like terrain: about 45 percent of the cells are solid.
	return sin(x * 0.07 + layer) + sin(y * 0.05 + layer * 0.5) + sin((x + y) * 0.031) > 0.2

# Greedy rectangle cover: horizontal runs per row, then equal runs on consecutive rows are stacked.
# With cut > 0, runs and stacks are cut at multiples of cut tiles (a physics quadrant).
func _count_rects(layer: TileMapLayer, cut: int) -> int:
	var rows := {}
	for c in layer.get_used_cells():
		if not rows.has(c.y):
			rows[c.y] = []
		rows[c.y].append(c.x)
	var runs := {}
	for y in rows.keys():
		var xs: Array = rows[y]
		xs.sort()
		var start: int = xs[0]
		var prev: int = xs[0]
		for i in range(1, xs.size() + 1):
			var ends: bool = i == xs.size() or xs[i] != prev + 1 or (cut > 0 and xs[i] % cut == 0)
			if ends:
				var key := Vector2i(start, prev)
				if not runs.has(key):
					runs[key] = []
				runs[key].append(y)
				if i < xs.size():
					start = xs[i]
			if i < xs.size():
				prev = xs[i]
	var count := 0
	for key in runs.keys():
		var ys: Array = runs[key]
		ys.sort()
		var p: int = ys[0]
		for i in range(1, ys.size() + 1):
			if i == ys.size() or ys[i] != p + 1 or (cut > 0 and ys[i] % cut == 0):
				count += 1
			if i < ys.size():
				p = ys[i]
	return count

func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	var layers := int(args[0]) if args.size() > 0 else 1
	var side := int(args[1]) if args.size() > 1 else 500
	var quadrant := int(args[2]) if args.size() > 2 else 16
	var merge := int(args[3]) if args.size() > 3 else 0
	var body_count := int(args[4]) if args.size() > 4 else 50
	var collision := int(args[5]) if args.size() > 5 else 1
	var mem0 := OS.get_static_memory_usage()

	var t0 := Time.get_ticks_usec()
	var ts := _make_tileset()
	var t_tileset := _ms(t0)

	var nodes: Array[TileMapLayer] = []
	var solid_cells := 0
	t0 = Time.get_ticks_usec()
	for l in layers:
		var layer := TileMapLayer.new()
		layer.tile_set = ts
		layer.physics_quadrant_size = quadrant
		layer.collision_enabled = collision != 0
		layer.navigation_enabled = false # This test has no navigation tiles; avoids server errors in minimal builds.
		layer.position = Vector2(0, l * side * 16)
		for y in side:
			for x in side:
				if _filled(x, y, l):
					layer.set_cell(Vector2i(x, y), 0, Vector2i(0, 0))
					solid_cells += 1
		nodes.append(layer)
	var t_fill := _ms(t0)

	t0 = Time.get_ticks_usec()
	for layer in nodes:
		add_child(layer)
	await get_tree().physics_frame
	await get_tree().process_frame
	var t_enter := _ms(t0)

	# Edit 2000 cells in the first layer and wait for the incremental update.
	t0 = Time.get_ticks_usec()
	for i in 2000:
		nodes[0].erase_cell(Vector2i(i % side, (i * 7) % side))
	await get_tree().physics_frame
	await get_tree().process_frame
	var t_edit := _ms(t0)

	# Physics cost with 50 falling bodies on the first layer.
	for i in body_count:
		var body := RigidBody2D.new()
		var shape := CollisionShape2D.new()
		var circle := CircleShape2D.new()
		circle.radius = 6
		shape.shape = circle
		body.add_child(shape)
		body.position = Vector2(100 + i * 40, -50 - (i % 5) * 20)
		add_child(body)
	# Run 120 frames flat out (use --fixed-fps 60) and take the wall time per frame.
	var frames := 120
	var t_frames := Time.get_ticks_usec()
	for i in frames:
		await get_tree().physics_frame
	var frame_ms := _ms(t_frames) / frames

	var bodies := int(Performance.get_monitor(Performance.PHYSICS_2D_ACTIVE_OBJECTS))
	var mem := (OS.get_static_memory_usage() - mem0) / 1048576.0

	# Save and load the first layer as a scene file.
	var scene := PackedScene.new()
	nodes[0].owner = null
	scene.pack(nodes[0])
	t0 = Time.get_ticks_usec()
	ResourceSaver.save(scene, "user://layer.scn")
	var t_save := _ms(t0)
	var size_kb := FileAccess.get_file_as_bytes("user://layer.scn").size() / 1024.0
	t0 = Time.get_ticks_usec()
	var loaded: PackedScene = ResourceLoader.load("user://layer.scn", "", ResourceLoader.CACHE_MODE_IGNORE)
	var inst := loaded.instantiate()
	add_child(inst)
	await get_tree().physics_frame
	await get_tree().process_frame
	var t_load := _ms(t0)

	# Optional: how many rectangles a merge of the solid tiles needs, once cut at the quadrant
	# borders (about what Godot's per-quadrant merge produces) and once over the whole layer.
	var quad_rects := 0
	var merged_polys := 0
	var t_merge := 0.0
	if merge > 0:
		t0 = Time.get_ticks_usec()
		for layer in nodes:
			quad_rects += _count_rects(layer, quadrant)
			merged_polys += _count_rects(layer, 0)
		t_merge = _ms(t0)

	print("RESULT layers=%d side=%d quadrant=%d solid_cells=%d | tileset=%.1f fill=%.1f enter_tree+first_update=%.1f edit2000=%.1f frame=%.3f save=%.1f (%.0f KiB) load+first_update=%.1f | active_bodies=%d mem_MiB=%.0f | quadrant_rects=%d full_rects=%d merge_ms=%.1f" % [layers, side, quadrant, solid_cells, t_tileset, t_fill, t_enter, t_edit, frame_ms, t_save, size_kb, t_load, bodies, mem, quad_rects, merged_polys, t_merge])
	get_tree().quit()
