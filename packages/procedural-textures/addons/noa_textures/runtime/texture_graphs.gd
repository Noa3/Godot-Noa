@tool
extends Node
## Autoload "TextureGraphs": generates TextureGraph recipes and runs the background queue.
##
## The GPU work runs on its own RenderingDevice and thread, so a game keeps drawing while a
## texture is rendered. Mipmaps and format conversion run on the worker thread pool. The main
## thread only creates the final ImageTexture objects, one request per frame.

enum RequestState { QUEUED, RUNNING, DONE, CANCELLED, FAILED }

class Request:
	extends RefCounted
	signal completed(result : TextureGraphResult)
	var graph : TextureGraph
	var size : int = 0
	var priority : int = 0
	var state : RequestState = RequestState.QUEUED
	var result : TextureGraphResult = null
	var sequence : int = 0

	func is_finished() -> bool:
		return state == RequestState.DONE or state == RequestState.CANCELLED or state == RequestState.FAILED

	## Stops a request that has not started. A request that already renders cannot be stopped on
	## the GPU; its result is dropped and [signal completed] sends null.
	func cancel() -> void:
		if is_finished():
			return
		state = RequestState.CANCELLED
		TextureGraphs._queue.erase(self)
		completed.emit(null)

	## [code]var result = await request.wait()[/code]
	func wait() -> TextureGraphResult:
		if is_finished():
			return result
		return await completed

## Requests that wait.
var _queue : Array[Request] = []
var _sequence : int = 0
var _queue_running : bool = false
var _busy : bool = false
signal _released

## Pauses the queue after the running request (for loading screens or cutscenes).
var paused : bool = false :
	set(value):
		paused = value
		if not paused and not _queue.is_empty() and not _queue_running:
			_run_queue()

## Adds a graph to the background queue. Higher [param priority] runs first, equal priority runs
## in the order of the calls.
func request(graph : TextureGraph, priority : int = 0, size_override : int = 0) -> Request:
	var r : Request = Request.new()
	r.graph = graph
	r.priority = priority
	r.size = size_override
	if is_shut_down:
		# Nothing renders any more: the request ends at once, without a message.
		r.state = RequestState.FAILED
		return r
	_sequence += 1
	r.sequence = _sequence
	_queue.push_back(r)
	if not _queue_running and not paused:
		_run_queue.call_deferred()
	return r

func get_queue_size() -> int:
	return _queue.size()

func cancel_all() -> void:
	for r in _queue.duplicate():
		r.cancel()

## True after [method shutdown]. Requests then give null without a message.
var is_shut_down : bool = false

## Ends the generator for good: cancels the queue, waits for the buffer that renders now, then frees
## the generator's own RenderingDevice on its own thread. Call it before [code]get_tree().quit()[/code]
## if you want to wait for it; a game that just quits gets the same through the autoload's exit.
## Graphs, textures and results that are still alive afterwards stay valid (ready textures are plain
## ImageTexture objects); new generation gives null.
func shutdown() -> void:
	if is_shut_down:
		return
	is_shut_down = true
	cancel_all()
	paused = true
	await wait_idle()
	mm_renderer.shutdown()

func _exit_tree() -> void:
	# Synchronous: nothing may be awaited while the tree closes.
	if is_shut_down:
		return
	is_shut_down = true
	for r in _queue.duplicate():
		r.state = RequestState.CANCELLED
		_queue.erase(r)
	mm_renderer.shutdown()

func _pick_next() -> Request:
	var best : Request = null
	for r in _queue:
		if best == null or r.priority > best.priority or (r.priority == best.priority and r.sequence < best.sequence):
			best = r
	return best

func _run_queue() -> void:
	if _queue_running:
		return
	_queue_running = true
	while not _queue.is_empty() and not paused:
		var r : Request = _pick_next()
		_queue.erase(r)
		r.state = RequestState.RUNNING
		var result : TextureGraphResult = await generate_now(r.graph, r.size)
		if r.state == RequestState.CANCELLED:
			continue
		r.result = result
		r.state = RequestState.DONE if result != null else RequestState.FAILED
		r.completed.emit(result)
		# One finished request per frame keeps the main thread work small.
		await get_tree().process_frame
	_queue_running = false

# --- generation -------------------------------------------------------------

func _acquire() -> void:
	while _busy:
		await _released
	_busy = true

func _release() -> void:
	_busy = false
	_released.emit()

func get_size_for(graph : TextureGraph, size_override : int) -> int:
	if size_override > 0:
		return size_override
	if graph.size_log2 > 0:
		return 1 << graph.size_log2
	return 0

## Generates [param graph] now and returns the result. [param keep_raw]: skip the cache and the
## baked files, and keep the Image objects of the result (used by baking and tests).
func generate_now(graph : TextureGraph, size_override : int = 0, keep_raw : bool = false) -> TextureGraphResult:
	if is_shut_down:
		return null
	var started : int = Time.get_ticks_msec()
	if not keep_raw:
		var baked : TextureGraphResult = graph.load_baked()
		if baked != null:
			return baked
	var size : int = get_size_for(graph, size_override)
	var key : String = graph.get_cache_key(size)
	if graph.use_cache and not keep_raw:
		var entry : TextureGraphCache = TextureGraphCache.load_entry(key)
		if entry != null:
			var cached : TextureGraphResult = _result_from_images(entry.images, entry.size, entry.material_parameters)
			cached.from_cache = true
			cached.generation_msec = Time.get_ticks_msec() - started
			return cached
	if RenderingServer.get_rendering_device() == null:
		push_error("TextureGraph: generating textures needs the Forward+ or Mobile renderer (a RenderingDevice). With the Compatibility renderer use baked files: set 'Baked folder' on the graph.")
		return null
	await _acquire()
	mm_renderer.clear_failure()
	var raw : Dictionary = await _render(graph, size)
	_release()
	if not mm_renderer.failure.is_empty():
		# One clear message was printed by the renderer; nothing half made is returned or cached.
		return null
	if raw.is_empty():
		return null
	var images : Dictionary = raw.images
	await _finalize(images, graph.generate_mipmaps and not keep_raw, raw.has_opacity)
	if keep_raw and graph.generate_mipmaps:
		pass
	var result : TextureGraphResult = _result_from_images(images, raw.size, raw.material_parameters, keep_raw)
	result.generation_msec = Time.get_ticks_msec() - started
	if graph.use_cache and not keep_raw:
		var entry : TextureGraphCache = TextureGraphCache.new()
		entry.key = key
		entry.size = raw.size
		entry.images = images
		entry.material_parameters = raw.material_parameters
		entry.save_entry()
	return result

func _result_from_images(images : Dictionary, size : int, material_parameters : Dictionary, keep_images : bool = false) -> TextureGraphResult:
	var result : TextureGraphResult = TextureGraphResult.new()
	result.size = size
	result.material_parameters = material_parameters
	for channel in images.keys():
		result.textures[channel] = ImageTexture.create_from_image(images[channel])
	if keep_images:
		result.images = images
	return result

# Runs on the worker thread pool: format conversion and mipmaps.
func _finalize(images : Dictionary, mipmaps : bool, has_opacity : bool) -> void:
	var work : Callable = func() -> void:
		for channel in images.keys():
			var image : Image = images[channel]
			match channel:
				"albedo":
					image.convert(Image.FORMAT_RGBA8 if has_opacity else Image.FORMAT_RGB8)
				"orm", "emission", "normal":
					image.convert(Image.FORMAT_RGB8)
				"height":
					image.convert(Image.FORMAT_RH)
				"sss":
					image.convert(Image.FORMAT_R8)
			if mipmaps:
				image.generate_mipmaps(channel == "normal")
	var task : int = WorkerThreadPool.add_task(work, false, "TextureGraph finalize")
	while not WorkerThreadPool.is_task_completed(task):
		await get_tree().process_frame
	WorkerThreadPool.wait_for_task_completion(task)

## Waits until the generator has no buffer left to render. A generator must not be freed
## before this, because a buffer that is freed while it renders blocks the shared queue.
func wait_idle() -> void:
	var guard : int = 0
	while mm_deps.get_render_queue_size() > 0 and guard < 200:
		guard += 1
		mm_deps.update()
		await mm_deps.updated
	# Let the last update of the queue finish.
	await get_tree().process_frame

func _wait_for_render_queue() -> void:
	await wait_idle()

func _find_material(gen : Node):
	for c in gen.get_children():
		if c.has_method("get_type") and c.get_type() == "material_export":
			return c
	return null

func _apply_parameters(gen : Node, parameters : Dictionary) -> void:
	for key in parameters.keys():
		var value = parameters[key]
		var done : bool = false
		if str(key).contains("/"):
			var parts : PackedStringArray = str(key).split("/", false, 1)
			var node : Node = gen.get_node_or_null(NodePath(parts[0]))
			if node != null and node.has_method("set_parameter"):
				node.set_parameter(parts[1], value)
				done = true
		else:
			for c in gen.get_children():
				if c.has_method("get_type") and c.get_type() == "remote":
					for w in c.widgets:
						if w.get("label", "") == str(key) or w.get("name", "") == str(key):
							c.set_parameter(w.name, value)
							done = true
		if not done:
			push_warning("TextureGraph: no parameter called '%s'" % str(key))

func _read_image(mm_texture) -> Image:
	var texture : Texture2D = await mm_texture.get_texture()
	if texture == null:
		return null
	var image : Image = texture.get_image()
	return image

## Renders the channels of the graph. Returns { images, size, material_parameters, has_opacity }.
func _render(graph : TextureGraph, size : int) -> Dictionary:
	var text : String = graph.get_recipe_text()
	if text.is_empty():
		push_error("TextureGraph: the recipe is empty (recipe_path '%s')" % graph.recipe_path)
		return {}
	var data : Dictionary = mm_loader.string_to_dict_tree(text)
	if data.is_empty():
		push_error("TextureGraph: the recipe is not valid JSON")
		return {}
	var gen = await mm_loader.create_gen(data)
	if gen == null:
		return {}
	if graph.seed >= 0:
		gen.set_seed(float(graph.seed))
	mm_renderer.add_child(gen)
	_apply_parameters(gen, graph.parameters)
	var mat = _find_material(gen)
	if mat == null:
		push_error("TextureGraph: the recipe has no Material node")
		gen.queue_free()
		return {}
	if size <= 0:
		size = mat.get_image_size()
	await _wait_for_render_queue()
	var images : Dictionary = {}
	var has_opacity : bool = mat.get_source(TextureGraph.INPUT_OPACITY) != null
	var wanted : Array = []
	if mat.get_source(TextureGraph.INPUT_ALBEDO) != null or has_opacity:
		wanted.push_back(["albedo", TextureGraph.OUTPUT_ALBEDO])
	if mat.get_source(TextureGraph.INPUT_METALLIC) != null or mat.get_source(TextureGraph.INPUT_ROUGHNESS) != null or mat.get_source(TextureGraph.INPUT_AO) != null:
		wanted.push_back(["orm", TextureGraph.OUTPUT_ORM])
	if mat.get_source(TextureGraph.INPUT_EMISSION) != null:
		wanted.push_back(["emission", TextureGraph.OUTPUT_EMISSION])
	if mat.get_source(TextureGraph.INPUT_NORMAL) != null:
		wanted.push_back(["normal", TextureGraph.OUTPUT_NORMAL])
	if mat.get_source(TextureGraph.INPUT_DEPTH) != null:
		wanted.push_back(["height", TextureGraph.OUTPUT_HEIGHT])
	if mat.get_source(TextureGraph.INPUT_SSS) != null:
		wanted.push_back(["sss", TextureGraph.OUTPUT_SSS])
	for w in wanted:
		if not mm_renderer.failure.is_empty():
			break
		var texture = await mat.render_output_to_texture(w[1], Vector2i(size, size))
		var image : Image = await _read_image(texture)
		if image != null:
			images[w[0]] = image
	var material_parameters : Dictionary = mat.parameters.duplicate(true)
	await wait_idle()
	gen.queue_free()
	if images.is_empty():
		return {}
	return { images=images, size=size, material_parameters=material_parameters, has_opacity=has_opacity }
