extends RefCounted
## The test models of strip_test.gd and strip_bench.gd, built from primitives (no files).

static func _material(color: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_color = color
	return m


static func _cone(top: float, bottom: float, height: float) -> CylinderMesh:
	var c := CylinderMesh.new()
	c.top_radius = top
	c.bottom_radius = bottom
	c.height = height
	c.radial_segments = 10
	c.rings = 1
	return c


static func _add(parent: Node3D, mesh: Mesh, color: Color, at: Vector3) -> void:
	var node := MeshInstance3D.new()
	node.mesh = mesh
	node.material_override = _material(color)
	node.position = at
	parent.add_child(node)


static func make_pine() -> Node3D:
	var n := Node3D.new()
	_add(n, _cone(0.25, 0.35, 4.0), Color(0.4, 0.25, 0.12), Vector3(0, 2.0, 0))
	for i in 5:
		_add(n, _cone(0.0, 3.2 - i * 0.5, 3.0), Color(0.08, 0.4, 0.14), Vector3(0, 3.5 + i * 2.0, 0))
	return n


## Sparse canopy of alpha-tested cards: thin, ragged, a good test for the margin of the mip levels.
static func make_leafy() -> Node3D:
	var n := Node3D.new()
	_add(n, _cone(0.2, 0.35, 5.0), Color(0.4, 0.25, 0.12), Vector3(0, 2.5, 0))
	var image := Image.create_empty(64, 64, false, Image.FORMAT_RGBA8)
	var rng := RandomNumberGenerator.new()
	rng.seed = 3
	for i in 14:
		var c := Vector2(rng.randf_range(8, 56), rng.randf_range(8, 56))
		var r := rng.randf_range(2.5, 7.0)
		for y in 64:
			for x in 64:
				if Vector2(x, y).distance_to(c) < r:
					image.set_pixel(x, y, Color(0.2 + rng.randf() * 0.1, 0.55, 0.15, 1.0))
	var texture := ImageTexture.create_from_image(image)
	var m := StandardMaterial3D.new()
	m.albedo_texture = texture
	m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR
	m.alpha_scissor_threshold = 0.5
	m.cull_mode = BaseMaterial3D.CULL_DISABLED
	for i in 7:
		var card := MeshInstance3D.new()
		var q := QuadMesh.new()
		q.size = Vector2(7.0, 7.0)
		card.mesh = q
		card.material_override = m
		card.position = Vector3(rng.randf_range(-1.5, 1.5), 6.5 + rng.randf_range(-1.0, 2.0), rng.randf_range(-1.5, 1.5))
		card.rotation_degrees = Vector3(rng.randf_range(-35, 35), rng.randf_range(0, 180), rng.randf_range(-20, 20))
		n.add_child(card)
	return n


static func make_island() -> Node3D:
	var island := Node3D.new()
	_add(island, _cone(6.0, 6.0, 0.6), Color(0.25, 0.6, 0.2), Vector3(0, 0.3, 0))
	_add(island, _cone(6.0, 0.6, 5.0), Color(0.45, 0.35, 0.28), Vector3(0, -2.5, 0))
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	for i in 9:
		var a := rng.randf() * TAU
		var r := rng.randf_range(0.5, 5.0)
		var p := Vector3(cos(a) * r, 0.6, sin(a) * r)
		_add(island, _cone(0.1, 0.1, 1.2), Color(0.4, 0.25, 0.12), p + Vector3(0, 0.6, 0))
		_add(island, _cone(0.0, 1.0, 2.4), Color(0.1, 0.45, 0.15), p + Vector3(0, 2.4, 0))
	for i in 8:
		var a := rng.randf() * TAU
		var r := rng.randf_range(0.5, 3.0)
		_add(island, _cone(0.25, 0.0, 4.0), Color(0.5, 0.3, 0.2), Vector3(cos(a) * r, -6.0, sin(a) * r))
	return island
