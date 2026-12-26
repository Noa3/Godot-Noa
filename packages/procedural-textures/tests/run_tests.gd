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
		args = PackedStringArray(["nodes", "examples", "queue", "cache", "determinism", "tiling", "minified"])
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
	print("TESTS DONE, failures: ", failures)
	get_tree().quit(1 if failures > 0 else 0)

## Nodes that cannot render alone (3D or mesh nodes, helper nodes); see docs/godot-noa/PROCEDURAL_TEXTURES.md.
const KNOWN_STANDALONE_FAILURES : Array = ["brush_triplanar", "mesh_3d", "sdf3d_bend", "twist", "bricks_nontileable", "fast_blur_shader"]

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
func test_tiling() -> int:
	var failures : int = 0
	for g in _example_graphs():
		var r : TextureGraphResult = await TextureGraphs.generate_now(g, 0, true)
		if r == null or not r.images.has("albedo"):
			continue
		var image : Image = r.images.albedo
		var w : int = image.get_width()
		var inner : float = 0.0
		var border : float = 0.0
		for y in range(0, w, 3):
			for x_pair in [[w / 2, w / 2 + 1], [w / 4, w / 4 + 1], [3 * w / 4, 3 * w / 4 + 1]]:
				inner += _diff(image.get_pixel(x_pair[0], y), image.get_pixel(x_pair[1], y))
			border += 3.0 * _diff(image.get_pixel(w - 1, y), image.get_pixel(0, y))
		var ratio : float = border / maxf(inner, 0.0001)
		var verdict : String = "ok" if ratio < 2.5 else "SEAM"
		print("  tiling %s: border/inner step ratio %.2f %s" % [g.recipe_path.get_file(), ratio, verdict])
		if ratio >= 2.5:
			failures += 1
	return failures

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
