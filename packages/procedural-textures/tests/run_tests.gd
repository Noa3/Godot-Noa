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
		args = PackedStringArray(["nodes", "examples", "queue", "cache", "determinism", "tiling", "minified", "contexts", "normals", "params"])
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
			"normals": failures += await test_normals()
			"params": failures += await test_parameters()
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

# ---- normal map nodes and the texture input ----

## Renders output `port` of node `out` of a small graph and returns the picture.
func _render_graph(nodes : Array, connections : Array, out : String, port : int = 0, size : int = 128) -> Image:
	var graph : MMGenBase = await mm_loader.create_gen({ nodes = nodes, connections = connections, type = "graph", name = "t" })
	mm_renderer.add_child(graph)
	await TextureGraphs.wait_idle()
	var texture : MMTexture = await graph.get_node(out).render_output_to_texture(port, Vector2i(size, size))
	var t : Texture2D = await texture.get_texture()
	var image : Image = t.get_image() if t != null else null
	await TextureGraphs.wait_idle()
	graph.queue_free()
	await get_tree().process_frame
	return image

static func _n(name : String, type : String, parameters : Dictionary = {}) -> Dictionary:
	return { name = name, type = type, parameters = parameters, node_position = { x = 0, y = 0 } }

static func _c(from : String, to : String, to_port : int = 0, from_port : int = 0) -> Dictionary:
	return { from = from, from_port = from_port, to = to, to_port = to_port }

## Largest difference of any channel between two pictures, 0..1.
static func _max_diff(a : Image, b : Image) -> float:
	var worst : float = 0.0
	for y in a.get_height():
		for x in a.get_width():
			var p : Color = a.get_pixel(x, y)
			var q : Color = b.get_pixel(x, y)
			worst = maxf(worst, maxf(absf(p.r - q.r), maxf(absf(p.g - q.g), absf(p.b - q.b))))
	return worst

func _expect(ok : bool, text : String) -> int:
	print("  %s: %s" % ["ok" if ok else "FAIL", text])
	return 0 if ok else 1

func test_normals() -> int:
	var failures : int = 0
	var size : int = 128
	# A normal map in the usual file form (OpenGL), made by the graph itself: perlin -> normal map -> Material output.
	var base_nodes : Array = [ _n("noise", "perlin", { scale_x = 4, scale_y = 4, iterations = 4, persistence = 0.6 }), _n("nm", "normal_map", { param0 = 7, param1 = 1.0, param2 = 0, param4 = 1 }), _n("Material", "material", { size = 7 }) ]
	var base_links : Array = [ _c("noise", "nm"), _c("nm", "Material", 4) ]
	var gl : Image = await _render_graph(base_nodes, base_links, "Material", 3, size)   # output 3 = normal, OpenGL
	failures += _expect(gl != null and gl.get_pixel(5, 5).b > 0.5, "reference normal map made (blue is up)")
	if gl == null:
		return failures + 1
	gl.convert(Image.FORMAT_RGBA8)
	# the same picture as DirectX (green flipped) and as a two-channel file (blue dropped)
	var dx : Image = gl.duplicate()
	var rg : Image = gl.duplicate()
	for y in size:
		for x in size:
			var c : Color = gl.get_pixel(x, y)
			dx.set_pixel(x, y, Color(c.r, 1.0 - c.g, c.b, 1.0))
			rg.set_pixel(x, y, Color(c.r, c.g, 0.0, 1.0))
	gl.save_png("user://t_normal_gl.png")
	dx.save_png("user://t_normal_dx.png")
	rg.save_png("user://t_normal_rg.png")

	# 1. Texture Input gives back the same normal map through the Material output.
	for case in [["user://t_normal_gl.png", 1, 0.012, "OpenGL file"], ["user://t_normal_dx.png", 2, 0.012, "DirectX file (green flipped back)"], ["user://t_normal_rg.png", 1, 0.03, "two-channel file (blue rebuilt)"]]:
		var out : Image = await _render_graph([ _n("in", "texture_input", { texture = case[0], kind = case[1], filter = false }), _n("Material", "material", { size = 7 }) ], [ _c("in", "Material", 4) ], "Material", 3, size)
		failures += _expect(out != null and _max_diff(out, gl) <= case[2], "texture input round trip, " + case[3] + (" (max diff %.3f)" % _max_diff(out, gl) if out != null else ""))
	# the hint when the name and the setting disagree
	var probe : MMGenProjectTexture = MMGenProjectTexture.new()
	probe.parameters = { texture = "res://a_dx.png", kind = 1 }
	failures += _expect(probe.get_hint().contains("DirectX"), "hint for a DirectX name read as OpenGL")
	probe.free()

	# 2. Strength: 1 keeps the map, 0 makes it flat
	var through : Array = [ _n("in", "texture_input", { texture = "user://t_normal_gl.png", kind = 1, filter = false }), _n("s", "normal_strength", { strength = 1.0 }), _n("Material", "material", { size = 7 }) ]
	var same : Image = await _render_graph(through, [ _c("in", "s"), _c("s", "Material", 4) ], "Material", 3, size)
	failures += _expect(same != null and _max_diff(same, gl) <= 0.015, "strength 1 keeps the map (diff %.3f)" % _max_diff(same, gl))
	through[1] = _n("s", "normal_strength", { strength = 0.0 })
	var flat : Image = await _render_graph(through, [ _c("in", "s"), _c("s", "Material", 4) ], "Material", 3, size)
	var flat_ok : bool = flat != null and absf(flat.get_pixel(40, 40).r - 0.5) < 0.01 and absf(flat.get_pixel(40, 40).g - 0.5) < 0.01 and flat.get_pixel(40, 40).b > 0.99
	failures += _expect(flat_ok, "strength 0 gives a flat map")

	# 3. Rotate: turning the normal map must give the same picture as turning the height before it is made into a normal map
	var by_height : Image = await _render_graph([ _n("noise", "perlin", { scale_x = 4, scale_y = 4, iterations = 4, persistence = 0.6 }), _n("r", "transform", { rotate = 90, repeat = true, scale_x = 1, scale_y = 1, translate_x = 0, translate_y = 0 }), _n("nm", "normal_map", { param0 = 7, param1 = 1.0, param2 = 0, param4 = 1 }), _n("Material", "material", { size = 7 }) ], [ _c("noise", "r"), _c("r", "nm"), _c("nm", "Material", 4) ], "Material", 3, size)
	var by_normal : Image = await _render_graph([ _n("noise", "perlin", { scale_x = 4, scale_y = 4, iterations = 4, persistence = 0.6 }), _n("nm", "normal_map", { param0 = 7, param1 = 1.0, param2 = 0, param4 = 1 }), _n("r", "normal_rotate", { angle = 90 }), _n("Material", "material", { size = 7 }) ], [ _c("noise", "nm"), _c("nm", "r"), _c("r", "Material", 4) ], "Material", 3, size)
	var turned : float = _max_diff(by_height, by_normal) if by_height != null and by_normal != null else 1.0
	failures += _expect(turned <= 0.06, "rotating the normal map equals rotating the height (diff %.3f)" % turned)

	# 4. Curvature: it must follow -laplacian(height): bright where the surface bulges out, dark where it sinks in
	var noise_nodes : Array = [ _n("noise", "perlin", { scale_x = 4, scale_y = 4, iterations = 3, persistence = 0.5 }), _n("nm", "normal_map", { param0 = 7, param1 = 1.0, param2 = 0, param4 = 1 }), _n("k", "normal_curvature", { size = 7, width = 2.0, strength = 4.0 }) ]
	var noise_links : Array = [ _c("noise", "nm"), _c("nm", "k") ]
	var height : Image = await _render_graph(noise_nodes, noise_links, "noise", 0, size)
	var both : Image = await _render_graph(noise_nodes, noise_links, "k", 0, size)
	var edges : Image = await _render_graph(noise_nodes, noise_links, "k", 1, size)
	var hollows : Image = await _render_graph(noise_nodes, noise_links, "k", 2, size)
	if height == null or both == null or edges == null or hollows == null:
		failures += _expect(false, "curvature renders")
	else:
		var xs : PackedFloat32Array = PackedFloat32Array()
		var ys : PackedFloat32Array = PackedFloat32Array()
		var split_ok : bool = true
		for y in range(3, size - 3, 2):
			for x in range(3, size - 3, 2):
				var h : float = height.get_pixel(x, y).r
				var lap : float = height.get_pixel(x + 2, y).r + height.get_pixel(x - 2, y).r + height.get_pixel(x, y + 2).r + height.get_pixel(x, y - 2).r - 4.0 * h
				xs.push_back(-lap)
				ys.push_back(both.get_pixel(x, y).r)
				# edges and hollows are the two halves of the same signal
				var e : float = edges.get_pixel(x, y).r
				var o : float = hollows.get_pixel(x, y).r
				if absf((e - o) * 0.5 + 0.5 - both.get_pixel(x, y).r) > 0.03 or (e > 0.01 and o > 0.01):
					split_ok = false
		var corr : float = _correlation(xs, ys)
		failures += _expect(corr > 0.6, "curvature follows the bulges of the height (correlation %.2f)" % corr)
		failures += _expect(split_ok, "edges and hollows are the two halves of the curvature")

	# 5. Blend (reoriented normal mapping): a flat layer changes nothing, opacity 0 changes nothing,
	# and a real layer on top does change the map
	var blend_in : Array = [ _n("base", "texture_input", { texture = "user://t_normal_gl.png", kind = 1, filter = false }), _n("noise", "perlin", { scale_x = 16, scale_y = 16, iterations = 2, persistence = 0.5 }), _n("detail", "normal_map", { param0 = 7, param1 = 0.5, param2 = 0, param4 = 1 }), _n("b", "normal_blend2", { amount1 = 1.0 }), _n("Material", "material", { size = 7 }) ]
	var blend_flat : Image = await _render_graph(blend_in, [ _c("base", "b", 0), _c("b", "Material", 4) ], "Material", 3, size)
	failures += _expect(blend_flat != null and _max_diff(blend_flat, gl) <= 0.015, "blending a flat layer keeps the base (diff %.3f)" % (_max_diff(blend_flat, gl) if blend_flat != null else 1.0))
	var blend_links : Array = [ _c("noise", "detail"), _c("base", "b", 0), _c("detail", "b", 1), _c("b", "Material", 4) ]
	var blend_real : Image = await _render_graph(blend_in, blend_links, "Material", 3, size)
	failures += _expect(blend_real != null and _max_diff(blend_real, gl) > 0.03, "blending a real layer changes the map")
	blend_in[3] = _n("b", "normal_blend2", { amount1 = 0.0 })
	var blend_zero : Image = await _render_graph(blend_in, blend_links, "Material", 3, size)
	failures += _expect(blend_zero != null and _max_diff(blend_zero, gl) <= 0.015, "opacity 0 keeps the base (diff %.3f)" % (_max_diff(blend_zero, gl) if blend_zero != null else 1.0))

	# 6. Normal map back to height (existing node): the result follows the original height. This is an
	# estimate (a normal map only holds the slope), so the bar is a correlation, not equality.
	var back_nodes : Array = [ _n("noise", "perlin", { scale_x = 4, scale_y = 4, iterations = 3, persistence = 0.5 }), _n("nm", "normal_map", { param0 = 7, param1 = 1.0, param2 = 0, param4 = 1 }), _n("h", "normal2height", { param0 = 7, param1 = 0.5, param2 = 10 }) ]
	var back_links : Array = [ _c("noise", "nm"), _c("nm", "h") ]
	var orig_h : Image = await _render_graph(back_nodes, back_links, "noise", 0, size)
	var back_h : Image = await _render_graph(back_nodes, back_links, "h", 0, size)
	if orig_h == null or back_h == null:
		failures += _expect(false, "normal to height renders")
	else:
		var hx : PackedFloat32Array = PackedFloat32Array()
		var hy : PackedFloat32Array = PackedFloat32Array()
		for y in range(0, size, 2):
			for x in range(0, size, 2):
				hx.push_back(orig_h.get_pixel(x, y).r)
				hy.push_back(back_h.get_pixel(x, y).r)
		var hc : float = _correlation(hx, hy)
		print("  normal to height: correlation with the original height %.2f" % hc)
		failures += _expect(hc > 0.5, "height rebuilt from the normal map follows the original (correlation %.2f)" % hc)

	# 7. Input pictures of a recipe: found (also in nested graphs) and part of the cache key
	var found : Dictionary = {}
	TextureGraph.collect_input_textures({ nodes = [ { type = "texture_input", parameters = { texture = "res://a.png" } }, { type = "graph", nodes = [ { type = "texture_input", parameters = { texture = "res://b.png" } } ] } ] }, found)
	failures += _expect(found.has("res://a.png") and found.has("res://b.png") and found.size() == 2, "input pictures are found in nested graphs")
	var key_graph : TextureGraph = TextureGraph.new()
	key_graph.recipe_text = JSON.stringify({ nodes = [ { type = "texture_input", parameters = { texture = "user://t_normal_gl.png" } } ] })
	var key_a : String = key_graph.get_cache_key(128)
	gl.save_png("user://t_normal_gl.png")
	var changed : Image = gl.duplicate()
	changed.set_pixel(0, 0, Color(1, 0, 0))
	changed.save_png("user://t_normal_gl.png")
	var key_b : String = key_graph.get_cache_key(128)
	gl.save_png("user://t_normal_gl.png")
	failures += _expect(key_a != key_b, "a changed input picture gives another cache key")

	# 8. The other nodes render
	for t in ["normal_roughness", "normal_to_ao"]:
		var img : Image = await _render_graph([ _n("in", "texture_input", { texture = "user://t_normal_gl.png", kind = 1 }), _n("n", t, {}) ], [ _c("in", "n") ], "n", 0, size)
		failures += _expect(img != null, t + " renders")
	return failures

## Exposed graph parameters: TextureGraph.parameters (by label) reach the node, the default stays when
## nothing is given, and the values are part of the cache key.
func test_parameters() -> int:
	var failures : int = 0
	var recipe : String = JSON.stringify({ type = "graph", name = "graph", label = "Graph",
		nodes = [
			_n("noise", "perlin", { scale_x = 4, scale_y = 4, iterations = 3, persistence = 0.5 }),
			_n("Material", "material", { size = 6 }),
			{ name = "gen_parameters", type = "remote", parameters = { param0 = 4 }, node_position = { x = 0, y = -300 },
				widgets = [ { name = "param0", label = "Grain", type = "linked_control", linked_widgets = [ { node = "noise", widget = "scale_x" } ] } ] },
		],
		connections = [ _c("noise", "Material") ] })
	var images : Dictionary = {}
	for case in [["default", {}], ["same as default", { "Grain": 4 }], ["fine", { "Grain": 14 }], ["by node path", { "noise/scale_x": 14 }]]:
		var g : TextureGraph = TextureGraph.new()
		g.recipe_text = recipe
		g.parameters = case[1]
		g.use_cache = false
		var r : TextureGraphResult = await TextureGraphs.generate_now(g, 64, true)
		images[case[0]] = r.images.get("albedo") if r != null else null
		failures += _expect(r != null and images[case[0]] != null, "renders with parameters %s" % str(case[1]))
	if images["default"] != null and images["same as default"] != null and images["fine"] != null and images["by node path"] != null:
		failures += _expect(_max_diff(images["default"], images["same as default"]) < 0.002, "a value equal to the default changes nothing")
		failures += _expect(_max_diff(images["default"], images["fine"]) > 0.05, "another value changes the picture")
		failures += _expect(_max_diff(images["fine"], images["by node path"]) < 0.002, "label and node/parameter path give the same picture")
	var a : TextureGraph = TextureGraph.new()
	a.recipe_text = recipe
	var key_default : String = a.get_cache_key(64)
	a.parameters = { "Grain": 14 }
	failures += _expect(key_default != a.get_cache_key(64), "the parameters are part of the cache key")
	return failures

static func _correlation(a : PackedFloat32Array, b : PackedFloat32Array) -> float:
	var n : float = float(a.size())
	var ma : float = 0.0
	var mb : float = 0.0
	for i in a.size():
		ma += a[i]
		mb += b[i]
	ma /= n
	mb /= n
	var sab : float = 0.0
	var saa : float = 0.0
	var sbb : float = 0.0
	for i in a.size():
		sab += (a[i] - ma) * (b[i] - mb)
		saa += (a[i] - ma) * (a[i] - ma)
		sbb += (b[i] - mb) * (b[i] - mb)
	return sab / maxf(sqrt(saa * sbb), 0.000001)
