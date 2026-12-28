# Nested CanvasGroups: the pictures with an inner group (or several, or a deeper one) must equal the picture of a single group with the
# same children. Needs a window (renderer): xvfb-run godot --rendering-driver opengl3 --rendering-method gl_compatibility
# --resolution 400x300 --path tools/godot-noa/tests/nested_canvas_groups -s run.gd (also run it with the Vulkan renderers).
extends SceneTree

var modes := ["flat", "nested", "deep", "sibling_first", "sibling_after", "inner_modulate", "two_inner"]
var idx := 0
var frames := 0
var scene: Node
var imgs := {}
func poly(color: Color, pos: Vector2) -> Polygon2D:
	var p := Polygon2D.new()
	p.polygon = PackedVector2Array([Vector2(0,-60), Vector2(40,-40), Vector2(60,0), Vector2(40,40), Vector2(0,60), Vector2(-40,40), Vector2(-60,0), Vector2(-40,-40)])
	p.color = color
	p.position = pos
	return p
func build(mode: String) -> Node:
	var s := Node2D.new()
	var bg := ColorRect.new(); bg.color = Color(0.1, 0.2, 0.5); bg.size = Vector2(400, 300); s.add_child(bg)
	var outer := CanvasGroup.new()
	outer.modulate = Color(1, 1, 1, 0.8)
	s.add_child(outer)
	var a := poly(Color.RED, Vector2(110, 150))
	var b := poly(Color.YELLOW, Vector2(200, 150))
	var c := poly(Color.GREEN, Vector2(290, 150))
	match mode:
		"flat":
			outer.add_child(a); outer.add_child(b); outer.add_child(c)
		"nested":
			var i := CanvasGroup.new(); outer.add_child(i); i.add_child(a); i.add_child(b); outer.add_child(c)
		"deep":
			var i := CanvasGroup.new(); outer.add_child(i)
			var j := CanvasGroup.new(); i.add_child(j); j.add_child(a); j.add_child(b); outer.add_child(c)
		"sibling_first":
			outer.add_child(a)
			var i := CanvasGroup.new(); outer.add_child(i); i.add_child(b); outer.add_child(c)
		"sibling_after":
			var i := CanvasGroup.new(); outer.add_child(i); i.add_child(a); outer.add_child(b); outer.add_child(c)
		"inner_modulate":
			var i := CanvasGroup.new(); outer.add_child(i); i.add_child(a); i.add_child(b); outer.add_child(c)
		"two_inner":
			var i := CanvasGroup.new(); outer.add_child(i); i.add_child(a)
			var j := CanvasGroup.new(); outer.add_child(j); j.add_child(b); outer.add_child(c)
	return s
func _process(_d: float) -> bool:
	frames += 1
	if scene == null:
		scene = build(modes[idx]); root.add_child(scene); frames = 0
		return false
	if frames < 4: return false
	imgs[modes[idx]] = root.get_texture().get_image()
	scene.queue_free(); scene = null
	idx += 1
	if idx >= modes.size():
		var ref: Image = imgs["flat"]
		var failed := 0
		# The flat picture itself must show the polygons (not just the background).
		if ref.get_pixel(110, 150).is_equal_approx(ref.get_pixel(5, 5)):
			print("FAIL flat picture shows no polygon")
			failed += 1
		for m in modes:
			var d := 0
			var im: Image = imgs[m]
			for y in ref.get_height():
				for x in ref.get_width():
					var p := ref.get_pixel(x, y)
					var q := im.get_pixel(x, y)
					if absf(p.r - q.r) + absf(p.g - q.g) + absf(p.b - q.b) > 0.02:
						d += 1
			if d > 0:
				print("FAIL ", m, ": ", d, " pixels differ from the flat group")
				failed += 1
		print("RESULT: ", "PASS" if failed == 0 else "FAIL")
		quit(failed)
	return false
