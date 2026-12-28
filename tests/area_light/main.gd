extends Node3D

# Does the visible surface of an AreaLight3D (area_show_surface) show what the light does?
# Scene "calibrate": a huge area light stands at the end of a white Lambert floor. A floor point near the light sees it in half of its
# hemisphere (known form factor), so floor = albedo * radiance * F tells which radiance the light really has; the visible surface is
# compared with that. Prints "AREA calibrate floor=<v> surface=<v> ... ratio_surface_to_light=<surface * F / floor>" (linear values,
# tone mapping off); the ratio is 1.0 when the surface shows the radiance of the light.
# Other scenes: picture (colour split on a wall), reflect (reflection on floors), follow (changes at run time, shadows), see the functions below.
# User arguments (after "--"): --scene=calibrate|picture|reflect|follow  --energy=<per m2 radiance, default 1>  --no-normalize  --no-surface  --frames=<n>

func _linear_at(img: Image, x: int, y: int) -> float:
	var a := 0.0
	for dy in range(-2, 3):
		for dx in range(-2, 3):
			a += img.get_pixel(x + dx, y + dy).srgb_to_linear().r
	return a / 25.0

func _color_at(img: Image, x: int, y: int) -> Color:
	var r := 0.0
	var g := 0.0
	var b := 0.0
	for dy in range(-2, 3):
		for dx in range(-2, 3):
			var c := img.get_pixel(x + dx, y + dy).srgb_to_linear()
			r += c.r
			g += c.g
			b += c.b
	return Color(r / 25.0, g / 25.0, b / 25.0)

# Radiance of a white Lambert wall point P (wall normal +Z) lit by the 4 x 2 m area light at the origin: integral over the light of
# L * cos_wall * cos_light / r^2 / PI, with L = energy / area * PI (the radiance a Lambert wall must have to show this much light) times the picture colour
# (image-left = world +X is red, the other half blue), inverse square attenuation. Linear colour.
func _wall_reference(p: Vector3, energy: float, left: Color, right: Color) -> Color:
	var radiance := energy / 8.0 * PI
	var n := 200
	var total := Vector3()
	for iy in n:
		for ix in n:
			var x := (ix + 0.5) / n * 4.0 - 2.0
			var y := (iy + 0.5) / n * 2.0 - 1.0
			var d := Vector3(x, y, 0) - p
			var r2 := d.length_squared()
			var c := d.z / sqrt(r2)
			var w := c * c / r2 * (4.0 / n) * (2.0 / n)
			var col := left if x > 0.0 else right
			total += Vector3(col.r, col.g, col.b) * w
	total *= radiance / PI
	return Color(total.x, total.y, total.z)

func _frames(n: int) -> void:
	for i in n:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw

# Scene "picture": a 4 x 2 m area light with a picture (left half red, right half blue, in image coordinates) shines at a white wall
# 3 m away. Camera A (between light and wall) sees the lit wall, camera B (in front of the light) sees the visible surface.
# Prints "AREA picture wall(-1.5)=<colour> wall(1.5)=<colour> surface(-1)=<colour> surface(1)=<colour>" with world x in brackets.
func _picture(args: PackedStringArray, frames: int) -> void:
	var energy := 8.0
	for a in args:
		if a.begins_with("--le="):
			energy = float(a.substr(5))
	var colour_left := Color(1, 0.1, 0.1)
	var colour_right := Color(0.1, 0.1, 1)
	if "--no-texture" in args:
		colour_left = Color(1, 1, 1)
		colour_right = Color(1, 1, 1)
	for a in args:
		if a.begins_with("--uniform="):
			var v := a.substr(10).split_floats(",")
			colour_left = Color(v[0], v[1], v[2]) # whole picture one colour (sRGB), tests the texture brightness
			colour_right = colour_left
	var img := Image.create(64, 32, false, Image.FORMAT_RGB8)
	for y in 32:
		for x in 64:
			img.set_pixel(x, y, colour_left if x < 32 else colour_right)
	var light := AreaLight3D.new()
	light.area_size = Vector2(4, 2)
	light.area_range = 50.0
	light.area_attenuation = 2.0 # inverse square, the physical case the reference below uses
	if not ("--no-texture" in args):
		light.area_texture = ImageTexture.create_from_image(img)
	light.light_energy = energy
	light.area_show_surface = not ("--no-surface" in args)
	add_child(light)
	var wall := MeshInstance3D.new()
	var quad := QuadMesh.new()
	quad.size = Vector2(40, 40)
	wall.mesh = quad
	var m := StandardMaterial3D.new()
	m.albedo_color = Color(1, 1, 1)
	m.roughness = 1.0
	m.metallic_specular = 0.0
	wall.material_override = m
	var wall_z := -3.0
	for a in args:
		if a.begins_with("--dist="):
			wall_z = -float(a.substr(7))
	var px := -wall_z * 0.5 # measured at x = -px and +px
	wall.position = Vector3(0, 0, wall_z)
	add_child(wall) # faces +Z, towards the light
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, wall_z * 0.5)
	cam.rotation = Vector3(0, 0, 0) # looks along -Z
	cam.fov = 70
	add_child(cam)
	await _frames(frames)
	var shot := get_viewport().get_texture().get_image()
	var wl := _color_at(shot, int(cam.unproject_position(Vector3(-px, 0, wall_z)).x), int(cam.unproject_position(Vector3(-px, 0, wall_z)).y))
	var wr := _color_at(shot, int(cam.unproject_position(Vector3(px, 0, wall_z)).x), int(cam.unproject_position(Vector3(px, 0, wall_z)).y))
	cam.position = Vector3(0, 0, -4)
	cam.look_at(Vector3(0, 0, 0))
	await _frames(frames)
	shot = get_viewport().get_texture().get_image()
	var sl := _color_at(shot, int(cam.unproject_position(Vector3(-1, 0, 0)).x), int(cam.unproject_position(Vector3(-1, 0, 0)).y))
	var sr := _color_at(shot, int(cam.unproject_position(Vector3(1, 0, 0)).x), int(cam.unproject_position(Vector3(1, 0, 0)).y))
	var ref_l := _wall_reference(Vector3(-px, 0, wall_z), energy, colour_left.srgb_to_linear(), colour_right.srgb_to_linear())
	var ref_r := _wall_reference(Vector3(px, 0, wall_z), energy, colour_left.srgb_to_linear(), colour_right.srgb_to_linear())
	print("AREA reference wall(-1.5)=(%.3f, %.3f, %.3f) wall(1.5)=(%.3f, %.3f, %.3f)" % [ref_l.r, ref_l.g, ref_l.b, ref_r.r, ref_r.g, ref_r.b])
	print("AREA picture wall(-1.5)=(%.2f, %.2f, %.2f) wall(1.5)=(%.2f, %.2f, %.2f) surface(-1)=(%.2f, %.2f, %.2f) surface(1)=(%.2f, %.2f, %.2f)" % [wl.r, wl.g, wl.b, wr.r, wr.g, wr.b, sl.r, sl.g, sl.b, sr.r, sr.g, sr.b])
	get_tree().quit()

# Scene "reflect": a 4 x 2 m picture light (red half at world +X, blue at -X) hangs 2 m above a white floor and faces down. A camera
# at (0, 0.8, 3) sees the mirror image of the light in the floor. Prints the floor colour at the specular point of the light points x=+0.8 and x=-0.8
# (reflection, should be red on +X side for a mirror, blurred and dimmer for rough floors) and the diffuse floor colour under the light.
# Options: --metal (white metal floor, reflection only)  --rough=<floor roughness, default 0.05>  --le=<energy>  --no-texture  --no-surface
func _reflect(args: PackedStringArray, frames: int) -> void:
	var rough := 0.05
	var energy := 8.0
	for a in args:
		if a.begins_with("--rough="):
			rough = float(a.substr(8))
		elif a.begins_with("--le="):
			energy = float(a.substr(5))
	var img := Image.create(64, 32, false, Image.FORMAT_RGB8)
	for y in 32:
		for x in 64:
			img.set_pixel(x, y, Color(1, 0.1, 0.1) if x < 32 else Color(0.1, 0.1, 1))
	var light := AreaLight3D.new()
	light.area_size = Vector2(4, 2)
	light.area_range = 50.0
	light.area_attenuation = 2.0
	if not ("--no-texture" in args):
		light.area_texture = ImageTexture.create_from_image(img)
	light.light_energy = energy
	light.area_show_surface = not ("--no-surface" in args)
	light.position = Vector3(0, 2, 0)
	light.rotation_degrees = Vector3(-90, 0, 0) # -Z (emission) now points down
	add_child(light)
	var floor_mesh := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(40, 40)
	floor_mesh.mesh = pm
	var m := StandardMaterial3D.new()
	m.albedo_color = Color(1, 1, 1)
	m.roughness = rough
	if "--metal" in args:
		m.metallic = 1.0 # no diffuse light, the floor shows only the reflection
	floor_mesh.material_override = m
	add_child(floor_mesh)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0.8, 3)
	add_child(cam)
	cam.look_at(Vector3(0, 0, 1.5))
	cam.fov = 60
	await _frames(frames)
	var shot := get_viewport().get_texture().get_image()
	var zs := 3.0 * (1.0 - 0.8 / 2.8) # specular point for a light at height 2, camera at 0.8
	var pts := [Vector3(0.8 * 0.8 / 2.8, 0, zs), Vector3(-0.8 * 0.8 / 2.8, 0, zs), Vector3(0.8, 0, 0), Vector3(-0.8, 0, 0)]
	var out := []
	for pt in pts:
		var sp := cam.unproject_position(pt)
		out.append(_color_at(shot, int(sp.x), int(sp.y)))
	print("AREA reflect rough=%.2f spec(+0.8)=(%.3f, %.3f, %.3f) spec(-0.8)=(%.3f, %.3f, %.3f) under(+0.8)=(%.3f, %.3f, %.3f) under(-0.8)=(%.3f, %.3f, %.3f)" % [rough,
			out[0].r, out[0].g, out[0].b, out[1].r, out[1].g, out[1].b, out[2].r, out[2].g, out[2].b, out[3].r, out[3].g, out[3].b])
	get_tree().quit()

# Scene "follow": the visible surface must follow every change of the light at run time and must not block its own light. A 2 x 2 m light
# faces a white wall 2 m away. The surface colour (camera in front of the light, looking at it from the side of the wall) and the wall colour
# (camera between light and wall) are read after each change. With --shadow the light casts shadows: the wall must stay as bright as without.
func _follow(args: PackedStringArray, frames: int) -> void:
	var light := AreaLight3D.new()
	light.area_size = Vector2(2, 2)
	light.area_range = 50.0
	light.area_attenuation = 2.0
	light.light_energy = 2.0
	light.shadow_enabled = "--shadow" in args
	light.area_show_surface = true
	add_child(light)
	var wall := MeshInstance3D.new()
	var quad := QuadMesh.new()
	quad.size = Vector2(40, 40)
	wall.mesh = quad
	var m := StandardMaterial3D.new()
	m.roughness = 1.0
	m.metallic_specular = 0.0
	wall.material_override = m
	wall.position = Vector3(0, 0, -2)
	add_child(wall)
	var cam := Camera3D.new()
	cam.fov = 70
	add_child(cam)
	var steps := {
		"start": func(): pass,
		"red": func(): light.light_color = Color(1, 0, 0),
		"energy x2": func(): light.light_energy = 4.0,
		"texture gray": func(): light.area_texture = ImageTexture.create_from_image(_flat(Color(0.5, 0.5, 0.5))),
		"texture swap blue": func(): light.area_texture = ImageTexture.create_from_image(_flat(Color(0, 0, 1))),
		"size 1 x 1": func(): light.area_size = Vector2(1, 1),
		"no normalize": func(): light.area_normalize_energy = false,
		"negative": func(): light.light_negative = true,
		"off": func(): light.light_negative = false; light.area_show_surface = false,
	}
	for name in steps:
		steps[name].call()
		cam.position = Vector3(0, 0, -1)
		cam.rotation = Vector3()
		await _frames(frames)
		var shot := get_viewport().get_texture().get_image()
		var wc := _color_at(shot, int(cam.unproject_position(Vector3(0.7, 0.2, -2)).x), int(cam.unproject_position(Vector3(0.7, 0.2, -2)).y))
		cam.position = Vector3(0, 0, -3)
		cam.look_at(Vector3(0, 0, 0))
		await _frames(frames)
		shot = get_viewport().get_texture().get_image()
		var sc := _color_at(shot, int(cam.unproject_position(Vector3(0.2, 0.1, 0)).x), int(cam.unproject_position(Vector3(0.2, 0.1, 0)).y))
		print("AREA follow %-18s wall=(%.3f, %.3f, %.3f) surface=(%.3f, %.3f, %.3f) child_count=%d" % [name, wc.r, wc.g, wc.b, sc.r, sc.g, sc.b, light.get_child_count(true)])
	get_tree().quit()

func _flat(c: Color) -> Image:
	var img := Image.create(16, 16, false, Image.FORMAT_RGB8)
	img.fill(c)
	return img

func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	var radiance := 1.0
	var frames := 20
	var scene := "calibrate"
	for a in args:
		if a.begins_with("--energy="):
			radiance = float(a.substr(9))
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))
		elif a.begins_with("--scene="):
			scene = a.substr(8)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	if scene == "follow":
		await _follow(args, frames)
		return
	if scene == "reflect":
		await _reflect(args, frames)
		return
	if scene == "picture":
		await _picture(args, frames)
		return

	var size := Vector2(40, 40)
	var light := AreaLight3D.new()
	light.area_size = size
	light.area_range = 50.0
	light.area_normalize_energy = not ("--no-normalize" in args)
	light.light_energy = radiance * (1.0 if not light.area_normalize_energy else size.x * size.y)
	light.area_attenuation = 2.0 # inverse square: the light already has the physical falloff, the radiance of the surface can be compared
	light.area_show_surface = not ("--no-surface" in args)
	add_child(light)

	var floor_mesh := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(20, 20)
	floor_mesh.mesh = pm
	var m := StandardMaterial3D.new()
	m.albedo_color = Color(1, 1, 1)
	m.roughness = 1.0
	m.metallic_specular = 0.0
	floor_mesh.material_override = m
	floor_mesh.position = Vector3(0, -1, -10) # the floor leaves the light's wall at a right angle
	add_child(floor_mesh)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 1.5, -4)
	add_child(cam)
	cam.look_at(Vector3(0, -0.5, -0.5))
	cam.fov = 50
	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	# A Lambert floor point near the wall of the emitter sees the emitter in half of its hemisphere: form factor F = 0.5 (1 - d / sqrt(d^2 + H^2))
	# for a distance d and a half height H of the emitter; its radiance is albedo * L * F.
	var d := 0.5
	for a in args:
		if a.begins_with("--d="):
			d = float(a.substr(4))
	# Form factor of the 40 x 40 m emitter for the floor point (cosine weighted, numerically).
	var form := 0.0
	var n := 300
	for iy in n:
		for ix in n:
			var ex := (ix + 0.5) / n * 40.0 - 20.0
			var ey := (iy + 0.5) / n * 40.0 - 20.0
			var v := Vector3(ex, ey, 0) - Vector3(0, -1, -d)
			var r2 := v.length_squared()
			var r := sqrt(r2)
			var cos_floor := maxf(v.y / r, 0.0)
			form += cos_floor * absf(v.z) / r / r2 * (40.0 / n) * (40.0 / n) / PI
	var fp := cam.unproject_position(Vector3(0, -1, -d))
	var sp := cam.unproject_position(Vector3(0, 1.0, 0))
	var _unused := 0
	var floor_value := _linear_at(img, int(fp.x), int(fp.y))
	var surface_value := _linear_at(img, int(sp.x), int(sp.y))
	print("AREA %s floor=%.4f surface=%.4f form_factor=%.4f floor_expected_from_surface=%.4f ratio_surface_to_light=%.4f" % [scene, floor_value, surface_value, form, surface_value * form, surface_value * form / maxf(floor_value, 0.0001)])
	get_tree().quit()
