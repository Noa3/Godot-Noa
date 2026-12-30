extends Node
# Renders what a camera shows where it sees nothing (Camera2D/Camera3D background_mode) and reads pixels back.
# Prints "RESULT PASS" or "RESULT FAIL" and quits.

const SIZE := Vector2i(320, 180)
const RED := Color(1, 0, 0)
const BLUE := Color(0, 0, 1)
const GREEN := Color(0, 1, 0)
const GREY := Color(0.2, 0.2, 0.2)
const CORNER := Vector2i(8, 8)

var failures := 0
var host: SubViewport
var save_dir := ""


func check(name: String, ok: bool, detail := "") -> void:
	print(("ok   " if ok else "FAIL ") + name + ("  " + detail if detail != "" else ""))
	if not ok:
		failures += 1


func frames(n: int = 4) -> void:
	for i in n:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw


# With "save=<dir>" among the arguments every labelled scene is also written as a PNG (for the picture sheet in the docs).
func shot(label: String) -> void:
	if save_dir == "":
		return
	var img := host.get_texture().get_image()
	if img.get_format() != Image.FORMAT_RGBA8:
		img.convert(Image.FORMAT_RGBA8)
	# A transparent result is shown over a checkerboard so the alpha is visible.
	var out := Image.create(img.get_width(), img.get_height(), false, Image.FORMAT_RGBA8)
	for y in img.get_height():
		for x in img.get_width():
			var c := img.get_pixel(x, y)
			var chk := Color(0.75, 0.75, 0.75) if ((x / 16 + y / 16) % 2 == 0) else Color(0.55, 0.55, 0.55)
			out.set_pixel(x, y, Color(chk.r * (1.0 - c.a) + c.r * c.a, chk.g * (1.0 - c.a) + c.g * c.a, chk.b * (1.0 - c.a) + c.b * c.a, 1.0))
	out.save_png(save_dir.path_join(label + ".png"))


func px(p := CORNER) -> Color:
	return host.get_texture().get_image().get_pixel(p.x, p.y)


func near(c: Color, want: Color, tol := 0.07) -> bool:
	return absf(c.r - want.r) < tol and absf(c.g - want.g) < tol and absf(c.b - want.b) < tol


func check_color(name: String, want: Color, p := CORNER) -> void:
	var c := px(p)
	check(name, near(c, want), "got %s want %s" % [c, want])


func check_alpha(name: String, want: float, tol := 0.06) -> void:
	# The Mobile renderer's colour buffer has a 2 bit alpha channel: 0, 1/3, 2/3 and 1 (0 and 1 are exact).
	if RenderingServer.get_current_rendering_method() == "mobile":
		tol = maxf(tol, 0.18)
	var c := px()
	check(name, absf(c.a - want) < tol, "alpha %.3f want %.3f" % [c.a, want])


func new_host(transparent := false) -> SubViewport:
	if host:
		host.queue_free()
		await get_tree().process_frame
	host = SubViewport.new()
	host.size = SIZE
	host.transparent_bg = transparent
	host.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	add_child(host)
	return host


func square(parent: Node, color: Color, half: float) -> Polygon2D:
	var p := Polygon2D.new()
	p.polygon = PackedVector2Array([Vector2(-half, -half), Vector2(half, -half), Vector2(half, half), Vector2(-half, half)])
	p.color = color
	parent.add_child(p)
	return p


func box(parent: Node, color: Color) -> MeshInstance3D:
	var m := MeshInstance3D.new()
	var mesh := BoxMesh.new()
	var mat := StandardMaterial3D.new()
	mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	mat.albedo_color = color
	mesh.material = mat
	m.mesh = mesh
	m.position = Vector3(0, 0, -4)
	parent.add_child(m)
	return m


func make_2d(mode: int, color := BLUE) -> Camera2D:
	var cam := Camera2D.new()
	cam.background_mode = mode
	cam.background_color = color
	cam.position = Vector2(160, 90)
	host.add_child(cam)
	return cam


func test_2d() -> void:
	print("--- 2D ---")
	RenderingServer.set_default_clear_color(GREY)

	await new_host()
	make_2d(Camera2D.BACKGROUND_INHERIT)
	square(host, GREEN, 20).position = Vector2(160, 90)
	await frames()
	check_color("2d inherit: project clear colour", GREY)
	shot("2d_inherit")
	check_color("2d inherit: content drawn", GREEN, Vector2i(160, 90))

	await new_host()
	make_2d(Camera2D.BACKGROUND_COLOR, BLUE)
	square(host, GREEN, 20).position = Vector2(160, 90)
	await frames()
	check_color("2d color: solid colour", BLUE)
	shot("2d_color")
	check_color("2d color: content drawn", GREEN, Vector2i(160, 90))

	await new_host()
	make_2d(Camera2D.BACKGROUND_SKY, RED)
	await frames()
	check_color("2d sky: acts as colour (no sky in 2D)", RED)

	await new_host(true)
	make_2d(Camera2D.BACKGROUND_COLOR, Color(0, 0, 1, 0.5))
	await frames()
	check_alpha("2d color: alpha reaches a transparent viewport", 0.5)
	shot("2d_color_alpha_half")

	await new_host(true)
	make_2d(Camera2D.BACKGROUND_COLOR, Color(0, 0, 1, 0.0))
	await frames()
	check_alpha("2d color: alpha 0 stays transparent", 0.0)

	await new_host(true)
	make_2d(Camera2D.BACKGROUND_INHERIT)
	await frames()
	check_alpha("2d inherit: transparent viewport stays transparent", 0.0)
	shot("2d_inherit_transparent")

	# Keep: the view keeps what it held, here the red the colour mode drew before.
	await new_host()
	var cam := make_2d(Camera2D.BACKGROUND_COLOR, RED)
	await frames()
	check_color("2d keep: set-up frame is red", RED)
	cam.background_color = BLUE
	await frames()
	check_color("2d color: change of colour is live", BLUE)
	cam.background_color = RED
	await frames()
	cam.background_mode = Camera2D.BACKGROUND_KEEP
	await frames()
	check_color("2d keep: old picture stays", RED)
	shot("2d_keep")
	cam.background_mode = Camera2D.BACKGROUND_INHERIT
	await frames()
	check_color("2d back to inherit: cleared again", GREY)

	# A camera that stops being current or leaves the tree gives the viewport back.
	await new_host()
	var a := make_2d(Camera2D.BACKGROUND_COLOR, BLUE)
	await frames()
	check_color("2d two cameras: first sets blue", BLUE)
	var b := make_2d(Camera2D.BACKGROUND_INHERIT)
	b.make_current()
	await frames()
	check_color("2d two cameras: current inherit camera restores the project colour", GREY)
	a.make_current()
	await frames()
	check_color("2d two cameras: first current again", BLUE)
	a.queue_free()
	await frames()
	check_color("2d camera removed: viewport restored", GREY)

	# The own clear mode of a SubViewport survives a camera that sets and releases the background.
	await new_host()
	host.render_target_clear_mode = SubViewport.CLEAR_MODE_NEVER
	var c := make_2d(Camera2D.BACKGROUND_COLOR, GREEN)
	await frames()
	c.background_mode = Camera2D.BACKGROUND_INHERIT
	await frames()
	check("2d own clear mode restored", int(host.render_target_clear_mode) == SubViewport.CLEAR_MODE_NEVER)
	host.render_target_clear_mode = SubViewport.CLEAR_MODE_ALWAYS


func make_3d(mode: int, color := GREEN, env: Environment = null) -> Camera3D:
	var cam := Camera3D.new()
	cam.environment = env
	cam.background_mode = mode
	cam.background_color = color
	host.add_child(cam)
	return cam


func env_clear() -> Environment:
	var e := Environment.new()
	e.background_mode = Environment.BG_CLEAR_COLOR
	return e


func env_sky() -> Environment:
	var e := Environment.new()
	e.background_mode = Environment.BG_SKY
	var sky := Sky.new()
	var mat := ProceduralSkyMaterial.new()
	mat.sky_top_color = Color(1, 0, 1)
	mat.sky_horizon_color = Color(1, 0, 1)
	mat.ground_bottom_color = Color(1, 0, 1)
	mat.ground_horizon_color = Color(1, 0, 1)
	sky.sky_material = mat
	e.sky = sky
	return e


func test_3d() -> void:
	print("--- 3D ---")
	RenderingServer.set_default_clear_color(GREY)

	await new_host()
	make_3d(Camera3D.BACKGROUND_INHERIT, GREEN, env_clear())
	box(host, RED)
	await frames()
	check_color("3d inherit: project clear colour", GREY)
	shot("3d_inherit")
	check_color("3d inherit: content drawn", RED, Vector2i(160, 90))

	await new_host()
	make_3d(Camera3D.BACKGROUND_COLOR, GREEN, env_clear())
	box(host, RED)
	await frames()
	check_color("3d color: solid colour", GREEN)
	shot("3d_color")
	check_color("3d color: content drawn", RED, Vector2i(160, 90))

	await new_host()
	var cam := make_3d(Camera3D.BACKGROUND_COLOR, GREEN, env_clear())
	await frames()
	cam.background_color = BLUE
	await frames()
	check_color("3d color: change of colour is live", BLUE)
	cam.background_mode = Camera3D.BACKGROUND_INHERIT
	await frames()
	check_color("3d back to inherit: project colour", GREY)

	# Colour mode writes the alpha of the colour to a transparent viewport (opaque for 1, half for 0.5, none for 0), like Unity into a
	# render texture. Without the camera setting (Inherit), a transparent viewport stays transparent behind the scene.
	await new_host(true)
	make_3d(Camera3D.BACKGROUND_COLOR, Color(0, 1, 0, 1.0), env_clear())
	box(host, RED)
	await frames()
	check_color("3d color alpha 1: opaque background on a transparent viewport", GREEN)
	check_alpha("3d color alpha 1: alpha", 1.0)
	shot("3d_color_alpha_1")

	await new_host(true)
	make_3d(Camera3D.BACKGROUND_COLOR, Color(0, 1, 0, 0.5), env_clear())
	box(host, RED)
	await frames()
	check_color("3d color alpha 0.5: colour", GREEN)
	check_alpha("3d color alpha 0.5: alpha", 0.5)
	check("3d color alpha 0.5: content still opaque", px(Vector2i(160, 90)).a > 0.9)
	shot("3d_color_alpha_half")

	await new_host(true)
	var legacy := Environment.new()
	legacy.background_mode = Environment.BG_COLOR
	legacy.background_color = Color(0, 1, 0, 1.0)
	var lc := Camera3D.new()
	lc.environment = legacy
	host.add_child(lc)
	await frames()
	check_alpha("3d plain BG_COLOR environment (no camera mode): transparent viewport stays transparent as before", 0.0)

	# The alpha survives the post-processing that touches the whole picture.
	await new_host(true)
	var fx := env_clear()
	fx.glow_enabled = true
	fx.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	fx.adjustment_enabled = true
	make_3d(Camera3D.BACKGROUND_COLOR, Color(0, 1, 0, 0.5), fx)
	box(host, RED)
	await frames()
	check_alpha("3d color alpha 0.5 with glow, tonemapper and adjustments", 0.5, 0.08)
	shot("3d_color_alpha_half_glow")

	# FSR 1 and TAA write alpha 1 (any transparent viewport background is opaque with them, with or without this option): not checked,
	# the result is only reported so a change shows up in the log.
	await new_host(true)
	host.scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR
	host.scaling_3d_scale = 0.77
	make_3d(Camera3D.BACKGROUND_COLOR, Color(0, 1, 0, 0.5), env_clear())
	await frames()
	print("note FSR upscaling: alpha %.2f (known: FSR 1 writes alpha 1)" % px().a)

	await new_host(true)
	host.use_taa = true
	make_3d(Camera3D.BACKGROUND_COLOR, Color(0, 1, 0, 0.5), env_clear())
	await frames(8)
	print("note TAA: alpha %.2f (known: TAA writes alpha 1)" % px().a)

	await new_host(true)
	host.msaa_3d = Viewport.MSAA_4X
	make_3d(Camera3D.BACKGROUND_COLOR, Color(0, 1, 0, 0.5), env_clear())
	box(host, RED)
	await frames()
	check_alpha("3d color alpha 0.5 with MSAA", 0.5, 0.08)

	await new_host(true)
	make_3d(Camera3D.BACKGROUND_COLOR, Color(0, 1, 0, 0.0), env_clear())
	box(host, RED)
	await frames()
	check_alpha("3d color: alpha 0 background", 0.0)
	check("3d color: content still opaque", px(Vector2i(160, 90)).a > 0.9)

	await new_host(true)
	make_3d(Camera3D.BACKGROUND_INHERIT, GREEN, env_clear())
	await frames()
	check_alpha("3d inherit: transparent viewport stays transparent", 0.0)

	await new_host()
	make_3d(Camera3D.BACKGROUND_SKY, GREEN, env_sky())
	await frames()
	check_color("3d sky: the sky of the environment", Color(1, 0, 1), CORNER)
	shot("3d_sky")

	await new_host()
	make_3d(Camera3D.BACKGROUND_SKY, GREEN, env_clear())
	await frames()
	check_color("3d sky: no sky in the environment, colour instead", GREEN)
	shot("3d_sky_without_sky")

	await new_host()
	make_3d(Camera3D.BACKGROUND_COLOR, BLUE, env_sky())
	await frames()
	check_color("3d color over a sky environment", BLUE)

	# Without an environment on the camera the one of the world is the source.
	await new_host()
	var we := WorldEnvironment.new()
	we.environment = env_sky()
	host.add_child(we)
	var wc := make_3d(Camera3D.BACKGROUND_INHERIT, RED, null)
	await frames()
	check_color("3d world environment: inherit shows its sky", Color(1, 0, 1))
	wc.background_mode = Camera3D.BACKGROUND_COLOR
	await frames()
	check_color("3d world environment: colour replaces the sky", RED)
	we.environment = env_clear()
	await frames()
	check_color("3d world environment: another environment is followed", RED)
	wc.background_mode = Camera3D.BACKGROUND_SKY
	await frames()
	check_color("3d world environment: sky mode without sky falls back to colour", RED)
	wc.background_mode = Camera3D.BACKGROUND_INHERIT
	await frames()
	check_color("3d world environment: inherit gives the world environment back", GREY)

	# Keep: what the viewport held stays.
	await new_host()
	var k := make_3d(Camera3D.BACKGROUND_COLOR, RED, env_clear())
	await frames()
	check_color("3d keep: set-up frame is red", RED)
	k.background_mode = Camera3D.BACKGROUND_KEEP
	await frames()
	check_color("3d keep: old picture stays", RED)
	shot("3d_keep")


func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	for a in args:
		if a.begins_with("save="):
			save_dir = a.substr(5)
			DirAccess.make_dir_recursive_absolute(save_dir)
	var all := args.is_empty() or (args.size() == 1 and save_dir != "")
	if all or "2d" in args:
		await test_2d()
	if all or "3d" in args:
		await test_3d()
	print("RESULT " + ("PASS" if failures == 0 else "FAIL (%d)" % failures))
	get_tree().quit(1 if failures else 0)
