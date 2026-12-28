extends Node2D
# Checks TileRule, TileRuleSet and TileRuleResolver. Prints RESULT PASS or RESULT FAIL.
# Run with a display to include the rendering check of rotated tiles; headless skips that part.

const FH := TileSetAtlasSource.TRANSFORM_FLIP_H
const FV := TileSetAtlasSource.TRANSFORM_FLIP_V
const FT := TileSetAtlasSource.TRANSFORM_TRANSPOSE

var ok := true

func check(cond: bool, what: String) -> void:
	if not cond:
		ok = false
		print("FAIL: ", what)

func make_tileset() -> TileSet:
	# 4 x 4 tiles of 16 px. Every tile has a red 6 x 6 block in its top left corner so that
	# rotation and mirroring can be seen; the rest is a colour per tile.
	var img := Image.create(64, 64, false, Image.FORMAT_RGBA8)
	for ty in 4:
		for tx in 4:
			img.fill_rect(Rect2i(tx * 16, ty * 16, 16, 16), Color.from_hsv((tx + ty * 4) / 16.0, 0.4, 0.9))
			img.fill_rect(Rect2i(tx * 16, ty * 16, 6, 6), Color.RED)
	var ts := TileSet.new()
	ts.tile_size = Vector2i(16, 16)
	var src := TileSetAtlasSource.new()
	src.texture = ImageTexture.create_from_image(img)
	src.texture_region_size = Vector2i(16, 16)
	for ty in 4:
		for tx in 4:
			src.create_tile(Vector2i(tx, ty))
	ts.add_source(src)
	return ts

func rule(pattern: Array, transform: int, outputs: Array, mode := TileRule.OUTPUT_SINGLE) -> TileRule:
	var r := TileRule.new()
	r.neighbors = PackedInt32Array(pattern)
	r.rule_transform = transform
	r.outputs = outputs
	r.output_mode = mode
	return r

func make_rule_set() -> TileRuleSet:
	var A := TileRule.NEIGHBOR_ANY
	var T := TileRule.NEIGHBOR_THIS
	var N := TileRule.NEIGHBOR_NOT_THIS
	# Neighbor order: top left, top, top right, left, right, bottom left, bottom, bottom right.
	var set := TileRuleSet.new()
	set.default_tile = Vector4i(0, 2, 2, 0)
	set.rules = [
		rule([T, T, T, T, T, T, T, T], TileRule.TRANSFORM_FIXED, [Vector4i(0, 1, 1, 0), Vector4i(0, 0, 1, 0), Vector4i(0, 2, 1, 0)], TileRule.OUTPUT_RANDOM),
		rule([N, T, A, T, T, A, T, A], TileRule.TRANSFORM_ROTATED, [Vector4i(0, 2, 0, 0)]), # Inner corner.
		rule([A, N, A, T, T, A, T, A], TileRule.TRANSFORM_ROTATED, [Vector4i(0, 1, 0, 0)]), # Edge.
		rule([A, N, A, N, T, A, T, A], TileRule.TRANSFORM_ROTATED, [Vector4i(0, 0, 0, 0)]), # Outer corner.
		rule([A, N, A, T, N, A, N, A], TileRule.TRANSFORM_MIRROR_X, [Vector4i(0, 3, 0, 0)]), # End cap.
	]
	return set

func tile_at(layer: TileMapLayer, c: Vector2i) -> Vector3i:
	return Vector3i(layer.get_cell_atlas_coords(c).x, layer.get_cell_atlas_coords(c).y, layer.get_cell_alternative_tile(c))

func paint_block(layer: TileMapLayer, rect: Rect2i) -> void:
	for y in range(rect.position.y, rect.end.y):
		for x in range(rect.position.x, rect.end.x):
			layer.set_cell(Vector2i(x, y), 0, Vector2i(2, 2), 0)

func _ready() -> void:
	var ts := make_tileset()
	var rule_set := make_rule_set()
	var layer := TileMapLayer.new()
	layer.tile_set = ts
	layer.navigation_enabled = false
	add_child(layer)
	var resolver := TileRuleResolver.new()
	resolver.rule_sets = [rule_set]
	layer.add_child(resolver)
	await get_tree().process_frame

	# A: a 5 x 5 block painted with the default tile.
	paint_block(layer, Rect2i(0, 0, 5, 5))
	await get_tree().process_frame
	await get_tree().process_frame
	var center := tile_at(layer, Vector2i(2, 2))
	check(center.z == 0 and [Vector2i(1, 1), Vector2i(0, 1), Vector2i(2, 1)].has(Vector2i(center.x, center.y)), "center is one of the random centers: %s" % center)
	check(tile_at(layer, Vector2i(2, 0)) == Vector3i(1, 0, 0), "top edge: %s" % tile_at(layer, Vector2i(2, 0)))
	check(tile_at(layer, Vector2i(2, 4)) == Vector3i(1, 0, FH | FV), "bottom edge: %s" % tile_at(layer, Vector2i(2, 4)))
	check(tile_at(layer, Vector2i(4, 2)) == Vector3i(1, 0, FT | FH), "right edge: %s" % tile_at(layer, Vector2i(4, 2)))
	check(tile_at(layer, Vector2i(0, 2)) == Vector3i(1, 0, FT | FV), "left edge: %s" % tile_at(layer, Vector2i(0, 2)))
	check(tile_at(layer, Vector2i(0, 0)) == Vector3i(0, 0, 0), "top left corner: %s" % tile_at(layer, Vector2i(0, 0)))
	check(tile_at(layer, Vector2i(4, 0)) == Vector3i(0, 0, FT | FH), "top right corner: %s" % tile_at(layer, Vector2i(4, 0)))
	check(tile_at(layer, Vector2i(4, 4)) == Vector3i(0, 0, FH | FV), "bottom right corner: %s" % tile_at(layer, Vector2i(4, 4)))
	check(tile_at(layer, Vector2i(0, 4)) == Vector3i(0, 0, FT | FV), "bottom left corner: %s" % tile_at(layer, Vector2i(0, 4)))

	# B: removing a cell updates the neighbors around the hole.
	layer.erase_cell(Vector2i(2, 2))
	await get_tree().process_frame
	await get_tree().process_frame
	check(tile_at(layer, Vector2i(2, 1)) == Vector3i(1, 0, FH | FV), "edge above the hole: %s" % tile_at(layer, Vector2i(2, 1)))
	check(tile_at(layer, Vector2i(1, 2)) == Vector3i(1, 0, FT | FH), "edge left of the hole: %s" % tile_at(layer, Vector2i(1, 2)))
	check(tile_at(layer, Vector2i(1, 1)) == Vector3i(2, 0, FH | FV), "inner corner diagonal to the hole: %s" % tile_at(layer, Vector2i(1, 1)))
	layer.set_cell(Vector2i(2, 2), 0, Vector2i(2, 2), 0)
	await get_tree().process_frame
	await get_tree().process_frame
	check(tile_at(layer, Vector2i(2, 1)) == Vector3i(1, 1, 0) or tile_at(layer, Vector2i(2, 1)).z == 0, "refilled hole heals the neighbors: %s" % tile_at(layer, Vector2i(2, 1)))

	# C: stable. Nothing changes when resolving again.
	check(resolver.resolve_all() == 0, "resolve_all changes nothing when settled")
	check(rule_set.apply(layer) == 0, "apply changes nothing when settled")

	# D: a strip of 4 cells ends in end caps (mirrored for the left one).
	for x in 4:
		layer.set_cell(Vector2i(x, 8), 0, Vector2i(2, 2), 0)
	await get_tree().process_frame
	await get_tree().process_frame
	check(tile_at(layer, Vector2i(0, 8)) == Vector3i(3, 0, FH), "left end cap mirrored: %s" % tile_at(layer, Vector2i(0, 8)))
	check(tile_at(layer, Vector2i(3, 8)) == Vector3i(3, 0, 0), "right end cap: %s" % tile_at(layer, Vector2i(3, 8)))
	check(tile_at(layer, Vector2i(1, 8)) == Vector3i(2, 2, 0), "middle of the strip falls back to the default tile: %s" % tile_at(layer, Vector2i(1, 8)))

	# E: random output varies, is stable, and changes with the seed.
	paint_block(layer, Rect2i(20, 0, 30, 30))
	await get_tree().process_frame
	await get_tree().process_frame
	var seen := {}
	for y in range(2, 28):
		for x in range(22, 48):
			seen[Vector2i(layer.get_cell_atlas_coords(Vector2i(x, y)))] = true
	check(seen.size() == 3, "random centers use all 3 outputs: %s" % [seen.keys()])
	check(resolver.resolve_all() == 0, "random output is stable")
	rule_set.seed = 7
	await get_tree().process_frame
	await get_tree().process_frame
	check(resolver.resolve_all() == 0, "settled after the seed changed (resolver already updated by itself)")
	var changed_by_seed := 0
	rule_set.seed = 11
	changed_by_seed = resolver.resolve_all()
	check(changed_by_seed > 0, "another seed picks other variants (%d cells changed)" % changed_by_seed)

	# F: scene round trip.
	var holder := Node2D.new()
	var layer2 := TileMapLayer.new()
	layer2.name = "Layer"
	layer2.tile_set = ts
	holder.add_child(layer2)
	layer2.owner = holder
	var resolver2 := TileRuleResolver.new()
	resolver2.name = "Resolver"
	resolver2.rule_sets = [rule_set]
	layer2.add_child(resolver2)
	resolver2.owner = holder
	var packed := PackedScene.new()
	check(packed.pack(holder) == OK, "pack")
	check(ResourceSaver.save(packed, "user://rules.tscn") == OK, "save")
	var loaded: PackedScene = ResourceLoader.load("user://rules.tscn", "", ResourceLoader.CACHE_MODE_IGNORE)
	var inst := loaded.instantiate()
	var rs2: TileRuleSet = inst.get_node("Layer/Resolver").rule_sets[0]
	check(rs2.rules.size() == 5 and rs2.default_tile == Vector4i(0, 2, 2, 0), "rule set survives saving")
	check(rs2.rules[0].outputs.size() == 3 and rs2.rules[0].output_mode == TileRule.OUTPUT_RANDOM, "random rule survives saving")
	check(rs2.rules[1].neighbors == PackedInt32Array([2, 1, 0, 1, 1, 0, 1, 0]) and rs2.rules[1].rule_transform == TileRule.TRANSFORM_ROTATED, "neighbors and transform survive saving")
	holder.free()
	inst.free()

	# G: do the flip and transpose flags turn a tile the way the rules assume (clockwise)?
	if DisplayServer.get_name() != "headless":
		var probe := TileMapLayer.new()
		probe.tile_set = ts
		probe.navigation_enabled = false
		probe.position = Vector2(200, 100)
		add_child(probe)
		probe.set_cell(Vector2i(0, 0), 0, Vector2i(3, 3), 0)
		probe.set_cell(Vector2i(1, 0), 0, Vector2i(3, 3), FT | FH)
		probe.set_cell(Vector2i(2, 0), 0, Vector2i(3, 3), FH | FV)
		probe.set_cell(Vector2i(3, 0), 0, Vector2i(3, 3), FT | FV)
		for i in 4:
			await get_tree().process_frame
		var img := get_viewport().get_texture().get_image()
		# Where the red block must be inside each 16 px cell: top left, top right, bottom right, bottom left.
		var spots := [Vector2i(2, 2), Vector2i(13, 2), Vector2i(13, 13), Vector2i(2, 13)]
		var names := ["not turned", "turned clockwise", "turned 180 degrees", "turned counter clockwise"]
		for i in 4:
			for j in 4:
				var p: Vector2i = Vector2i(200 + i * 16, 100) + spots[j]
				var is_red := img.get_pixelv(p).is_equal_approx(Color.RED)
				check(is_red == (i == j), "flags of cell %d (%s): red at spot %d is %s" % [i, names[i], j, is_red])
	else:
		print("(headless: rendering check skipped)")

	print("RESULT ", "PASS" if ok else "FAIL")
	get_tree().quit()
