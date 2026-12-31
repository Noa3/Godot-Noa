# Nested CanvasGroups. Every group has its own back buffer, so a group inside a group must give the same picture as the same drawing without
# the groups around it, and the alpha of every group level must apply once.
# Needs a window (renderer): xvfb-run godot --rendering-driver opengl3 --rendering-method gl_compatibility --resolution 400x300
# --path tools/godot-noa/tests/nested_canvas_groups -s run.gd (also run it with the Vulkan renderers: --rendering-method forward_plus / mobile).
extends SceneTree

const BG := Color(0.1, 0.2, 0.5)
var modes := [
	"plain", "group", "nested", "deep3", "deep4", "deep5", "sibling_first", "sibling_after", "two_inner", "in_between",
	"clip_plain", "clip_in_group", "clip_in_nested", "group_in_clip",
	"alpha",
]
var idx := 0
var frames := 0
var scene: Node
var imgs := {}
var failed := 0


func poly(color: Color, pos: Vector2, radius := 60.0) -> Polygon2D:
	var p := Polygon2D.new()
	var pts := PackedVector2Array()
	for i in 8:
		pts.push_back(Vector2.from_angle(TAU * i / 8.0 + TAU / 16.0) * radius * 1.08)
	p.polygon = pts
	p.color = color
	p.position = pos
	return p


func group() -> CanvasGroup:
	return CanvasGroup.new()


# Three overlapping polygons a, b, c (b over a, c over b), put in groups as the mode says.
func build(mode: String) -> Node:
	var s := Node2D.new()
	var bg := ColorRect.new()
	bg.color = BG
	bg.size = Vector2(400, 300)
	s.add_child(bg)
	var a := poly(Color.RED, Vector2(110, 150))
	var b := poly(Color.YELLOW, Vector2(200, 150))
	var c := poly(Color.GREEN, Vector2(290, 150))
	match mode:
		"plain":
			s.add_child(a)
			s.add_child(b)
			s.add_child(c)
		"group":
			var o := group()
			s.add_child(o)
			o.add_child(a)
			o.add_child(b)
			o.add_child(c)
		"nested":
			var o := group()
			s.add_child(o)
			var i := group()
			o.add_child(i)
			i.add_child(a)
			i.add_child(b)
			o.add_child(c)
		"deep3", "deep4", "deep5":
			var levels := int(mode.substr(4))
			var o := group()
			s.add_child(o)
			var inner: Node = o
			for l in levels - 1:
				var g := group()
				inner.add_child(g)
				inner = g
			inner.add_child(a)
			inner.add_child(b)
			o.add_child(c)
		"sibling_first":
			var o := group()
			s.add_child(o)
			o.add_child(a)
			var i := group()
			o.add_child(i)
			i.add_child(b)
			o.add_child(c)
		"sibling_after":
			var o := group()
			s.add_child(o)
			var i := group()
			o.add_child(i)
			i.add_child(a)
			o.add_child(b)
			o.add_child(c)
		"two_inner":
			var o := group()
			s.add_child(o)
			var i := group()
			o.add_child(i)
			i.add_child(a)
			var j := group()
			o.add_child(j)
			j.add_child(b)
			o.add_child(c)
		"in_between":
			var o := group()
			s.add_child(o)
			o.add_child(a)
			var i := group()
			o.add_child(i)
			i.add_child(b)
			var j := group()
			i.add_child(j)
			j.add_child(c)
		"clip_plain", "clip_in_group", "clip_in_nested":
			var host: Node = s
			if mode != "clip_plain":
				var o := group()
				s.add_child(o)
				host = o
			if mode == "clip_in_nested":
				var i := group()
				host.add_child(i)
				host = i
			# A mask that clips its children (also a group of the renderer) with a big square under it.
			var mask := poly(Color.WHITE, Vector2(200, 150), 90.0)
			mask.clip_children = CanvasItem.CLIP_CHILDREN_AND_DRAW
			host.add_child(mask)
			var square := Polygon2D.new()
			square.polygon = PackedVector2Array([Vector2(-130, -40), Vector2(130, -40), Vector2(130, 40), Vector2(-130, 40)])
			square.color = Color.ORANGE
			mask.add_child(square)
		"group_in_clip":
			# The group inside the item that clips (the other way round than above); the same picture as "clip_plain".
			var mask := poly(Color.WHITE, Vector2(200, 150), 90.0)
			mask.clip_children = CanvasItem.CLIP_CHILDREN_AND_DRAW
			s.add_child(mask)
			var g := group()
			mask.add_child(g)
			var square := Polygon2D.new()
			square.polygon = PackedVector2Array([Vector2(-130, -40), Vector2(130, -40), Vector2(130, 40), Vector2(-130, 40)])
			square.color = Color.ORANGE
			g.add_child(square)
		"alpha":
			# The alpha of each level applies to what is inside it: outer 0.8 (child c), inner 0.5 (children a and b, which do not overlap here).
			var o := group()
			o.self_modulate = Color(1, 1, 1, 0.8)
			s.add_child(o)
			var i := group()
			i.self_modulate = Color(1, 1, 1, 0.5)
			o.add_child(i)
			var a2 := poly(Color.RED, Vector2(70, 150), 40.0)
			var b2 := poly(Color.YELLOW, Vector2(160, 150), 40.0)
			i.add_child(a2)
			i.add_child(b2)
			var c2 := poly(Color.GREEN, Vector2(300, 150), 40.0)
			o.add_child(c2)
	return s


func _process(_d: float) -> bool:
	frames += 1
	if scene == null:
		scene = build(modes[idx])
		root.add_child(scene)
		frames = 0
		return false
	if frames < 4:
		return false
	imgs[modes[idx]] = root.get_texture().get_image()
	scene.queue_free()
	scene = null
	idx += 1
	if idx < modes.size():
		return false
	check()
	return false


func differs(a: Image, b: Image) -> int:
	var d := 0
	for y in a.get_height():
		for x in a.get_width():
			var p := a.get_pixel(x, y)
			var q := b.get_pixel(x, y)
			# A group's back buffer holds 8 bits, so a round trip may be off by a step or two.
			if absf(p.r - q.r) + absf(p.g - q.g) + absf(p.b - q.b) > 0.03:
				d += 1
	return d


func close_to(p: Color, q: Color) -> bool:
	return absf(p.r - q.r) + absf(p.g - q.g) + absf(p.b - q.b) < 0.04


func check() -> void:
	var ref: Image = imgs["plain"]
	if ref.get_pixel(110, 150).is_equal_approx(ref.get_pixel(5, 5)):
		print("FAIL the plain picture shows no polygon")
		failed += 1
	# A group (or groups inside groups) that changes nothing must not change the picture.
	for m in ["group", "nested", "deep3", "deep4", "deep5", "sibling_first", "sibling_after", "two_inner", "in_between"]:
		var d := differs(ref, imgs[m])
		if d > 0:
			print("FAIL ", m, ": ", d, " pixels differ from the picture without groups")
			failed += 1
	var clip_ref: Image = imgs["clip_plain"]
	if clip_ref.get_pixel(200, 150).is_equal_approx(clip_ref.get_pixel(5, 5)):
		print("FAIL the clipped picture shows nothing")
		failed += 1
	for m in ["clip_in_group", "clip_in_nested", "group_in_clip"]:
		var d := differs(clip_ref, imgs[m])
		if d > 0:
			print("FAIL ", m, ": ", d, " pixels differ from the clipped picture without groups")
			failed += 1
	# Alpha: red and yellow are inside both groups (0.5 * 0.8), green only in the outer group (0.8).
	var al: Image = imgs["alpha"]
	for e in [[Vector2i(70, 150), Color.RED, 0.4], [Vector2i(160, 150), Color.YELLOW, 0.4], [Vector2i(300, 150), Color.GREEN, 0.8]]:
		var want := BG.lerp(e[1], e[2])
		var got := al.get_pixelv(e[0])
		if not close_to(got, want):
			print("FAIL alpha at ", e[0], ": ", got, " expected ", want)
			failed += 1
	print("RESULT: ", "PASS" if failed == 0 else "FAIL")
	quit(failed)
