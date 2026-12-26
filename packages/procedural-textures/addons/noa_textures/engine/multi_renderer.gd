@tool
extends Node

var common_shader : String

var global_parameters : Dictionary = {}


const total_renderers = 1
var free_renderers = []

var max_renderers : int = 1
var renderers_enabled : bool = true
var max_viewport_size : int = 2048

var max_buffer_size = 0

var shader_error_handler


signal free_renderer()
signal free_rendering_device


var started : bool = false
# Set when the tree is leaving: nothing may be sent to the rendering thread any more.
var stopped : bool = false
var shut_down : bool = false

# Nothing is created before the first texture is requested, so a game that includes the
# package but does not use it at startup pays nothing for it.
func ensure_started() -> void:
	if started or shut_down:
		return
	started = true
	shader_error_handler = load("res://addons/noa_textures/engine/shader_error_handler.gd").new()
	common_shader = "varying float elapsed_time;\nvoid vertex() {\n\telapsed_time = TIME;\n}\n"
	common_shader += load("res://addons/noa_textures/shader_functions.tres").text
	for i in total_renderers:
		var renderer = load("res://addons/noa_textures/engine/renderer.tscn").instantiate()
		add_child(renderer)
		free_renderers.append(renderer)
	initialize_rendering_thread()

# Global parameters

func get_global_parameters():
	return global_parameters.keys()

func get_global_parameter(n : String):
	if global_parameters.has(n):
		return global_parameters[n]
	else:
		return null

func set_global_parameter(n : String, value):
	global_parameters[n] = value
	mm_deps.dependency_update("mm_global_"+n, value)

func get_global_parameter_declaration(n : String) -> String:
	if global_parameters.has(n):
		return "uniform float mm_global_"+n+" = "+str(global_parameters[n])
	return ""

# General_purpose shader functions

func generate_shader(src_code : MMGenBase.ShaderCode) -> String:
	ensure_started()
	var code
	code = "shader_type canvas_item;\n"
	code += "render_mode blend_disabled, unshaded;\n"
	code += common_shader
	code += "\n"
	code += src_code.get_globals_string()
	var shader_code = ""
	shader_code += src_code.uniforms_as_strings()
	shader_code += "\n"
	if src_code.defs != "":
		shader_code += src_code.defs
		shader_code += "\n"
	shader_code += "\nuniform float mm_chunk_size = 1.0;\n"
	shader_code += "\nuniform vec2 mm_chunk_offset = vec2(0.0);\n"
	shader_code += "\nuniform float variation = 0.0;\n"
	shader_code += "\nvoid fragment() {\n"
	shader_code += "float _seed_variation_ = variation;\n"
	shader_code += "vec4 _controlled_variation_ = vec4(0.0);\n"
	shader_code += "vec2 uv = mm_chunk_offset+mm_chunk_size*UV;\n"
	if src_code.code != "":
		shader_code += src_code.code
		shader_code += "\n"
	if src_code.output_values.has("rgba"):
		shader_code += "COLOR = "+src_code.output_values.rgba+";\n"
	else:
		shader_code += "COLOR = vec4(1.0, 0.0, 0.0, 1.0);\n"
	shader_code += "}\n"
	#print("GENERATED SHADER:\n"+shader_code)
	code += shader_code
	return code

# Renderer request and management
func enable_renderers(b : bool) -> void:
	if b != renderers_enabled:
		renderers_enabled = b
		if renderers_enabled:
			free_renderer.emit()
			free_rendering_device.emit()

func request(object : Object) -> Object:
	ensure_started()
	while !renderers_enabled or free_renderers.size() <= total_renderers - max_renderers:
		await self.free_renderer
	if ! is_instance_valid(object) or ! object.is_inside_tree():
		return null
	var renderer = free_renderers.pop_back()
	return renderer.request(object)

func release(renderer : Object) -> void:
	free_renderers.append(renderer)
	free_renderer.emit()


# rendering thread

const render_in_separate_thread : bool = true
var rendering_thread : Thread
var rendering_mutex : Mutex
var rendering_semaphore : Semaphore
var rendering_callable : Callable
var rendering_parameters : Array
var rendering_return_value
var rendering_thread_running : bool
var rendering_thread_working : bool = false
var _rendering_device : RenderingDevice
var rendering_device : RenderingDevice :
	get:
		ensure_started()
		return _rendering_device
	set(value):
		_rendering_device = value
var rendering_device_user = null

func thread_loop():
	while true:
		rendering_semaphore.wait()
		rendering_mutex.lock()
		var running : bool = rendering_thread_running
		if not running:
			# Stop request: free the rendering device on the thread that made it. A local
			# RenderingDevice is an Object, not reference counted: nobody else frees it, and a device
			# that is still alive when the engine shuts down its own Vulkan device can crash the driver.
			_free_rendering_device()
			rendering_mutex.unlock()
			break
		var rv = rendering_callable.callv(rendering_parameters)
		rendering_return_value = rv
		rendering_thread_running = false
		rendering_mutex.unlock()

func thread_run(c : Callable, p : Array = [], stop_thread = false):
	if stopped and not stop_thread:
		return null
	if not started and not stop_thread:
		ensure_started()
	if render_in_separate_thread:
		if rendering_thread == null:
			return
		while rendering_thread_working and is_inside_tree():
			await get_tree().process_frame
		rendering_thread_working = true
		while not rendering_mutex.try_lock() and is_inside_tree():
			await get_tree().process_frame
		if shut_down and not stop_thread:
			# Shutdown came while this call waited for its turn.
			rendering_mutex.unlock()
			rendering_thread_working = false
			return null
		rendering_callable = c
		rendering_parameters = p
		rendering_thread_running = not stop_thread
		rendering_mutex.unlock()
		rendering_semaphore.post()
		var running : bool = true
		var rv
		while running:
			while not rendering_mutex.try_lock():
				if is_inside_tree():
					await get_tree().process_frame
			running = rendering_thread_running
			rv = rendering_return_value
			rendering_mutex.unlock()
			if running and shut_down and (rendering_thread == null or not rendering_thread.is_alive()):
				# The thread ended (shutdown) after this job was handed over: it will never run.
				rv = null
				break
			if running:
				OS.delay_usec(100)
		rendering_thread_working = false
		if is_inside_tree():
			await get_tree().process_frame
		return rv
	else:
		return await c.callv(p)

## Set (diagnostics only) to leave the device alone at exit, the behaviour before shutdown() existed.
## Run the tests with the user argument "noshutdown" to compare.
var leak_device_on_exit : bool = false

func _free_rendering_device() -> void:
	var device : RenderingDevice = _rendering_device
	_rendering_device = null
	if device == null or not is_instance_valid(device):
		return
	if leak_device_on_exit:
		print("NoaTextures: rendering device left alive on purpose (noshutdown)")
		return
	device.free()
	print("NoaTextures: rendering device freed on its own thread")

## Stops the rendering thread and frees the device on it. Safe to call twice. Work that is already
## running finishes first; generators that are still alive afterwards find no device and give nothing.
func shutdown() -> void:
	if shut_down:
		return
	shut_down = true
	stopped = true
	if OS.get_cmdline_user_args().has("noshutdown"):
		leak_device_on_exit = true
	if rendering_thread != null and rendering_thread.is_started():
		rendering_mutex.lock()
		rendering_thread_running = false
		rendering_mutex.unlock()
		rendering_semaphore.post()
		rendering_thread.wait_to_finish()
		rendering_thread = null
	elif _rendering_device != null:
		_free_rendering_device()

## The first thing that went wrong on the device since [method clear_failure] (usually: the graphics
## card has no free memory). While it is set, every further render step ends at once and without a
## message, so one full card gives one clear error and not one per buffer.
var failure : String = ""
## Tests only: after this many more textures every texture creation fails (-1 = never).
var test_fail_creation_after : int = -1
var _failure_msec : int = 0
var _failure_mutex : Mutex = Mutex.new()
const FAILURE_HOLD_MSEC : int = 3000

## True while a failure is set. A failure that nobody cleared ends by itself after a few seconds,
## so a card that was full once does not block the editor previews for ever.
func has_failed() -> bool:
	if failure.is_empty():
		return false
	if Time.get_ticks_msec() - _failure_msec > FAILURE_HOLD_MSEC:
		clear_failure()
		return false
	return true

func report_failure(message : String) -> void:
	_failure_mutex.lock()
	var first : bool = failure.is_empty()
	if first:
		failure = message
		_failure_msec = Time.get_ticks_msec()
	_failure_mutex.unlock()
	if first:
		push_error("TextureGraph: the texture is skipped, the game keeps running. %s" % message)

func clear_failure() -> void:
	_failure_mutex.lock()
	failure = ""
	_failure_mutex.unlock()

func create_rendering_device():
	rendering_device = RenderingServer.create_local_rendering_device()

func destroy_rendering_device():
	pass

func initialize_rendering_thread():
	if render_in_separate_thread:
		rendering_thread = Thread.new()
		rendering_mutex = Mutex.new()
		rendering_semaphore = Semaphore.new()
		rendering_thread.start(self.thread_loop, 2)
		# The device is created on the rendering thread. Wait for it here (a few milliseconds),
		# so that the first generator never sees a missing device.
		rendering_mutex.lock()
		rendering_callable = self.create_rendering_device
		rendering_parameters = []
		rendering_thread_running = true
		rendering_mutex.unlock()
		rendering_semaphore.post()
		var waited : int = 0
		while true:
			rendering_mutex.lock()
			var running : bool = rendering_thread_running
			rendering_mutex.unlock()
			if not running or waited > 5000:
				break
			OS.delay_msec(1)
			waited += 1
	else:
		create_rendering_device()

func stop_rendering_thread():
	if render_in_separate_thread:
		await thread_run(destroy_rendering_device, [])
		await thread_run(destroy_rendering_device, [], true)
		rendering_thread.wait_to_finish()
		rendering_thread = null

func request_rendering_device(user) -> RenderingDevice:
	ensure_started()
	while ! renderers_enabled or rendering_device_user != null:
		await self.free_rendering_device
	rendering_device_user = user
	var scene_tree : SceneTree = get_tree()
	if scene_tree:
		await scene_tree.process_frame
	return rendering_device

func release_rendering_device(user) -> void:
	if rendering_device_user != user:
		print("Release rendering device with incorrect user. Please fix your code")
	rendering_device_user = null
	free_rendering_device.emit()

func _exit_tree() -> void:
	shutdown()
