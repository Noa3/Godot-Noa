extends Node
# Renders small scenes and reads pixels back. Prints "RESULT PASS" or "RESULT FAIL" and quits.

const SIZE := Vector2i(320, 180)
const RED := Color(1, 0, 0)
const BLUE := Color(0, 0, 1)
const GREEN := Color(0, 1, 0)
const GREY := Color(0.2, 0.2, 0.2)

var failures := 0
var host: SubViewport


func check(name: String, ok: bool, detail := "") -> void:
	print(("ok   " if ok else "FAIL ") + name + ("  " + detail if detail != "" else ""))
	if not ok:
		failures += 1


func frames(n: int = 4) -> void:
	for i in n:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw


func px(x: int, y: int) -> Color:
	return host.get_texture().get_image().get_pixel(x, y)


func is_color(c: Color, want: Color, tol := 0.06) -> bool:
	return absf(c.r - want.r) < tol and absf(c.g - want.g) < tol and absf(c.b - want.b) < tol


func check_px(name: String, x: int, y: int, want: Color) -> void:
	var c := px(x, y)
	check(name, is_color(c, want), "got %s want %s" % [c, want])


func new_host() -> SubViewport:
	if host:
		host.queue_free()
		await get_tree().process_frame
	host = SubViewport.new()
	host.size = SIZE
	host.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	add_child(host)
	return host


func square(parent: Node, color: Color, half: float, layer: int, pos := Vector2.ZERO) -> Polygon2D:
	var p := Polygon2D.new()
	p.polygon = PackedVector2Array([Vector2(-half, -half), Vector2(half, -half), Vector2(half, half), Vector2(-half, half)])
	p.color = color
	p.visibility_layer = layer
	p.position = pos
	parent.add_child(p)
	return p


func box(parent: Node, color: Color, size: Vector3, pos: Vector3, layer: int) -> MeshInstance3D:
	var m := MeshInstance3D.new()
	var mesh := BoxMesh.new()
	mesh.size = size
	var mat := StandardMaterial3D.new()
	mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	mat.albedo_color = color
	mesh.material = mat
	m.mesh = mesh
	m.layers = layer
	m.position = pos
	parent.add_child(m)
	return m


func stack_internal_children(stack: Node) -> int:
	return stack.get_child_count(true) - stack.get_child_count(false)


func test_2d() -> void:
	print("--- 2D ---")
	RenderingServer.set_default_clear_color(GREY)
	await new_host()
	var world := Node2D.new()
	world.visibility_layer = 0xFFFFF # A parent outside a mask hides its children: the parent is on every layer.
	host.add_child(world)
	var base := Camera2D.new()
	world.add_child(base)
	var over := Camera2D.new()
	over.zoom = Vector2(2, 2)
	over.enabled = true
	world.add_child(over)
	# Layer 1: red square 100 px at the origin. Layer 2: blue square 100 px at the origin, seen only by the overlay.
	square(world, RED, 50, 1)
	square(world, BLUE, 50, 2)
	var stack := CameraStack.new()
	base.add_child(stack)
	await frames()
	check_px("no overlay: base shows both layers (blue is later in the tree)", 160, 90, BLUE)
	var internal_before := stack_internal_children(stack)
	check("no overlay: no internal nodes", internal_before == 0, str(internal_before))

	stack.base_canvas_cull_mask = 1
	var ov := stack.add_overlay(stack.get_path_to(over))
	ov.canvas_cull_mask = 2
	await frames()
	check("overlay is active", stack.is_overlay_active(0))
	check("overlay camera did not take over the base view", base.is_current() and not over.is_current())
	check_px("base mask 1 + overlay mask 2: centre is the overlay's blue", 160, 90, BLUE)
	check_px("overlay draws blue at 2x zoom (200 px) beyond the red 100 px", 160 + 75, 90, BLUE)
	check_px("outside both: clear colour shows through the transparent overlay", 10, 10, GREY)
	var ov_img := stack.get_overlay_viewport(0).get_texture().get_image()
	var stale := 0
	for p in [Vector2i(10, 10), Vector2i(300, 10), Vector2i(10, 170), Vector2i(300, 170)]:
		if ov_img.get_pixelv(p).a > 0.01:
			stale += 1
	check("overlay picture is transparent outside its objects (no stale target content)", stale == 0, str(stale))
	check("base viewport's mask restored while stack is active is the base mask", host.canvas_cull_mask == 1)

	over.global_position = Vector2(1000, 0)
	await frames()
	check_px("overlay camera away from its content: base red shows, overlay is transparent", 160, 90, RED)
	over.global_position = Vector2.ZERO

	ov.enabled = false
	await frames()
	check("disabled overlay has no viewport", not stack.is_overlay_active(0))
	check("disabled overlay leaves no internal nodes", stack_internal_children(stack) == 0, str(stack_internal_children(stack)))
	check_px("disabled overlay: base only (red)", 160, 90, RED)
	ov.enabled = true
	await frames()
	check("enabled again", stack.is_overlay_active(0))
	check_px("enabled again: blue", 160, 90, BLUE)

	# A canvas layer handed to the overlay is drawn in the overlay viewport.
	var cl := CanvasLayer.new()
	var rect := ColorRect.new()
	rect.color = GREEN
	rect.visibility_layer = 3
	rect.position = Vector2(0, 0)
	rect.size = Vector2(40, 40)
	cl.add_child(rect)
	host.add_child(cl)
	await frames()
	check_px("canvas layer in the base view: green top-left", 10, 10, GREEN)
	ov.canvas_layers = [stack.get_path_to(cl)]
	await frames()
	check("canvas layer uses the overlay viewport", cl.custom_viewport == stack.get_overlay_viewport(0))
	check_px("canvas layer shown through the overlay: green top-left", 10, 10, GREEN)
	ov.canvas_layers = []
	await frames()
	check("canvas layer back in the base view", cl.custom_viewport == null)
	check_px("canvas layer back: green", 10, 10, GREEN)
	cl.queue_free()

	# Material on the composite: a shader that reads the screen below the overlay.
	var sh := Shader.new()
	sh.code = "shader_type canvas_item;\nuniform sampler2D screen : hint_screen_texture, filter_nearest;\nvoid fragment() { vec4 s = texture(screen, SCREEN_UV); COLOR = vec4(1.0 - s.rgb, 1.0); }"
	var mat := ShaderMaterial.new()
	mat.shader = sh
	ov.material = mat
	await frames()
	check_px("material reading the screen: inverts the pixel below the overlay (grey)", 10, 10, Color(0.8, 0.8, 0.8))
	ov.material = null
	await frames()

	# Live list changes.
	var o2 := stack.add_overlay(stack.get_path_to(over))
	check("two overlays", stack.get_overlay_count() == 2)
	await frames()
	check("both active", stack.is_overlay_active(0) and stack.is_overlay_active(1))
	stack.remove_overlay(1)
	await frames()
	check("one overlay left", stack.get_overlay_count() == 1 and stack.is_overlay_active(0))
	stack.clear_overlays()
	await frames()
	check("cleared: no internal nodes", stack_internal_children(stack) == 0, str(stack_internal_children(stack)))
	check("cleared: the base mask stays (layers that only an overlay draws stay hidden)", host.canvas_cull_mask == 1, str(host.canvas_cull_mask))
	stack.base_canvas_cull_mask = 0xFFFFFFFF
	await frames()
	check("mask back to all: base cull mask restored", host.canvas_cull_mask == 0xFFFFFFFF, str(host.canvas_cull_mask))
	check_px("cleared: base shows both layers again", 160, 90, BLUE)

	# Size follows the base viewport, and the base viewport's stretch (2D size override) applies to the overlay too.
	stack.base_canvas_cull_mask = 1
	var ov_size := stack.add_overlay(stack.get_path_to(over))
	ov_size.canvas_cull_mask = 2
	over.zoom = Vector2(0.5, 0.5)
	await frames()
	host.size = Vector2i(400, 200)
	await frames()
	check("overlay follows the base viewport size", stack.get_overlay_viewport(0).size == Vector2i(400, 200), str(stack.get_overlay_viewport(0).size))
	host.size = SIZE
	host.size_2d_override = Vector2i(160, 90)
	host.size_2d_override_stretch = true
	await frames()
	check_px("stretched base: overlay blue (half zoom, 100 px on screen) at +40 px", 160 + 40, 90, BLUE)
	check_px("stretched base: overlay ends at +50 px, red beyond it at +60 px", 160 + 60, 90, RED)
	host.size_2d_override = Vector2i()
	host.size_2d_override_stretch = false
	stack.clear_overlays()
	await frames()

	# What a parent outside the mask does to its children (Godot hides them, Unity does not).
	var parent := Node2D.new()
	parent.visibility_layer = 1
	world.add_child(parent)
	square(parent, GREEN, 20, 2, Vector2(-100, 0))
	stack.base_canvas_cull_mask = 1
	var ov3 := stack.add_overlay(stack.get_path_to(over))
	ov3.canvas_cull_mask = 2
	over.zoom = Vector2(1, 1)
	await frames()
	var c := px(160 - 100, 90)
	print("info: child on layer 2 under a parent on layer 1, overlay mask 2: pixel ", c)
	check("a parent outside the mask hides its children (documented Godot behaviour)", not is_color(c, GREEN), str(c))
	stack.queue_free()
	world.queue_free()


func test_3d() -> void:
	print("--- 3D ---")
	await new_host()
	host.own_world_3d = true
	var world := Node3D.new()
	host.add_child(world)
	var we := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = GREY
	we.environment = env
	world.add_child(we)
	var base := Camera3D.new()
	base.position = Vector3(0, 0, 6)
	base.cull_mask = 1
	world.add_child(base)
	var over := Camera3D.new()
	over.position = Vector3(0, 0, 6)
	over.cull_mask = 2
	over.current = false
	world.add_child(over)
	# Red box in front on layer 1; blue box BEHIND it on layer 2. The overlay always draws on top.
	box(world, RED, Vector3(2, 2, 2), Vector3(0, 0, 0), 1)
	box(world, BLUE, Vector3(2, 2, 2), Vector3(0, 0, -3), 2)
	var stack := CameraStack.new()
	base.add_child(stack)
	await frames(5)
	check("overlay camera is not current in the base view", base.current and not over.current)
	check_px("no overlay: base shows the red box only", 160, 90, RED)
	check_px("no overlay: background", 10, 10, GREY)
	check("no overlay: no internal nodes", stack_internal_children(stack) == 0)

	var ov := stack.add_overlay(stack.get_path_to(over))
	ov.render_shadows = false
	await frames(5)
	check("overlay active", stack.is_overlay_active(0))
	check_px("overlay on top although the blue box is behind the red one (depth cleared)", 160, 90, BLUE)
	check_px("transparent overlay background: base background shows", 10, 10, GREY)
	# The overlay's own picture must be fully transparent where nothing is drawn (no stale or uninitialised memory in its target).
	var ovp := stack.get_overlay_viewport(0)
	var ov_img := ovp.get_texture().get_image()
	var stale := 0
	for p in [Vector2i(10, 10), Vector2i(300, 10), Vector2i(10, 170), Vector2i(300, 170), Vector2i(80, 45)]:
		var px := ov_img.get_pixelv(p)
		if px.a > 0.01:
			stale += 1
			print("overlay picture not transparent at ", p, ": ", px)
	check("overlay picture is transparent outside its objects (no stale target content)", stale == 0, str(stale))

	over.visible = false
	await frames(5)
	check("hidden overlay camera: no viewport", not stack.is_overlay_active(0))
	check("hidden overlay camera: no internal nodes", stack_internal_children(stack) == 0, str(stack_internal_children(stack)))
	check_px("hidden: red again", 160, 90, RED)
	over.visible = true
	await frames(5)
	check_px("visible again: blue", 160, 90, BLUE)

	over.cull_mask = 1
	await frames(5)
	check_px("overlay cull mask follows the camera (now layer 1: red box on top)", 160, 90, RED)
	over.cull_mask = 2

	check_px("default field of view: blue box is small", 160 + 25, 90, GREY)
	over.fov = 30.0
	await frames(5)
	check_px("overlay own field of view: narrower view makes the blue box bigger", 160 + 25, 90, BLUE)

	stack.clear_overlays()
	await frames(5)
	check("cleared: no internal nodes", stack_internal_children(stack) == 0, str(stack_internal_children(stack)))
	check_px("cleared: red", 160, 90, RED)
	stack.queue_free()
	world.queue_free()

# The quality settings of the base view (temporal AA, upscalers, screen space AA, debanding, MSAA) must never make the overlay
# opaque: its picture stays transparent outside its objects, the base picture stays visible, the overlay's object is drawn.
func test_3d_quality() -> void:
	print("--- 3D quality settings ---")
	var configs := {
		"default": {},
		"taa": {"use_taa": true},
		"fxaa": {"screen_space_aa": Viewport.SCREEN_SPACE_AA_FXAA},
		"smaa": {"screen_space_aa": Viewport.SCREEN_SPACE_AA_SMAA},
		"debanding": {"use_debanding": true},
		"msaa 2x": {"msaa_3d": Viewport.MSAA_2X},
		"msaa 4x": {"msaa_3d": Viewport.MSAA_4X},
		"bilinear scale 0.7": {"scaling_3d_mode": Viewport.SCALING_3D_MODE_BILINEAR, "scaling_3d_scale": 0.7},
		"nearest scale 0.7": {"scaling_3d_mode": Viewport.SCALING_3D_MODE_NEAREST, "scaling_3d_scale": 0.7},
		"fsr scale 0.7": {"scaling_3d_mode": Viewport.SCALING_3D_MODE_FSR, "scaling_3d_scale": 0.7},
		"fsr2 scale 0.7": {"scaling_3d_mode": Viewport.SCALING_3D_MODE_FSR2, "scaling_3d_scale": 0.7},
		"fsr3 scale 0.7": {"scaling_3d_mode": Viewport.SCALING_3D_MODE_FSR3, "scaling_3d_scale": 0.7},
		"taa + fsr2 + smaa": {"use_taa": true, "scaling_3d_mode": Viewport.SCALING_3D_MODE_FSR2, "scaling_3d_scale": 0.7, "screen_space_aa": Viewport.SCREEN_SPACE_AA_SMAA},
	}
	for name in configs:
		await new_host()
		var cfg: Dictionary = configs[name]
		for key in cfg:
			host.set(key, cfg[key])
		host.own_world_3d = true
		var world := Node3D.new()
		host.add_child(world)
		var we := WorldEnvironment.new()
		var env := Environment.new()
		env.background_mode = Environment.BG_SKY
		env.sky = Sky.new()
		env.sky.sky_material = ProceduralSkyMaterial.new()
		env.tonemap_mode = Environment.TONE_MAPPER_ACES
		we.environment = env
		world.add_child(we)
		var base := Camera3D.new()
		base.position = Vector3(0, 0, 6)
		base.cull_mask = 1
		world.add_child(base)
		var over := Camera3D.new()
		over.position = Vector3(0, 0, 6)
		over.cull_mask = 2
		over.current = false
		world.add_child(over)
		box(world, RED, Vector3(2, 2, 2), Vector3(0, 0, 0), 1)
		box(world, BLUE, Vector3(1, 1, 1), Vector3(1.2, 0, 0), 2)
		var stack := CameraStack.new()
		base.add_child(stack)
		await frames(12)
		var sky_before := px(10, 10)
		stack.add_overlay(stack.get_path_to(over)).render_shadows = false
		await frames(12)
		var ovp := stack.get_overlay_viewport(0)
		var img := ovp.get_texture().get_image()
		var corner := img.get_pixel(10, 10)
		var sky_after := px(10, 10)
		check("[%s] overlay picture is transparent outside its objects" % name, corner.a < 0.02, str(corner))
		check("[%s] the base picture stays visible with the overlay" % name, is_color(sky_after, sky_before, 0.08), "before %s after %s" % [sky_before, sky_after])
		var blue_px := img.get_pixel(SIZE.x / 2 + 24, SIZE.y / 2)
		check("[%s] the overlay's object is drawn opaque" % name, blue_px.a > 0.9 and blue_px.b > blue_px.r, str(blue_px))
		stack.queue_free()
		world.queue_free()


# 2D overlays with the 2D quality settings of the base view (HDR 2D, 2D MSAA) stay transparent outside their objects.
func test_2d_quality() -> void:
	print("--- 2D quality settings ---")
	var configs := {
		"default": {},
		"hdr 2d": {"use_hdr_2d": true},
		"msaa 2d 4x": {"msaa_2d": Viewport.MSAA_4X},
		"hdr 2d + msaa 2d": {"use_hdr_2d": true, "msaa_2d": Viewport.MSAA_4X},
	}
	for name in configs:
		await new_host()
		for key in configs[name]:
			host.set(key, configs[name][key])
		var world := Node2D.new()
		world.visibility_layer = 0xFFFFF
		host.add_child(world)
		var base := Camera2D.new()
		world.add_child(base)
		var over := Camera2D.new()
		over.enabled = true
		world.add_child(over)
		square(world, RED, 50, 1)
		square(world, BLUE, 20, 2, Vector2(60, 0))
		var stack := CameraStack.new()
		base.add_child(stack)
		stack.base_canvas_cull_mask = 1
		await frames(6)
		var bg_before := px(10, 10)
		stack.add_overlay(stack.get_path_to(over)).canvas_cull_mask = 2
		await frames(6)
		var img := stack.get_overlay_viewport(0).get_texture().get_image()
		check("[%s] overlay picture is transparent outside its objects" % name, img.get_pixel(10, 10).a < 0.02, str(img.get_pixel(10, 10)))
		check("[%s] the base picture stays visible" % name, is_color(px(10, 10), bg_before, 0.08) and is_color(px(160, 90), RED, 0.1), str(px(160, 90)))
		check("[%s] the overlay's object is drawn" % name, is_color(px(160 + 60, 90), BLUE, 0.1), str(px(160 + 60, 90)))
		stack.queue_free()
		world.queue_free()


# base_lighting: a lit overlay object gets the ambient light of the base sky, or nothing but its own lights when it is off.
func test_3d_base_lighting() -> void:
	print("--- 3D base lighting ---")
	await new_host()
	host.own_world_3d = true
	var world := Node3D.new()
	host.add_child(world)
	var we := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	env.sky = Sky.new()
	env.sky.sky_material = ProceduralSkyMaterial.new()
	we.environment = env
	world.add_child(we)
	var base := Camera3D.new()
	base.position = Vector3(0, 0, 6)
	base.cull_mask = 1
	world.add_child(base)
	var over := Camera3D.new()
	over.position = Vector3(0, 0, 6)
	over.cull_mask = 2
	over.current = false
	world.add_child(over)
	var lit := box(world, Color(1, 1, 1), Vector3(2, 2, 2), Vector3(0, 0, 0), 2)
	(lit.mesh.material as StandardMaterial3D).shading_mode = BaseMaterial3D.SHADING_MODE_PER_PIXEL
	var stack := CameraStack.new()
	base.add_child(stack)
	var ov := stack.add_overlay(stack.get_path_to(over))
	ov.render_shadows = false
	await frames(8)
	var with_sky := stack.get_overlay_viewport(0).get_texture().get_image().get_pixel(SIZE.x / 2, SIZE.y / 2)
	check("base lighting on: the overlay object gets ambient light of the base sky", with_sky.a > 0.9 and (with_sky.r + with_sky.g + with_sky.b) > 0.15, str(with_sky))
	ov.base_lighting = false
	await frames(8)
	var without := stack.get_overlay_viewport(0).get_texture().get_image().get_pixel(SIZE.x / 2, SIZE.y / 2)
	check("base lighting off: no ambient light, the object is dark but still drawn", without.a > 0.9 and (without.r + without.g + without.b) < 0.05, str(without))
	host.msaa_3d = Viewport.MSAA_4X
	await frames(4)
	check("msaa_3d inherit: the overlay uses the base view's MSAA", stack.get_overlay_viewport(0).msaa_3d == Viewport.MSAA_4X)
	ov.msaa_3d = 0
	await frames(4)
	check("msaa_3d 0: the overlay has none while the base keeps 4x", stack.get_overlay_viewport(0).msaa_3d == Viewport.MSAA_DISABLED and host.msaa_3d == Viewport.MSAA_4X)
	stack.queue_free()
	world.queue_free()


func test_3d_world_2d() -> void:
	print("--- 3D overlay drawing 2D items of the world, suspended overlays ---")
	await new_host()
	host.own_world_3d = true
	var world := Node3D.new()
	host.add_child(world)
	var we := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = GREY
	we.environment = env
	world.add_child(we)
	var base := Camera3D.new()
	base.position = Vector3(0, 0, 6)
	base.cull_mask = 1
	world.add_child(base)
	var over := Camera3D.new()
	over.projection = Camera3D.PROJECTION_ORTHOGONAL
	over.size = 4.0 # 400 px high with 100 px per unit, so 0.45 on the 180 px high view.
	over.position = Vector3(3, 1, 10)
	over.cull_mask = 32
	over.current = false
	world.add_child(over)
	var holder := Node2D.new()
	holder.visibility_layer = 33 # A parent outside a camera's mask hides its children: it carries the layers of everything below it.
	host.add_child(holder)
	var centre := square(holder, RED, 50, 32, Vector2(300, -100)) # Unity (3, 1): the middle of the overlay view.
	var far := square(holder, BLUE, 50, 32, Vector2(-4000, 3000))
	var decoy := square(holder, GREEN, 20, 32, Vector2(100, 100)) # In the base view's pixels when the base draws layer 32.
	# User interface of an overlay canvas: a control on the first layer (a Unity import keeps it there whatever its Unity layer is).
	var hud := ColorRect.new()
	hud.color = BLUE
	hud.position = Vector2(250, 20)
	hud.size = Vector2(30, 30)
	holder.add_child(hud)
	var stack := CameraStack.new()
	base.add_child(stack)
	var ov := stack.add_overlay(stack.get_path_to(over))
	ov.render_shadows = false
	await frames(6)
	check_px("without draw_canvas_items the base view draws the layer 32 item itself", 100, 100, GREEN)
	check("a 3D overlay draws no 2D items by default", not stack.get_debug_info().overlays[0].shares_world_2d)
	check_px("... and nothing in its middle", 160, 90, GREY)
	stack.apply_culling_masks(1, PackedInt64Array([32]))
	await frames(6)
	check("apply_culling_masks: the 3D overlay claims layer 32", ov.draw_canvas_items and ov.canvas_cull_mask == 32)
	check("apply_culling_masks: the base view leaves layer 32 out", stack.base_canvas_cull_mask == 0xFFFFFFDF)
	check_px("the base view no longer draws the item", 100, 100, GREY)
	check_px("the overlay draws the item at its camera position in the middle of the view", 160, 90, RED)
	check_px("... 22 px wide (50 * 0.45)", 140, 90, RED)
	check_px("... and not beyond", 130, 90, GREY)
	check_px("the item far outside is not drawn", 20, 20, GREY)
	check_px("the HUD control stays in the base view, once", 260, 35, BLUE)
	check_px("... the overlay does not draw it a second time (it would sit at 140, 150 there)", 150, 155, GREY)
	var info: Dictionary = stack.get_debug_info()
	check("debug info: item counted and located", info.overlays[0].world_items_matching >= 2 and info.overlays[0].world_items_union_rect != "(none)", str(info.overlays[0].get("world_items_union_rect")))
	var stats: Dictionary = stack.get_overlay_image_stats(0, "user://camera_stack_probe.png")
	check("probe: the overlay's own picture has the drawn item (alpha, box, saved png)", stats.get("pixels_with_alpha", 0) > 2000 and stats.get("pixels_with_alpha", 0) < 3000 and stats.get("average_alpha", 0.0) > 0.02 and stats.get("average_alpha", 0.0) < 0.06 and str(stats.get("saved", "")).ends_with("camera_stack_probe.png"), str(stats))
	var report: Array = stack.get_subtree_report(holder, 0)
	var found_centre := false
	var found_hud_culled := false
	for r in report:
		if r.path.ends_with("/" + centre.name) and r.culled_by_overlay_mask == "(no)" and r.get("rect_in_overlay", "") != "" and r.effective_alpha > 0.99:
			found_centre = true
		if r.class == "ColorRect" and r.culled_by_overlay_mask != "(no)":
			found_hud_culled = true
	check("probe: subtree report lists the item with its overlay rectangle and alpha, and the HUD as culled by the overlay mask", found_centre and found_hud_culled, str(report))
	var node3d := Node3D.new()
	host.add_child(node3d)
	var below3d := square(node3d, RED, 10, 32)
	var report3: Array = stack.get_subtree_report(node3d, 0)
	check("probe: a canvas item below a Node3D is reported as on the root canvas, with the Node3D note", report3.size() == 2 and "Node3D" in str(report3[0].get("note", "")) and report3[1].canvas_layer_node == "(root canvas)", str(report3))
	node3d.queue_free()
	over.position = Vector3(4, 1, 10)
	await frames(6)
	check_px("the item moves with the overlay camera (45 px to the left)", 115, 90, RED)
	check_px("... and the middle is empty now", 165, 90, GREY)
	over.position = Vector3(3, 1, 10)

	# The base camera that is not current: the overlay draws nothing, and canvases handed to it do not fall back to the base view.
	var base2 := Camera3D.new()
	base2.position = Vector3(0, 0, 6)
	base2.cull_mask = 1
	world.add_child(base2)
	var layer := CanvasLayer.new()
	var rect := ColorRect.new()
	rect.color = BLUE
	rect.position = Vector2(20, 120)
	rect.size = Vector2(40, 40)
	rect.visibility_layer = 32
	layer.add_child(rect)
	host.add_child(layer)
	ov.canvas_layers = [stack.get_path_to(layer)]
	await frames(6)
	check_px("canvas handed to the overlay is drawn", 40, 140, BLUE)
	base2.make_current()
	await frames(6)
	check("base camera not current: overlay not active", not stack.is_overlay_active(0))
	check_px("... its world items are not drawn", 160, 90, GREY)
	check_px("... and its canvas does not fall back to the base view", 40, 140, GREY)
	info = stack.get_debug_info()
	check("debug info: suspended with a reason", info.overlays[0].suspended and info.overlays[0].suspended_reason == "base camera not current" and not info.base_camera_current)
	base.make_current()
	await frames(6)
	check("base camera current again: overlay active", stack.is_overlay_active(0))
	check_px("... draws the item again", 160, 90, RED)
	check_px("... and the canvas", 40, 140, BLUE)
	stack.queue_free()
	world.queue_free()
	holder.queue_free()
	layer.queue_free()


func test_lacto_3d() -> void:
	print("--- persistent orthographic Camera3D overlay far from the origin (the shape of the Lacto camera) ---")
	await new_host()
	host.own_world_3d = true
	var world := Node3D.new()
	host.add_child(world)
	var we := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = GREY
	we.environment = env
	world.add_child(we)
	var base := Camera3D.new()
	base.position = Vector3(0, 0, 6)
	base.cull_mask = 1048527 # Everything but Unity layers 5 and 6.
	world.add_child(base)
	var over := Camera3D.new()
	over.projection = Camera3D.PROJECTION_ORTHOGONAL
	over.size = 10
	over.near = 1
	over.far = 30
	over.cull_mask = 32
	over.current = false
	over.position = Vector3(0, 0, 200)
	world.add_child(over)
	var holder := Node3D.new() # Like the portrait holder: the meshes are below another node of the main world.
	holder.position = Vector3(0, 0, 180)
	world.add_child(holder)
	box(holder, RED, Vector3(4, 4, 4), Vector3.ZERO, 32)
	var behind := box(world, BLUE, Vector3(4, 4, 4), Vector3(0, 0, 100), 32) # 100 units away: out of the far plane.
	var wrong_layer := box(world, GREEN, Vector3(2, 2, 2), Vector3(3, 0, 185), 1) # In front of the overlay camera, but on another layer.
	var stack := CameraStack.new()
	base.add_child(stack)
	var ov := stack.add_overlay(stack.get_path_to(over))
	ov.render_shadows = false
	await frames(6)
	check("overlay active", stack.is_overlay_active(0))
	check_px("the overlay draws the layer 32 mesh that lives in the main world, below another node", 160, 90, RED)
	check_px("... not the one beyond the far plane, not the one on another layer (the base camera sees no layer 32 object)", 10, 10, GREY)
	var info: Dictionary = stack.get_debug_info()
	var o: Dictionary = info.overlays[0]
	check("probe: the overlay shares the 3D world of the base view", o.world_3d_shared and not o.own_world_3d and not o.disable_3d)
	check("probe: counts the layer 32 meshes, one in the view volume", o.visual_instances_on_cull_mask == 2 and o.visual_instances_in_frustum == 1, str(o.visual_instances_on_cull_mask) + " / " + str(o.visual_instances_in_frustum))
	var sample_ok := false
	for smp in o.visual_instances_sample:
		if smp.get("in_frustum", false) and smp.layers == 32 and smp.layer_in_cull_mask and smp.mesh and smp.depth_from > 1.0 and smp.depth_to < 30.0:
			sample_ok = true
	check("probe: the visible mesh is listed with layers, depth in front of the camera and mesh yes", sample_ok, str(o.visual_instances_sample))
	var report: Array = stack.get_subtree_report(holder, 0)
	check("probe: subtree report of the holder lists the mesh in the frustum", report.size() == 2 and report[1].get("in_frustum", false), str(report))
	# The camera looks away (a wrong sign after a mirrored axis): nothing is in the view volume any more.
	over.rotate_y(PI)
	await frames(6)
	check_px("camera turned around: nothing drawn", 160, 90, GREY)
	info = stack.get_debug_info()
	check("probe: ... and the probe says nothing is in the view volume", info.overlays[0].visual_instances_in_frustum == 0)
	behind.queue_free()
	wrong_layer.queue_free()
	stack.queue_free()
	world.queue_free()


func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	var all := args.is_empty()
	if all or "2d" in args:
		await test_2d()
	if all or "3d" in args:
		await test_3d()
	if all or "quality" in args:
		await test_3d_quality()
		await test_2d_quality()
		await test_3d_base_lighting()
	if all or "world2d" in args:
		await test_3d_world_2d()
		await test_lacto_3d()
	print("RESULT ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	get_tree().quit(1 if failures else 0)
