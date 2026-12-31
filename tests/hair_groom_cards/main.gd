extends SceneTree

# Does a groom drawn with hair cards look like the same groom drawn with strands? A made-up groom (a bald sphere of 0.1 m with hair
# that follows the scalp and then falls) is drawn both ways at several distances, and these numbers are compared:
#   silhouette : pixels of hair plus head that are not background
#   scalp      : share of the head that shows through the hair (head painted flat magenta; partly see-through strands count partly)
#   coverage   : pixels of the hair alone that are not background (holes count as background)
#   color      : mean color of the hair pixels (same light, same background)
# Pictures (strands left, cards right) go to --out (default user://). Exit code 1 when a number is off by more than the limits below.
# godot --path tests/hair_groom_cards -- --strands=20000 --out=/tmp/cards

const SIZE := 640
const DISTANCES := [1.2, 3.0, 6.0, 12.0]
const SILHOUETTE_LIMIT := 0.05 # relative
const SCALP_LIMIT := 0.05 # absolute share; cards may hide the head more than strands do, not show more of it
const COVERAGE_LIMIT := 0.08 # relative
const COLOR_LIMIT := 0.10 # relative, per channel
const BACKGROUND := Color(0.12, 0.13, 0.15)

var failures := 0
var cam: Camera3D
var head: MeshInstance3D
var strands_node: HairGroom3D
var cards_node: HairGroom3D

func arg(name: String, default: String) -> String:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--" + name + "="):
			return a.substr(name.length() + 3)
	return default

func make_groom(n: int) -> HairGroom:
	# Same rules as hair_stress/make_grooms.py: roots on the upper sphere, strands follow the scalp and then fall.
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	var offsets := PackedInt32Array()
	var pts := PackedVector3Array()
	for s in n:
		offsets.append(s * 14)
		var polar := acos(rng.randf_range(0.12, 1.0))
		var around := rng.randf_range(0.0, TAU)
		var d := Vector3(sin(polar) * cos(around), cos(polar), -sin(polar) * sin(around)) # y up
		var p := d * 0.1
		var v := (d + Vector3(0, -0.2, 0)).normalized() * 0.01
		for k in 14:
			pts.append(p)
			p += v
			if p.length() < 0.1:
				p = p.normalized() * 0.1
			v += Vector3(0, -0.0035, 0) + Vector3(rng.randfn(0, 0.0002), rng.randfn(0, 0.0002), rng.randfn(0, 0.0002))
			if v.length() > 0.012:
				v = v.normalized() * 0.012
	offsets.append(n * 14)
	var g := HairGroom.new()
	g.strand_offsets = offsets
	g.points = pts
	return g

func _initialize() -> void:
	_run.call_deferred()

func is_background(c: Color) -> bool:
	return absf(c.r - BACKGROUND.r) + absf(c.g - BACKGROUND.g) + absf(c.b - BACKGROUND.b) < 0.03

func is_magenta(c: Color) -> bool:
	return c.r > 0.8 and c.b > 0.8 and c.g < 0.2

func shoot(show_head: bool, show_strands: bool, show_cards: bool) -> Image:
	head.visible = show_head
	strands_node.visible = show_strands
	cards_node.visible = show_cards
	for i in 4:
		await process_frame
	return root.get_texture().get_image()

# How much of the head shows through the hair at a pixel: 1 for pure head color (magenta: red and blue high, green low), 0 for hair
# (brown, or white at a highlight).
func show_through(c: Color) -> float:
	return clampf(minf(c.r, c.b) - c.g, 0.0, 1.0)

# Pixel numbers of one picture: [non-background, magenta, mean color of non-background non-magenta pixels, count of those]
func count(img: Image) -> Dictionary:
	var non_bg := 0
	var magenta := 0
	var hair := 0
	var sum := Vector3()
	var through := 0.0
	for y in img.get_height():
		for x in img.get_width():
			var c := img.get_pixel(x, y)
			if is_background(c):
				continue
			non_bg += 1
			through += show_through(c)
			if is_magenta(c):
				magenta += 1
			else:
				hair += 1
				sum += Vector3(c.r, c.g, c.b)
	return {"non_bg": non_bg, "magenta": magenta, "hair": hair, "color": sum / maxf(hair, 1), "through": through}

func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
	print(("ok   " if ok else "FAIL ") + what)

func _run() -> void:
	var n := arg("strands", "20000").to_int()
	var out := arg("out", "user://")
	var groom := make_groom(n)

	root.size = Vector2i(SIZE, SIZE)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = BACKGROUND
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.5, 0.55, 0.65)
	env.ambient_light_energy = 0.4
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-35, 40, 0)
	sun.light_energy = 2.5
	root.add_child(sun)
	cam = Camera3D.new()
	cam.fov = 30
	root.add_child(cam)
	head = MeshInstance3D.new()
	var sphere := SphereMesh.new()
	sphere.radius = 0.1
	sphere.height = 0.2
	head.mesh = sphere
	var flat := StandardMaterial3D.new()
	flat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	flat.albedo_color = Color(1, 0, 1)
	head.material_override = flat
	root.add_child(head)

	strands_node = HairGroom3D.new()
	strands_node.groom = groom
	strands_node.strand_width = 0.0007
	strands_node.lod_levels = 1
	root.add_child(strands_node)
	cards_node = HairGroom3D.new()
	cards_node.groom = groom
	cards_node.strand_width = 0.0007
	cards_node.lod_levels = 1
	cards_node.lod_distance = 0.001 # the strand level ends at once: only cards are seen
	cards_node.card_enabled = true
	root.add_child(cards_node)
	await process_frame
	print("groom: %d strands; cards: %d (layers %d, width %.3f m)" % [groom.get_strand_count(), cards_node.get_card_count(), cards_node.card_layers, cards_node.card_width])

	for distance: float in DISTANCES:
		cam.position = Vector3(0, 0.03, distance)
		cam.look_at(Vector3(0, -0.04, 0))
		var s_all := count(await shoot(true, true, false))
		var c_all := count(await shoot(true, false, true))
		var head_only := count(await shoot(true, false, false))
		var s_hair := count(await shoot(false, true, false))
		var c_hair := count(await shoot(false, false, true))
		var s_img := await shoot(true, true, false)
		var c_img := await shoot(true, false, true)

		var montage := Image.create(SIZE * 2, SIZE, false, Image.FORMAT_RGB8)
		montage.blit_rect(s_img, Rect2i(0, 0, SIZE, SIZE), Vector2i(0, 0))
		montage.blit_rect(c_img, Rect2i(0, 0, SIZE, SIZE), Vector2i(SIZE, 0))
		montage.save_png(out.path_join("cards_%02dm.png" % int(distance)))

		var s_scalp: float = s_all.through / maxf(head_only.through, 1)
		var c_scalp: float = c_all.through / maxf(head_only.through, 1)
		print("--- %.1f m (head %d px)" % [distance, head_only.magenta])
		print("silhouette strands %d cards %d | scalp visible %.3f / %.3f | coverage %d / %d | color %s / %s" % [s_all.non_bg, c_all.non_bg, s_scalp, c_scalp, s_hair.non_bg, c_hair.non_bg, s_hair.color, c_hair.color])
		check(absf(c_all.non_bg / float(s_all.non_bg) - 1.0) <= SILHOUETTE_LIMIT, "%.0f m silhouette within %d %%" % [distance, SILHOUETTE_LIMIT * 100])
		check(c_scalp <= s_scalp + SCALP_LIMIT, "%.0f m cards show no more scalp than strands (+%d points; cards %.3f, strands %.3f)" % [distance, SCALP_LIMIT * 100, c_scalp, s_scalp])
		check(absf(c_hair.non_bg / float(s_hair.non_bg) - 1.0) <= COVERAGE_LIMIT, "%.0f m coverage within %d %%" % [distance, COVERAGE_LIMIT * 100])
		var color_off := 0.0
		for ch in 3:
			color_off = maxf(color_off, absf(c_hair.color[ch] / maxf(s_hair.color[ch], 0.001) - 1.0))
		check(color_off <= COLOR_LIMIT, "%.0f m mean color within %d %% (off by %.0f %%)" % [distance, COLOR_LIMIT * 100, color_off * 100])
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)
