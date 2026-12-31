@tool
extends EditorPlugin

func _enter_tree():
	var t := Timer.new()
	t.wait_time = 4.0
	t.one_shot = true
	add_child(t)
	t.timeout.connect(_go)
	t.start()

func _go():
	var rule := TileRule.new()
	rule.neighbors = PackedInt32Array([2, 1, 0, 1, 1, 0, 1, 0])
	rule.rule_transform = TileRule.TRANSFORM_ROTATED
	rule.outputs = [Vector4i(0, 1, 0, 0)]
	EditorInterface.inspect_object(rule)
	await get_tree().create_timer(1.5).timeout
	var base := EditorInterface.get_base_control()
	# Find the grid buttons of the neighbor editor: Buttons inside a GridContainer with 3 columns.
	var grid: GridContainer = null
	for g in base.find_children("*", "GridContainer", true, false):
		if g.columns == 3 and g.get_child_count() == 9:
			grid = g
	print("grid found: ", grid != null)
	var ok := grid != null
	if grid:
		# Index 0 is the top left square: currently NOT_THIS (2). Click -> 0 (any).
		var first: Button = grid.get_child(0)
		first.pressed.emit()
		await get_tree().create_timer(0.3).timeout
		print("after click: ", rule.neighbors)
		ok = ok and rule.neighbors[0] == 0
		# Square index 2 in the grid is top right (neighbor 2): any (0) -> this (1).
		(grid.get_child(2) as Button).pressed.emit()
		await get_tree().create_timer(0.3).timeout
		print("after second click: ", rule.neighbors)
		ok = ok and rule.neighbors[2] == 1
		# Grid child 5 is neighbor 4 (right): this (1) -> not this (2).
		(grid.get_child(5) as Button).pressed.emit()
		await get_tree().create_timer(0.3).timeout
		print("after third click: ", rule.neighbors)
		ok = ok and rule.neighbors[4] == 2
	await get_tree().create_timer(0.8).timeout
	base.get_viewport().get_texture().get_image().save_png("/tmp/rule_tiles_inspector.png")
	print("RESULT ", "PASS" if ok else "FAIL")
	get_tree().quit()
