extends Node
## Test runner. Pass tests after "--": nodes, examples, queue, cache, determinism.
## Example: godot --path . -- nodes examples

const ExampleDir : String = "res://addons/noa_textures/examples"

func _ready() -> void:
	# Nothing here needs a drawn picture (the generator renders on its own device), so skip the
	# slow drawing on machines without a GPU. Remove this line to see frames while testing.
	RenderingServer.render_loop_enabled = false
	await get_tree().process_frame
	var args : PackedStringArray = OS.get_cmdline_user_args()
	if args.is_empty():
		args = PackedStringArray(["nodes", "examples", "queue", "cache", "determinism", "tiling", "minified", "contexts"])
	var failures : int = 0
	for a in args:
		match a:
			"nodes": failures += await test_nodes()
			"examples": failures += await test_examples()
			"queue": failures += await test_queue()
			"cache": failures += await test_cache()
			"determinism": failures += await test_determinism()
			"tiling": failures += await test_tiling()
			"minified": failures += await test_minified()
			"contexts": failures += await test_contexts()
			"oom": failures += await test_out_of_memory()
			"noshutdown": pass
	if not args.has("noshutdown"):
		failures += await test_shutdown()
	print("TESTS DONE, failures: ", failures)
	get_tree().quit(1 if failures > 0 else 0)

## A full graphics card: texture creation fails after a few textures. The graph must give null with
## one error, no flood, and the next graph (card free again) must work.
func test_out_of_memory() -> int:
	var graph : TextureGraph = TextureGraph.new()
	graph.recipe_path = ExampleDir.path_join("rusted_metal.ptex")
	graph.use_cache = false
	mm_renderer.test_fail_creation_after = 3
	var started : int = Time.get_ticks_msec()
	var failed : TextureGraphResult = await TextureGraphs.generate_now(graph, 128, true)
	var took : int = Time.get_ticks_msec() - started
	mm_renderer.test_fail_creation_after = -1
	var message : String = mm_renderer.failure
	var again : TextureGraphResult = await TextureGraphs.generate_now(graph, 128, true)
	var ok : bool = failed == null and not message.is_empty() and again != null
	print("out of memory: %s (first graph %s after %d ms, message '%s', next graph %s)" % ["ok" if ok else "FAIL", "gave null" if failed == null else "RENDERED", took, message.left(60), "ok" if again != null else "FAILED"])
	return 0 if ok else 1

## Ends the generator like a game does before it quits (see TextureGraphs.shutdown). Run the tests with
## "noshutdown" to leave the device alone, for comparing exit codes. A second call and a request
## afterwards must be harmless.
func test_shutdown() -> int:
	var failures : int = 0
	var graph : TextureGraph = TextureGraph.new()
	graph.recipe_path = ExampleDir.path_join("tiles.ptex")
	graph.use_cache = false
	var late : TextureGraph = TextureGraph.new()
	late.recipe_path = ExampleDir.path_join("wood.ptex")
	late.use_cache = false
	var before : TextureGraphResult = await TextureGraphs.generate_now(graph, 64, true)
	await TextureGraphs.shutdown()
	await TextureGraphs.shutdown()
	var after : TextureGraphResult = await TextureGraphs.generate_now(late, 64, true)
	var queued : TextureGraphs.Request = TextureGraphs.request(late, 0, 64)
	var queued_result : TextureGraphResult = await queued.wait()
	var ok : bool = before != null and after == null and queued_result == null and TextureGraphs.is_shut_down
	print("shutdown: %s (result before: %s, result after: %s, queue: %d)" % ["ok" if ok else "FAIL", before != null, after != null, TextureGraphs.get_queue_size()])
	TextureGraphs.cancel_all()
	return 0 if ok else 1

## Nodes that cannot render alone: fast_blur_shader is a helper that only works inside fast_blur, the
## two 3D nodes need a shape in front and a ray marcher behind them (they are tested in test_contexts).
const KNOWN_STANDALONE_FAILURES : Array = ["fast_blur_shader", "sdf3d_bend", "twist"]

func test_nodes() -> int:
	var started : int = Time.get_ticks_msec()
	var result : Dictionary = await preload("res://tests/node_smoke.gd").run(get_tree())
	print("nodes: %d ok (%d of them only with connected inputs), %d skipped, %d failed (%d s)" % [result.ok, result.with_inputs.size(), result.skipped.size(), result.failed.size(), (Time.get_ticks_msec() - started) / 1000])
	print("  needs connected inputs: ", ", ".join(result.with_inputs))
	var unexpected : int = 0
	for f in result.failed:
		if f[0] in KNOWN_STANDALONE_FAILURES:
			print("  known: ", f[0])
		else:
			print("  FAIL ", f[0], ": ", f[1])
			unexpected += 1
	return unexpected

func _example_graphs() -> Array:
	var graphs : Array = []
	var dir : DirAccess = DirAccess.open(ExampleDir)
	if dir == null:
		return graphs
	for f in dir.get_files():
		if f.get_extension() == "ptex":
			var g : TextureGraph = TextureGraph.new()
			g.recipe_path = ExampleDir.path_join(f)
			g.size_log2 = 8
			g.use_cache = false
			graphs.push_back(g)
	return graphs

func test_examples() -> int:
	var failures : int = 0
	for g in _example_graphs():
		var t0 : int = Time.get_ticks_msec()
		var r : TextureGraphResult = await g.generate()
		if r == null or r.textures.is_empty():
			print("  FAIL ", g.recipe_path)
			failures += 1
			continue
		print("  %s: %s, %d ms" % [g.recipe_path.get_file(), ",".join(r.textures.keys()), Time.get_ticks_msec() - t0])
	return failures

func test_queue() -> int:
	var graphs : Array = _example_graphs()
	if graphs.size() < 3:
		return 1
	var order : Array = []
	var requests : Array = []
	for i in 3:
		var r = TextureGraphs.request(graphs[i], i)   # priorities 0, 1, 2
		requests.push_back(r)
		r.completed.connect(func(_res): order.push_back(i))
	var cancelled = TextureGraphs.request(graphs[0], -5)
	cancelled.cancel()
	for r in requests:
		await r.wait()
	print("queue: finished in order ", order, " (expect 2,1,0 after the first one that started at once)")
	return 0 if (cancelled.state == TextureGraphs.RequestState.CANCELLED and order.size() == 3) else 1

func test_cache() -> int:
	var g : TextureGraph = _example_graphs()[0]
	g.use_cache = true
	TextureGraphCache.clear_all()
	var first : TextureGraphResult = await g.generate()
	var second : TextureGraphResult = await g.generate()
	print("cache: first %d ms (cached %s), second %d ms (cached %s)" % [first.generation_msec, first.from_cache, second.generation_msec, second.from_cache])
	return 0 if (second.from_cache and not first.from_cache) else 1

func test_determinism() -> int:
	var g : TextureGraph = _example_graphs()[0]
	var a : TextureGraphResult = await TextureGraphs.generate_now(g, 0, true)
	var b : TextureGraphResult = await TextureGraphs.generate_now(g, 0, true)
	var same : bool = true
	for c in a.images.keys():
		var ha : int = hash(a.images[c].get_data())
		var hb : int = hash(b.images[c].get_data())
		print("determinism: %s hash %d %s" % [c, ha, "same" if ha == hb else "DIFFERENT"])
		same = same and ha == hb
	return 0 if same else 1

## Seamless tiling: the step across the wrapped border must look like the steps inside the picture.
## A texture tiles when the step across the wrap-around edge is no bigger than the steps inside the
## picture. Every pixel of both edges is compared (albedo and normal, both directions).
## The reference is the mean of the largest tenth of the inner steps (one value per row or column):
## a line or plank joint that lies exactly on the border makes that step big without being a seam,
## because the same step exists wherever such a line lies inside the picture.
## Below MIN_VISIBLE_SEAM (about one level of 255 per channel) nothing is called a seam.
const MIN_VISIBLE_SEAM : float = 0.012

func test_tiling() -> int:
	var failures : int = 0
	for g in _example_graphs():
		var r : TextureGraphResult = await TextureGraphs.generate_now(g, 0, true)
		if r == null:
			continue
		for channel in ["albedo", "normal"]:
			if not r.images.has(channel):
				continue
			var image : Image = r.images[channel]
			var w : int = image.get_width()
			var h : int = image.get_height()
			for axis in 2:
				var n : int = w if axis == 0 else h      # pixels along the direction that wraps
				var m : int = h if axis == 0 else w
				var steps : PackedFloat32Array = PackedFloat32Array()
				steps.resize(n - 1)
				var border : float = 0.0
				for i in range(0, m, 2):
					for j in n - 1:
						steps[j] += _diff(_px(image, axis, j, i), _px(image, axis, j + 1, i))
					border += _diff(_px(image, axis, 0, i), _px(image, axis, n - 1, i))
				var lines : float = float((m + 1) / 2)
				border /= lines
				for j in n - 1:
					steps[j] /= lines
				steps.sort()
				var top : int = maxi(1, (n - 1) / 10)
				var reference : float = 0.0
				for j in top:
					reference += steps[n - 2 - j]
				reference /= float(top)
				var seam : bool = border > maxf(1.5 * reference, MIN_VISIBLE_SEAM)
				print("  tiling %s %s %s: border step %.4f, biggest inner steps %.4f %s" % [g.recipe_path.get_file(), channel, "x" if axis == 0 else "y", border, reference, "SEAM" if seam else "ok"])
				if seam:
					failures += 1
	return failures

static func _px(image : Image, axis : int, along : int, across : int) -> Color:
	return image.get_pixel(along, across) if axis == 0 else image.get_pixel(across, along)

static func _diff(a : Color, b : Color) -> float:
	return absf(a.r - b.r) + absf(a.g - b.g) + absf(a.b - b.b)

## The export writes recipes and node files without white space and without the material export
## templates. The picture must stay the same, bit for bit.
func test_minified() -> int:
	var g : TextureGraph = _example_graphs()[0]
	var original : TextureGraphResult = await TextureGraphs.generate_now(g, 0, true)
	var folder : String = "user://minified_nodes"
	DirAccess.make_dir_recursive_absolute(folder)
	var before : int = 0
	var after : int = 0
	for f in DirAccess.get_files_at("res://addons/noa_textures/nodes"):
		if f.get_extension() != "mmg":
			continue
		var text : String = FileAccess.get_file_as_string("res://addons/noa_textures/nodes/" + f)
		var mini : String = TextureGraphMinifier.minify(text, f.get_basename())
		before += text.length()
		after += mini.length()
		var out : FileAccess = FileAccess.open(folder.path_join(f), FileAccess.WRITE)
		out.store_string(mini)
	var recipe_text : String = TextureGraphMinifier.minify(g.get_recipe_text())
	var g2 : TextureGraph = TextureGraph.new()
	g2.recipe_text = recipe_text
	g2.size_log2 = g.size_log2
	g2.use_cache = false
	MMPaths.nodes_path_override = folder
	mm_loader.update_predefined_generators()
	var mini_result : TextureGraphResult = await TextureGraphs.generate_now(g2, 0, true)
	MMPaths.nodes_path_override = ""
	mm_loader.update_predefined_generators()
	var same : bool = true
	for c in original.images.keys():
		same = same and mini_result.images.has(c) and hash(original.images[c].get_data()) == hash(mini_result.images[c].get_data())
	print("minified: node library %d -> %d bytes, picture identical: %s" % [before, after, same])
	return 0 if same else 1

## Nodes that need other nodes around them: render each chain once and check the picture is not empty.
func test_contexts() -> int:
	var failures : int = 0
	var chains : Dictionary = {
		"twist": ["sdf3d_sphere", "twist", "sdf3d_color", "raymarching"],
		"sdf3d_bend": ["sdf3d_sphere", "sdf3d_color", "sdf3d_bend", "raymarching"],
	}
	for name in chains:
		var types : Array = chains[name]
		var nodes : Array = []
		var connections : Array = []
		for i in types.size():
			nodes.push_back({ name = "n%d" % i, type = types[i], node_position = { x = 0, y = 0 } })
			if i > 0:
				connections.push_back({ from = "n%d" % (i - 1), from_port = 0, to = "n%d" % i, to_port = 0 })
		var graph : MMGenBase = await mm_loader.create_gen({ nodes = nodes, connections = connections, type = "graph", name = "ctx" })
		mm_renderer.add_child(graph)
		await TextureGraphs.wait_idle()
		var texture : MMTexture = await graph.get_node("n%d" % (types.size() - 1)).render_output_to_texture(0, Vector2i(64, 64))
		var t : Texture2D = await texture.get_texture()
		var image : Image = t.get_image() if t != null else null
		var distinct : Dictionary = {}
		if image != null:
			for y in range(0, 64, 4):
				for x in range(0, 64, 4):
					distinct[image.get_pixel(x, y).to_html()] = true
		if distinct.size() < 4:
			print("  FAIL context ", name, ": picture has ", distinct.size(), " colours")
			failures += 1
		else:
			print("  context ", name, ": ok (", distinct.size(), " colours)")
		await TextureGraphs.wait_idle()
		graph.queue_free()
		await get_tree().process_frame
	return failures
