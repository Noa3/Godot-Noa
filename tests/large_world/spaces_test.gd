extends SceneTree
# Checks WorldSpace3D: converting positions between nested spaces.
# Run: godot --headless --path tests/large_world -s spaces_test.gd   (exit code 0 = all good)

var failures := 0

func check(cond: bool, what: String) -> void:
	if cond:
		print("ok    ", what)
	else:
		failures += 1
		print("FAIL  ", what)

func _space(id: int, parent: int, origin: WorldPosition, scale: float) -> WorldSpace3D:
	var s := WorldSpace3D.new()
	s.space_id = id
	s.parent_space_id = parent
	s.origin_in_parent = origin
	s.unit_scale = scale
	root.add_child(s)
	return s

func _initialize() -> void:
	# Main world (0, meters): a planet at 1.5e11 m. Space 1 = planet, 1 unit = 1 m, center at the origin of that space.
	var planet := _space(1, 0, WorldPosition.from_doubles(1.5e11, 0, 0), 1.0)
	# Space 2 = a ship above the planet, 7000 km from the center, in planet units.
	var ship := _space(2, 1, WorldPosition.from_doubles(7.0e6, 0, 0, 1), 1.0)
	# Space 3 = the ship's interior, 20 units of the ship space from the ship origin, 1 unit = 1 m too.
	var interior := _space(3, 2, WorldPosition.from_doubles(20.0, 0, 0, 2), 1.0)
	# Space 4 = a beetle world: 1 unit is one millimeter of the interior (scale 0.001), seen at 5 m in the interior.
	var beetle := _space(4, 3, WorldPosition.from_doubles(5.0, 1.0, 0, 3), 0.001)
	await process_frame

	check(WorldSpace3D.has_space(4) and not WorldSpace3D.has_space(9), "spaces register themselves")
	check(WorldSpace3D.get_parent_of(4) == 3, "parent of the beetle space")
	# A point 2 m inside the interior, converted all the way to the main world.
	var p := WorldPosition.from_doubles(2.0, 0.5, -1.0, 3)
	var m := WorldSpace3D.convert_position(p, 0)
	var d := m.to_doubles()
	var expect_x := 1.5e11 + 7.0e6 + 20.0 + 2.0
	check(absf(d[0] - expect_x) < 1e-3 and absf(d[1] - 0.5) < 1e-3 and absf(d[2] + 1.0) < 1e-3, "interior -> main world: %s (expected x %f)" % [str(d), expect_x])
	var back := WorldSpace3D.convert_position(m, 3)
	check(back.relative_to(p).length() < 1e-3, "round trip main -> interior is exact to 1 mm (%f m)" % back.relative_to(p).length())
	# Two points 1 mm apart inside the interior stay 1 mm apart after the round trip through the far-away main world.
	var q := WorldPosition.from_doubles(2.001, 0.5, -1.0, 3)
	var qb := WorldSpace3D.convert_position(WorldSpace3D.convert_position(q, 0), 3)
	check(absf(qb.relative_to(back).x - 0.001) < 1e-4, "1 mm apart stays 1 mm apart: %f" % qb.relative_to(back).x)
	# A point in the beetle world: 100 beetle units = 100 mm = 0.1 m in the interior.
	var b := WorldPosition.from_doubles(100.0, 0, 0, 4)
	var bi := WorldSpace3D.convert_position(b, 3)
	check(absf(bi.to_doubles()[0] - 5.1) < 1e-5 and absf(bi.to_doubles()[1] - 1.0) < 1e-5, "beetle space -> interior: %s" % str(bi.to_doubles()))
	check(absf(WorldSpace3D.get_relative_scale(4, 0) - 0.001) < 1e-12, "relative scale beetle -> main: %f" % WorldSpace3D.get_relative_scale(4, 0))
	check(WorldSpace3D.convert_vector(Vector3(1, 0, 0), 0, 4).is_equal_approx(Vector3(1000, 0, 0)), "1 m in the main world is 1000 beetle units")
	var sibling := _space(5, 3, WorldPosition.from_doubles(0.0, 0.0, 0.0, 3), 1000.0)
	await process_frame
	var a5 := WorldSpace3D.convert_position(WorldPosition.from_doubles(1.0, 0, 0, 5), 4).to_doubles()
	check(absf(a5[0] - 995000.0) < 1e-3 and absf(a5[1] + 1000.0) < 1e-3, "sibling spaces convert through the common parent: %s" % str(a5))
	check(sibling.unit_scale == 1000.0, "unit_scale is kept")
	# Spaces that are not in the tree are unknown.
	interior.queue_free()
	await process_frame
	check(not WorldSpace3D.has_space(3), "a space leaves the registry when it leaves the tree")
	print("")
	print("%d failure(s)" % failures)
	quit(1 if failures > 0 else 0)
