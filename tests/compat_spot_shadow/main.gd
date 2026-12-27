extends SceneTree
## A red sphere, a floor and a spot light with shadows and the default bias, seen from the front. Before the
## fix, the Compatibility renderer drew dark, jagged rings around the highlight (self-shadowing), which Forward+
## and Mobile never showed. The script looks for thin dark lines on the lit part of the sphere: a smooth sphere has none (below 12 levels).
##
##   godotn --path tests/compat_spot_shadow --script res://main.gd [--rendering-method gl_compatibility --rendering-driver opengl3]
## Prints the depth of the deepest line and exits with code 1 above 12. Needs a display driver (xvfb-run is fine) and a working GPU driver.

var frames := 0


func _initialize() -> void:
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color.BLACK
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.5, 0.5, 0.55)
	env.ambient_light_energy = 0.3
	var world := WorldEnvironment.new()
	world.environment = env
	root.add_child(world)
	var camera := Camera3D.new()
	camera.fov = 30.0
	root.add_child(camera)
	camera.position = Vector3(0, 1.0, 5)
	var sphere := MeshInstance3D.new()
	sphere.mesh = SphereMesh.new()
	var material := StandardMaterial3D.new()
	material.albedo_color = Color(0.7, 0.05, 0.1)
	material.roughness = 0.4
	sphere.material_override = material
	root.add_child(sphere)
	sphere.position = Vector3(0, 1, 0)
	var floor_mesh := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(20, 20)
	floor_mesh.mesh = plane
	root.add_child(floor_mesh)
	var spot := SpotLight3D.new()
	spot.light_energy = 90.0
	spot.spot_range = 48.0
	spot.spot_angle = 32.0
	spot.shadow_enabled = true # default bias and normal bias
	root.add_child(spot)
	spot.look_at_from_position(Vector3(-5, 9, 6), Vector3(0, 1, 0))


func _process(_delta: float) -> bool:
	frames += 1
	if frames == 4:
		RenderingServer.frame_post_draw.connect(_measure, CONNECT_ONE_SHOT)
	return false


func _measure() -> void:
	var image := root.get_texture().get_image()
	if OS.has_environment("SPOT_TEST_PNG"):
		image.save_png(OS.get_environment("SPOT_TEST_PNG"))
	var w := image.get_width()
	var h := image.get_height()
	# The sphere is about 90 pixels wide in the middle of the picture. Look for thin dark lines (a pixel clearly
	# darker than both neighbours 3 pixels away) in the part that the light hits.
	var deepest := 0.0
	for y in range(int(h * 0.30), int(h * 0.46)):
		for x in range(int(w * 0.40), int(w * 0.5)):
			var here := image.get_pixel(x, y).get_luminance()
			var dip_x := minf(image.get_pixel(x - 3, y).get_luminance(), image.get_pixel(x + 3, y).get_luminance()) - here
			var dip_y := minf(image.get_pixel(x, y - 3).get_luminance(), image.get_pixel(x, y + 3).get_luminance()) - here
			deepest = maxf(deepest, maxf(dip_x, dip_y))
	var levels := deepest * 255.0
	print("deepest dark line: %.1f levels (limit 12)" % levels)
	quit(0 if levels <= 12.0 else 1)
