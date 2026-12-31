extends Node2D
## Demo of the 2D tools of the Spline Kit, seen from above: a dirt road with worn edges and a center line, a river with
## banks and stones, a fence with posts, trees along the road, skid marks and a car that drives along the road. Every
## object comes from a Path2D curve and the kit's nodes. All pictures are drawn here in code.
## Run it with F5, or take a picture:
##   godot --path . res://addons/spline_kit/demo/spline_demo_2d.tscn -- --shot=out.png --view=overview|road|river|car

const SIZE := Vector2i(1280, 720)

var _shot := ""
var _view := "overview"
var _road: SplinePath2D
var _car: SplineFollower2D


func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--shot="):
			_shot = a.substr(7)
		elif a.begins_with("--view="):
			_view = a.substr(7)
	_build_ground()
	_build_river()
	_build_road()
	_build_skid_marks()
	_build_fence()
	_build_trees()
	_build_car()
	_place_camera()
	if _shot != "":
		for i in 6:
			await get_tree().process_frame
		get_viewport().get_texture().get_image().save_png(_shot)
		print("saved ", _shot)
		get_tree().quit()


# --- helpers ---------------------------------------------------------------------------------------------------------

func _path(points: Array, widths := PackedFloat32Array()) -> SplinePath2D:
	var p := SplinePath2D.new()
	p.curve = Curve2D.new()
	add_child(p)
	for v: Vector2 in points:
		p.curve.add_point(v)
	if widths.size() == points.size():
		p.point_widths = widths
	return p


func _line(path: Path2D, width: float, color: Color, texture: Texture2D = null, z := 0) -> SplineLine2D:
	var line := SplineLine2D.new()
	line.width = width
	line.default_color = color
	line.segment_length = 6.0
	line.joint_mode = Line2D.LINE_JOINT_ROUND
	line.begin_cap_mode = Line2D.LINE_CAP_ROUND
	line.end_cap_mode = Line2D.LINE_CAP_ROUND
	line.z_index = z
	if texture != null:
		line.texture = texture
		line.texture_mode = Line2D.LINE_TEXTURE_TILE
		line.texture_repeat = CanvasItem.TEXTURE_REPEAT_ENABLED
	path.add_child(line)
	return line


func _noise_tex(seed_value: int, frequency: float, gradient: Gradient, size := 256) -> ImageTexture:
	var gray := DemoTextures.noise(Vector2i(size, size), seed_value, frequency, 4)
	return ImageTexture.create_from_image(DemoTextures.colorize(gray, gradient))


func _ramp(colors: Array, positions: Array) -> Gradient:
	return DemoTextures._gradient(colors, positions)


# --- scene -----------------------------------------------------------------------------------------------------------

func _build_ground() -> void:
	var grass := DemoTextures.grass()
	var sprite := Sprite2D.new()
	sprite.texture = grass
	sprite.texture_repeat = CanvasItem.TEXTURE_REPEAT_ENABLED
	sprite.region_enabled = true
	sprite.region_rect = Rect2(-1600, -900, 3200, 1800)
	sprite.z_index = -10
	add_child(sprite)


func _build_river() -> void:
	var river := _path([Vector2(-900, -150), Vector2(-560, -240), Vector2(-250, -120), Vector2(80, -260), Vector2(420, -170), Vector2(760, -290), Vector2(1000, -200)], PackedFloat32Array([1.0, 1.2, 0.9, 1.3, 1.0, 1.4, 1.2]))
	river.name = "River"
	var bank := _noise_tex(61, 0.05, _ramp([Color(0.5, 0.42, 0.28), Color(0.7, 0.62, 0.42)], [0.0, 1.0]))
	var water := _noise_tex(62, 0.02, _ramp([Color(0.1, 0.32, 0.5), Color(0.2, 0.5, 0.68), Color(0.32, 0.64, 0.8)], [0.0, 0.5, 1.0]))
	_line(river, 118.0, Color(0.85, 0.82, 0.7), bank, -6)
	_line(river, 92.0, Color(0.78, 0.9, 1.0), water, -5)
	var foam := _line(river, 98.0, Color(1, 1, 1, 0.3), null, -4)
	foam.use_point_widths = true
	# Stones on both banks.
	var stone := SplinePiece2D.new()
	stone.texture = _stone_texture()
	var rocks := SplineScatter2D.new()
	rocks.body = stone
	rocks.spacing = 42.0
	rocks.even_spacing = false
	rocks.spacing_jitter = 0.8
	rocks.side = SplineScatter2D.Side.BOTH
	rocks.lateral_offset = 60.0
	rocks.lateral_jitter = 14.0
	rocks.random_rotation_degrees = 180.0
	rocks.align_to_curve = false
	rocks.scale_min = 0.5
	rocks.scale_max = 1.4
	rocks.seed = 5
	rocks.z_index = -3
	river.add_child(rocks)


func _build_road() -> void:
	_road = _path([Vector2(-900, 190), Vector2(-560, 130), Vector2(-230, 240), Vector2(120, 140), Vector2(480, 250), Vector2(820, 150), Vector2(1000, 220)], PackedFloat32Array([1.0, 1.0, 1.0, 1.25, 1.25, 1.0, 1.0]))
	_road.name = "Road"
	var dirt := DemoTextures.dirt()
	var edge := _noise_tex(71, 0.06, _ramp([Color(0.22, 0.34, 0.1), Color(0.34, 0.42, 0.16)], [0.0, 1.0]))
	_line(_road, 124.0, Color(0.7, 0.62, 0.42, 0.75), edge, -3)
	_line(_road, 100.0, Color(1, 1, 1), dirt, -2)
	# Center line: dashes from a texture.
	var dash := Image.create(48, 4, false, Image.FORMAT_RGBA8)
	dash.fill(Color(0, 0, 0, 0))
	dash.fill_rect(Rect2i(0, 0, 28, 4), Color(0.92, 0.9, 0.78, 0.8))
	var center := _line(_road, 4.0, Color.WHITE, ImageTexture.create_from_image(dash), -1)
	center.use_point_widths = false


func _build_skid_marks() -> void:
	# Two tracks cut from the road curve, braking before the bend.
	var curve := _road.curve
	for side in [-1.0, 1.0]:
		var pts := []
		var start := 760.0
		for i in 40:
			var o := start + i * 9.0
			var frame := curve.sample_baked_with_rotation(o, true)
			var wobble := sin(i * 0.5 + side) * 1.2
			pts.push_back(frame.origin + frame.y * (side * 17.0 + wobble))
		var track := _path(pts)
		track.name = "Skid"
		var line := _line(track, 7.0, Color.WHITE, null, 0)
		line.use_point_widths = false
		line.segment_length = 9.0
		var g := Gradient.new()
		g.set_color(0, Color(0.05, 0.04, 0.03, 0.0))
		g.set_color(1, Color(0.05, 0.04, 0.03, 0.0))
		g.add_point(0.25, Color(0.05, 0.04, 0.03, 0.55))
		g.add_point(0.8, Color(0.05, 0.04, 0.03, 0.65))
		line.gradient = g


func _build_fence() -> void:
	var fence := _path([Vector2(-800, 330), Vector2(-420, 300), Vector2(-60, 390), Vector2(300, 340), Vector2(700, 410), Vector2(960, 360)])
	fence.name = "Fence"
	var shadow := _line(fence, 6.0, Color(0, 0, 0, 0.25), null, 1)
	shadow.position = Vector2(4, 6)
	_line(fence, 4.0, Color(0.5, 0.36, 0.2), null, 2)
	var post := SplinePiece2D.new()
	post.texture = _post_texture()
	var posts := SplineScatter2D.new()
	posts.body = post
	posts.spacing = 56.0
	posts.align_to_curve = true
	posts.z_index = 3
	fence.add_child(posts)


func _build_trees() -> void:
	var line_path := _path([Vector2(-880, 60), Vector2(-540, 0), Vector2(-200, 80), Vector2(150, 10), Vector2(520, 90), Vector2(900, 30)])
	line_path.name = "Trees"
	var tree := SplinePiece2D.new()
	tree.texture = _tree_texture()
	var trees := SplineScatter2D.new()
	trees.body = tree
	trees.spacing = 120.0
	trees.even_spacing = false
	trees.spacing_jitter = 0.6
	trees.lateral_jitter = 24.0
	trees.random_rotation_degrees = 180.0
	trees.align_to_curve = false
	trees.scale_min = 0.8
	trees.scale_max = 1.5
	trees.seed = 9
	trees.z_index = 5
	line_path.add_child(trees)


func _build_car() -> void:
	var node := Sprite2D.new()
	node.texture = _car_texture()
	node.z_index = 4
	add_child(node)
	_car = SplineFollower2D.new()
	_car.path = _road.get_path()
	_car.target = NodePath()
	_car.speed = 140.0
	_car.loop_mode = SplineFollower2D.LoopMode.LOOP
	_car.look_ahead = 20.0
	_car.rotation_smoothing = 0.0
	_car.autoplay = _shot == ""
	_car.target = NodePath("")
	_road.add_child(_car)
	_car.target = _car.get_path_to(node)
	_car.distance = 840.0 if _view != "overview" else 1000.0


func _place_camera() -> void:
	var cam := Camera2D.new()
	add_child(cam)
	match _view:
		"road":
			cam.position = Vector2(330, 200)
			cam.zoom = Vector2(1.7, 1.7)
		"river":
			cam.position = Vector2(150, -170)
			cam.zoom = Vector2(1.5, 1.5)
		"car":
			cam.position = _car.get_frame_at(_car.distance).origin
			cam.zoom = Vector2(3.0, 3.0)
		_:
			cam.position = Vector2(20, 100)
			cam.zoom = Vector2(0.95, 0.95)
	cam.make_current()


# --- drawn pictures --------------------------------------------------------------------------------------------------

func _disc(img: Image, center: Vector2, radius: float, color: Color, noise_amount := 0.0, seed_value := 0) -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_value
	for y in img.get_height():
		for x in img.get_width():
			var d := Vector2(x + 0.5, y + 0.5).distance_to(center)
			var edge := radius * (1.0 + noise_amount * sin(atan2(y - center.y, x - center.x) * 7.0 + seed_value))
			if d < edge:
				var shade := 1.0 - (d / edge) * 0.35
				var c := Color(color.r * shade, color.g * shade, color.b * shade, color.a)
				img.set_pixel(x, y, img.get_pixel(x, y).blend(c))


func _tree_texture() -> ImageTexture:
	var img := Image.create(128, 128, false, Image.FORMAT_RGBA8)
	img.fill(Color(0, 0, 0, 0))
	_disc(img, Vector2(70, 72), 46.0, Color(0, 0, 0, 0.28), 0.04, 1)
	_disc(img, Vector2(60, 60), 46.0, Color(0.1, 0.3, 0.09), 0.1, 2)
	_disc(img, Vector2(48, 50), 28.0, Color(0.16, 0.42, 0.12), 0.15, 3)
	_disc(img, Vector2(74, 58), 24.0, Color(0.14, 0.38, 0.1), 0.15, 4)
	_disc(img, Vector2(58, 76), 24.0, Color(0.2, 0.46, 0.14), 0.15, 5)
	_disc(img, Vector2(52, 46), 12.0, Color(0.3, 0.58, 0.2), 0.2, 6)
	return ImageTexture.create_from_image(img)


func _stone_texture() -> ImageTexture:
	var img := Image.create(40, 40, false, Image.FORMAT_RGBA8)
	img.fill(Color(0, 0, 0, 0))
	_disc(img, Vector2(23, 23), 14.0, Color(0, 0, 0, 0.3), 0.1, 1)
	_disc(img, Vector2(19, 19), 14.0, Color(0.5, 0.5, 0.48), 0.2, 3)
	_disc(img, Vector2(16, 16), 6.0, Color(0.68, 0.68, 0.64), 0.2, 4)
	return ImageTexture.create_from_image(img)


func _post_texture() -> ImageTexture:
	var img := Image.create(24, 24, false, Image.FORMAT_RGBA8)
	img.fill(Color(0, 0, 0, 0))
	_disc(img, Vector2(14, 14), 6.0, Color(0, 0, 0, 0.3), 0.0, 1)
	_disc(img, Vector2(12, 12), 6.0, Color(0.55, 0.4, 0.22), 0.05, 2)
	_disc(img, Vector2(10.5, 10.5), 2.5, Color(0.72, 0.56, 0.34), 0.1, 3)
	return ImageTexture.create_from_image(img)


func _car_texture() -> ImageTexture:
	var img := Image.create(72, 40, false, Image.FORMAT_RGBA8)
	img.fill(Color(0, 0, 0, 0))
	img.fill_rect(Rect2i(6, 6, 62, 32), Color(0, 0, 0, 0.28))
	for wheel in [Vector2i(10, 2), Vector2i(48, 2), Vector2i(10, 33), Vector2i(48, 33)]:
		img.fill_rect(Rect2i(wheel.x, wheel.y, 14, 5), Color(0.06, 0.06, 0.06))
	img.fill_rect(Rect2i(4, 5, 62, 30), Color(0.74, 0.12, 0.1))
	img.fill_rect(Rect2i(6, 7, 58, 5), Color(0.86, 0.2, 0.16))
	img.fill_rect(Rect2i(30, 8, 22, 24), Color(0.1, 0.12, 0.16))
	img.fill_rect(Rect2i(34, 10, 10, 20), Color(0.5, 0.62, 0.72))
	img.fill_rect(Rect2i(56, 8, 6, 24), Color(0.2, 0.22, 0.26))
	img.fill_rect(Rect2i(62, 8, 4, 5), Color(1, 0.95, 0.7))
	img.fill_rect(Rect2i(62, 27, 4, 5), Color(1, 0.95, 0.7))
	return ImageTexture.create_from_image(img)
