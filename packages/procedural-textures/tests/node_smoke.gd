extends RefCounted
## Renders every node of the library once with its default inputs and checks that the
## generated GLSL compiles and gives a picture. Prints one line per node that fails.

static func run(tree : SceneTree, only : Array = [], size : int = 64) -> Dictionary:
	var names : Array = mm_loader.get_generator_list()
	var failed : Array = []
	var skipped : Array = []
	var with_inputs : Array = []
	var ok : int = 0
	for n in names:
		if not only.is_empty() and not (n in only):
			continue
		var data : Dictionary = mm_loader.get_predefined(n)
		if data == null or data.is_empty():
			continue
		# Material export nodes and graph helpers have no image output of their own.
		if data.get("type", "") == "material_export" or data.has("export"):
			skipped.push_back(n)
			continue
		# Nodes expect to live inside a graph.
		var graph : MMGenBase = await mm_loader.create_gen({ nodes = [ { name = "n", type = n, node_position = { x = 0, y = 0 } } ], connections = [], type = "graph", name = "smoke" })
		if graph == null or graph.get_node_or_null("n") == null:
			failed.push_back([n, "cannot create"])
			continue
		mm_renderer.add_child(graph)
		var gen : MMGenBase = graph.get_node("n")
		var outputs : Array = gen.get_output_defs()
		if outputs.is_empty():
			skipped.push_back(n)
			graph.queue_free()
			continue
		await TextureGraphs.wait_idle()
		var image : Image = await _render(gen, size)
		if image == null:
			# Some nodes only make sense with connected inputs: retry with a noise on every input.
			await TextureGraphs.wait_idle()
			graph.queue_free()
			var nodes : Array = [ { name = "n", type = n, node_position = { x = 0, y = 0 } }, { name = "src", type = "perlin", node_position = { x = 0, y = 0 } } ]
			var connections : Array = []
			for i in outputs.size() * 0 + gen.get_input_defs().size():
				connections.push_back({ from = "src", from_port = 0, to = "n", to_port = i })
			graph = await mm_loader.create_gen({ nodes = nodes, connections = connections, type = "graph", name = "smoke" })
			mm_renderer.add_child(graph)
			await TextureGraphs.wait_idle()
			image = await _render(graph.get_node("n"), size)
			if image != null:
				with_inputs.push_back(n)
		if image == null:
			failed.push_back([n, "no image"])
		else:
			ok += 1
		await TextureGraphs.wait_idle()
		graph.queue_free()
		await tree.process_frame
	return { ok = ok, failed = failed, skipped = skipped, with_inputs = with_inputs }

static func _render(gen : MMGenBase, size : int) -> Image:
	var texture : MMTexture = await gen.render_output_to_texture(0, Vector2i(size, size))
	var t : Texture2D = await texture.get_texture()
	if t == null:
		return null
	var image : Image = t.get_image()
	if image == null or image.get_width() != size:
		return null
	return image
