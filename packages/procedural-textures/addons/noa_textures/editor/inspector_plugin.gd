@tool
extends EditorInspectorPlugin
## Adds "Preview" and "Bake" buttons to TextureGraph resources in the inspector.

## Set by the plugin: opens a .ptex file in the texture graph editor.
var open_graph_editor : Callable

func _can_handle(object : Object) -> bool:
	return object is TextureGraph

func _parse_begin(object : Object) -> void:
	var graph : TextureGraph = object
	var box : VBoxContainer = VBoxContainer.new()
	var buttons : HBoxContainer = HBoxContainer.new()
	var preview : Button = Button.new()
	preview.text = "Preview"
	var bake : Button = Button.new()
	bake.text = "Bake to files"
	bake.tooltip_text = "Writes the textures as image files next to the recipe, so the game can load them instead of generating them."
	buttons.add_child(preview)
	buttons.add_child(bake)
	if open_graph_editor.is_valid() and graph.recipe_path.ends_with(".ptex"):
		var open : Button = Button.new()
		open.text = "Open in graph editor"
		open.pressed.connect(func(): open_graph_editor.call(graph.recipe_path))
		buttons.add_child(open)
	box.add_child(buttons)
	var row : HBoxContainer = HBoxContainer.new()
	box.add_child(row)
	var status : Label = Label.new()
	box.add_child(status)
	add_custom_control(box)

	preview.pressed.connect(func() -> void:
		status.text = "Generating in the background..."
		var request = TextureGraphs.request(graph, 100, 256)
		var result : TextureGraphResult = await request.wait()
		for c in row.get_children():
			c.queue_free()
		if result == null:
			status.text = "Generation failed, see the Output panel."
			return
		status.text = "%d x %d, %d ms" % [result.size, result.size, result.generation_msec]
		for channel in result.textures.keys():
			var rect : TextureRect = TextureRect.new()
			rect.texture = result.textures[channel]
			rect.custom_minimum_size = Vector2(96, 96)
			rect.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
			rect.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
			rect.tooltip_text = channel
			row.add_child(rect)
	)
	bake.pressed.connect(func() -> void:
		var base : String = graph.recipe_path.get_basename() if not graph.recipe_path.is_empty() else graph.resource_path.get_basename()
		if base.is_empty():
			status.text = "Save the resource first."
			return
		status.text = "Baking..."
		var paths : PackedStringArray = await graph.bake_to_files(base)
		EditorInterface.get_resource_filesystem().scan()
		status.text = "Wrote %d file(s). Set 'Baked folder' to use them." % paths.size()
	)
