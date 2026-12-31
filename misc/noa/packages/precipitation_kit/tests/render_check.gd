extends Node3D
## Renderer check (needs a window and a GPU, any renderer):
##   godot --path misc/noa/packages/precipitation_kit res://tests/render_check.tscn --resolution 640x360 --fixed-fps 60
## Renders a dark scene clear, in rain and in snow, and checks that falling precipitation is visible but sparse (it covers
## a few percent of the picture at most, never a block of colour), that it follows the camera (same picture 1 km away) and
## that it is gone when the intensity is 0. Prints "RESULT: PASS" or "RESULT: FAIL".

var failures := 0
var camera: Camera3D
var precipitation: Precipitation


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _ready() -> void:
	var environment := Environment.new()
	environment.background_mode = Environment.BG_COLOR
	environment.background_color = Color(0.12, 0.14, 0.18)
	environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	environment.ambient_light_color = Color(0.5, 0.5, 0.5)
	var world_environment := WorldEnvironment.new()
	world_environment.environment = environment
	add_child(world_environment)
	camera = Camera3D.new()
	camera.position = Vector3(0.0, 1.7, 0.0)
	add_child(camera)
	precipitation = Precipitation.new()
	precipitation.camera = camera
	add_child(precipitation)
	_run.call_deferred()


func _frames(count: int) -> void:
	for i in count:
		await get_tree().process_frame


func _shot() -> Image:
	await RenderingServer.frame_post_draw
	return get_viewport().get_texture().get_image()


## Share of pixels that differ clearly from the reference, and the largest connected-looking run (pixels in a row).
func _coverage(image: Image, reference: Image) -> Dictionary:
	var differing := 0
	var longest_row := 0
	for y in image.get_height():
		var run := 0
		for x in image.get_width():
			var a := image.get_pixel(x, y)
			var b := reference.get_pixel(x, y)
			if absf(a.r - b.r) + absf(a.g - b.g) + absf(a.b - b.b) > 0.05:
				differing += 1
				run += 1
				longest_row = maxi(longest_row, run)
			else:
				run = 0
	return {"share": float(differing) / float(image.get_width() * image.get_height()), "run": longest_row}


func _run() -> void:
	await _frames(30)
	var clear := await _shot()
	precipitation.set_weather(1.0, 0.0, 0.0)
	await _frames(90)
	var rain_image := await _shot()
	var rain_cover := _coverage(rain_image, clear)
	print("rain: ", rain_cover)
	check(rain_cover.share > 0.0005, "rain is visible")
	check(rain_cover.share < 0.08, "rain is sparse (%f of the picture)" % rain_cover.share)
	check(rain_cover.run < 40, "no block of colour in rain (%d px in a row)" % rain_cover.run)
	precipitation.set_weather(0.0, 1.0, 0.0)
	await _frames(90)
	var snow_image := await _shot()
	var snow_cover := _coverage(snow_image, clear)
	print("snow: ", snow_cover)
	check(snow_cover.share > 0.0003, "snow is visible")
	check(snow_cover.share < 0.08, "snow is sparse (%f of the picture)" % snow_cover.share)
	check(snow_cover.run < 40, "no block of colour in snow (%d px in a row)" % snow_cover.run)
	# the volume follows the camera
	camera.global_position = Vector3(1000.0, 40.0, -1000.0)
	await _frames(60)
	var far_image := await _shot()
	var far_cover := _coverage(far_image, clear)
	check(far_cover.share > 0.0003, "snow still falls 1 km away (%f)" % far_cover.share)
	# off
	precipitation.set_weather(0.0, 0.0, 0.0)
	await _frames(1000)   # what is still in the air has to land first (about 14 s)
	var off_image := await _shot()
	var off_cover := _coverage(off_image, clear)
	check(off_cover.share == 0.0, "nothing visible at intensity 0 (%f)" % off_cover.share)
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--shots="):
			var folder := arg.get_slice("=", 1)
			rain_image.save_png(folder + "/render_rain.png")
			snow_image.save_png(folder + "/render_snow.png")
	print("RESULT: ", "PASS" if failures == 0 else "FAIL")
	get_tree().quit(0 if failures == 0 else 1)
