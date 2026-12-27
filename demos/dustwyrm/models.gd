extends RefCounted
## Small procedural models (worm head, rider, skiff). Everything is built from
## primitives merged into one mesh with vertex colours, so each model is a
## single draw call and the game needs no art files.

static func _new_acc() -> Dictionary:
	return {"v": PackedVector3Array(), "n": PackedVector3Array(), "c": PackedColorArray(), "i": PackedInt32Array()}


static func _add(acc: Dictionary, mesh: Mesh, xf: Transform3D, col: Color) -> void:
	var arr: Array = mesh.get_mesh_arrays()
	var v: PackedVector3Array = arr[Mesh.ARRAY_VERTEX]
	var n: PackedVector3Array = arr[Mesh.ARRAY_NORMAL]
	var idx: PackedInt32Array = arr[Mesh.ARRAY_INDEX]
	var base: int = acc.v.size()
	var nb := xf.basis.inverse().transposed()
	for i in v.size():
		acc.v.append(xf * v[i])
		acc.n.append((nb * n[i]).normalized())
		acc.c.append(col)
	for i in idx.size():
		acc.i.append(base + idx[i])


static func _finish(acc: Dictionary) -> ArrayMesh:
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = acc.v
	arrays[Mesh.ARRAY_NORMAL] = acc.n
	arrays[Mesh.ARRAY_COLOR] = acc.c
	arrays[Mesh.ARRAY_INDEX] = acc.i
	var m := ArrayMesh.new()
	m.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return m


static func _xf(pos: Vector3, rot_deg := Vector3.ZERO, scl := Vector3.ONE) -> Transform3D:
	var b := Basis.from_euler(rot_deg * (PI / 180.0))
	b = b.scaled_local(scl)
	return Transform3D(b, pos)


## A limb-like capsule between two points.
static func _limb(acc: Dictionary, a: Vector3, b: Vector3, r: float, col: Color) -> void:
	var m := CapsuleMesh.new()
	var len := a.distance_to(b)
	m.radius = r
	m.height = len + r * 2.0
	m.radial_segments = 8
	m.rings = 3
	var up := (b - a).normalized()
	var ref := Vector3.RIGHT if absf(up.dot(Vector3.RIGHT)) < 0.9 else Vector3.FORWARD
	var x := up.cross(ref).normalized()
	var z := x.cross(up).normalized()
	_add(acc, m, Transform3D(Basis(x, up, z), (a + b) * 0.5), col)


## Worm head with a ring of teeth. Vertex alpha 1 = takes the worm tint, 0 = fixed colour.
static func build_head() -> ArrayMesh:
	var acc := _new_acc()
	var skin := Color(1, 1, 1, 1)
	var sph := SphereMesh.new()
	sph.radius = 1.0
	sph.height = 2.0
	sph.radial_segments = 20
	sph.rings = 10
	_add(acc, sph, _xf(Vector3(0, 0.04, 0.1), Vector3.ZERO, Vector3(1.0, 0.92, 1.25)), skin)
	var tor := TorusMesh.new()
	tor.inner_radius = 0.56
	tor.outer_radius = 1.0
	tor.rings = 20
	tor.ring_segments = 10
	_add(acc, tor, _xf(Vector3(0, 0, -1.0), Vector3(90, 0, 0), Vector3(1, 1.1, 1)), Color(0.95, 0.9, 0.82, 1))
	var disc := CylinderMesh.new()
	disc.top_radius = 0.66
	disc.bottom_radius = 0.66
	disc.height = 0.08
	disc.radial_segments = 20
	disc.rings = 1
	_add(acc, disc, _xf(Vector3(0, 0, -0.82), Vector3(90, 0, 0)), Color(0.1, 0.03, 0.02, 0))
	var glow := CylinderMesh.new()
	glow.top_radius = 0.34
	glow.bottom_radius = 0.34
	glow.height = 0.08
	glow.radial_segments = 14
	glow.rings = 1
	_add(acc, glow, _xf(Vector3(0, 0, -0.86), Vector3(90, 0, 0)), Color(0.9, 0.35, 0.1, 0))
	# outer teeth
	var tooth := CylinderMesh.new()
	tooth.top_radius = 0.0
	tooth.bottom_radius = 0.12
	tooth.height = 0.7
	tooth.radial_segments = 6
	tooth.rings = 1
	var ivory := Color(0.97, 0.93, 0.8, 0)
	for i in 18:
		var a := TAU * i / 18.0
		var p := Vector3(cos(a) * 0.8, sin(a) * 0.8, -1.2)
		var inward := Vector3(-cos(a), -sin(a), 0) * 14.0
		# cone axis +Y -> -Z (rotate -90 about X), then tilt in towards the centre
		var basis := Basis.from_euler(Vector3(deg_to_rad(-90.0), 0, 0))
		basis = Basis(Vector3(0, 1, 0), 0) * basis
		var tilt := Basis(Vector3(-sin(a), cos(a), 0).normalized(), deg_to_rad(-14.0))
		_add(acc, tooth, Transform3D(tilt * basis, p), ivory)
	var tooth2 := CylinderMesh.new()
	tooth2.top_radius = 0.0
	tooth2.bottom_radius = 0.09
	tooth2.height = 0.48
	tooth2.radial_segments = 5
	tooth2.rings = 1
	for i in 11:
		var a := TAU * (i + 0.5) / 11.0
		var p := Vector3(cos(a) * 0.46, sin(a) * 0.46, -0.98)
		var basis := Basis.from_euler(Vector3(deg_to_rad(-90.0), 0, 0))
		var tilt := Basis(Vector3(-sin(a), cos(a), 0).normalized(), deg_to_rad(-10.0))
		_add(acc, tooth2, Transform3D(tilt * basis, p), ivory)
	# dorsal horns sweeping back
	var horn := CylinderMesh.new()
	horn.top_radius = 0.0
	horn.bottom_radius = 0.14
	horn.height = 0.9
	horn.radial_segments = 6
	horn.rings = 1
	for i in 5:
		var z := -0.2 + i * 0.32
		var s := 1.0 - i * 0.1
		var basis := Basis.from_euler(Vector3(deg_to_rad(70.0), 0, 0))
		_add(acc, horn, Transform3D(basis.scaled_local(Vector3(s, s, s)), Vector3(0, 0.9 - i * 0.04, z)), Color(0.55, 0.42, 0.32, 1))
	return _finish(acc)


## Rider standing on the worm. Feet at y = 0, facing -Z. ~2 m tall at scale 1.
static func build_rider(cloak: Color) -> ArrayMesh:
	var acc := _new_acc()
	var cloth := Color(0.62, 0.5, 0.36)
	var dark := Color(0.22, 0.18, 0.15)
	var wrap := Color(0.75, 0.66, 0.5)
	# legs: foot -> knee -> hip, braced wide and bent
	for sx in [-1.0, 1.0]:
		_limb(acc, Vector3(sx * 0.3, 0.1, 0.12), Vector3(sx * 0.27, 0.52, -0.16), 0.1, dark)
		_limb(acc, Vector3(sx * 0.27, 0.52, -0.16), Vector3(sx * 0.16, 0.98, 0.0), 0.12, dark)
	var boot := BoxMesh.new()
	boot.size = Vector3(0.17, 0.12, 0.34)
	_add(acc, boot, _xf(Vector3(-0.3, 0.06, 0.0)), Color(0.13, 0.1, 0.08))
	_add(acc, boot, _xf(Vector3(0.3, 0.06, 0.0)), Color(0.13, 0.1, 0.08))
	# torso leaning into the ride
	_limb(acc, Vector3(0, 0.98, 0.0), Vector3(0, 1.5, -0.32), 0.19, cloth)
	var belt := CylinderMesh.new()
	belt.top_radius = 0.2
	belt.bottom_radius = 0.2
	belt.height = 0.09
	belt.radial_segments = 10
	belt.rings = 1
	_add(acc, belt, _xf(Vector3(0, 1.08, -0.06), Vector3(-22, 0, 0)), Color(0.35, 0.22, 0.12))
	# shoulders and head with a hood and face cloth
	var ball := SphereMesh.new()
	ball.radius = 0.5
	ball.height = 1.0
	ball.radial_segments = 12
	ball.rings = 6
	_add(acc, ball, _xf(Vector3(0, 1.52, -0.3), Vector3.ZERO, Vector3(0.62, 0.22, 0.3)), cloth)
	_add(acc, ball, _xf(Vector3(0, 1.74, -0.42), Vector3.ZERO, Vector3(0.36, 0.4, 0.4)), wrap)
	_add(acc, ball, _xf(Vector3(0, 1.8, -0.36), Vector3(-25, 0, 0), Vector3(0.4, 0.4, 0.5)), cloak.darkened(0.2))
	_add(acc, ball, _xf(Vector3(0, 1.72, -0.57), Vector3.ZERO, Vector3(0.28, 0.12, 0.1)), Color(0.06, 0.05, 0.05))
	# arms to the reins
	_limb(acc, Vector3(-0.3, 1.46, -0.3), Vector3(-0.5, 1.22, -0.62), 0.075, cloth)
	_limb(acc, Vector3(0.3, 1.46, -0.3), Vector3(0.5, 1.22, -0.62), 0.075, cloth)
	_limb(acc, Vector3(-0.5, 1.22, -0.62), Vector3(-0.58, 1.12, -0.92), 0.06, wrap)
	_limb(acc, Vector3(0.5, 1.22, -0.62), Vector3(0.58, 1.12, -0.92), 0.06, wrap)
	# tunic skirt, hood tail, shoulder guards and forearm bracers
	var skirt := CylinderMesh.new()
	skirt.top_radius = 0.2
	skirt.bottom_radius = 0.33
	skirt.height = 0.5
	skirt.radial_segments = 10
	skirt.rings = 1
	_add(acc, skirt, _xf(Vector3(0, 0.88, -0.02), Vector3(-10, 0, 0)), Color(0.5, 0.4, 0.3))
	var tail := CylinderMesh.new()
	tail.top_radius = 0.0
	tail.bottom_radius = 0.17
	tail.height = 0.62
	tail.radial_segments = 7
	tail.rings = 1
	_add(acc, tail, _xf(Vector3(0, 1.66, -0.02), Vector3(-115, 0, 0)), cloak.darkened(0.25))
	for sx in [-1.0, 1.0]:
		_add(acc, ball, _xf(Vector3(sx * 0.34, 1.52, -0.28), Vector3(0, 0, sx * 20.0), Vector3(0.3, 0.16, 0.26)), Color(0.28, 0.22, 0.17))
		_limb(acc, Vector3(sx * 0.52, 1.2, -0.66), Vector3(sx * 0.57, 1.14, -0.86), 0.085, Color(0.26, 0.2, 0.15))
	# stillsuit pack on the back, chest straps and a goggle band
	var pack := BoxMesh.new()
	pack.size = Vector3(0.36, 0.42, 0.2)
	_add(acc, pack, _xf(Vector3(0, 1.28, -0.05), Vector3(-18, 0, 0)), Color(0.2, 0.17, 0.14))
	var strap := BoxMesh.new()
	strap.size = Vector3(0.05, 0.62, 0.05)
	_add(acc, strap, _xf(Vector3(-0.13, 1.28, -0.42), Vector3(-22, 0, 8)), Color(0.3, 0.2, 0.12))
	_add(acc, strap, _xf(Vector3(0.13, 1.28, -0.42), Vector3(-22, 0, -8)), Color(0.3, 0.2, 0.12))
	var band := CylinderMesh.new()
	band.top_radius = 0.22
	band.bottom_radius = 0.22
	band.height = 0.07
	band.radial_segments = 10
	band.rings = 1
	_add(acc, band, _xf(Vector3(0, 1.76, -0.42), Vector3(8, 0, 0)), Color(0.12, 0.1, 0.09))
	var lens := SphereMesh.new()
	lens.radius = 0.5
	lens.height = 1.0
	lens.radial_segments = 8
	lens.rings = 4
	_add(acc, lens, _xf(Vector3(-0.1, 1.76, -0.6), Vector3.ZERO, Vector3(0.12, 0.1, 0.06)), Color(1.0, 0.7, 0.2))
	_add(acc, lens, _xf(Vector3(0.1, 1.76, -0.6), Vector3.ZERO, Vector3(0.12, 0.1, 0.06)), Color(1.0, 0.7, 0.2))
	return _finish(acc)


## A cloak as a hanging cloth sheet; the shader makes it flutter. COLOR.r is the
## distance from the shoulders (0..1), COLOR.g the position across (-1..1).
static func build_cloak() -> ArrayMesh:
	var cols := 7
	var rows := 9
	var verts := PackedVector3Array()
	var colors := PackedColorArray()
	var norms := PackedVector3Array()
	for j in rows + 1:
		var v := float(j) / float(rows)
		for i in cols + 1:
			var u := float(i) / float(cols) * 2.0 - 1.0
			var half := 0.2 + 0.36 * v
			var curve := 0.12 * u * u * v
			verts.append(Vector3(u * half, 1.56 - v * 0.95, -0.3 + v * 1.15 - curve))
			colors.append(Color(v, u, 0.0, 1.0))
			norms.append(Vector3(0, 0.6, -0.8).normalized())
	var idx := PackedInt32Array()
	for j in rows:
		for i in cols:
			var a := j * (cols + 1) + i
			idx.append_array([a, a + 1, a + cols + 1, a + 1, a + cols + 2, a + cols + 1])
	var arr := []
	arr.resize(Mesh.ARRAY_MAX)
	arr[Mesh.ARRAY_VERTEX] = verts
	arr[Mesh.ARRAY_NORMAL] = norms
	arr[Mesh.ARRAY_COLOR] = colors
	arr[Mesh.ARRAY_INDEX] = idx
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr)
	mesh.custom_aabb = AABB(Vector3(-1.5, -1, -1.5), Vector3(3, 3.5, 4))
	return mesh


## Little decorative sky skiff: body, tail, four wings (wings are separate so they can flap).
static func build_skiff_body() -> ArrayMesh:
	var acc := _new_acc()
	var hull := CapsuleMesh.new()
	hull.radius = 0.7
	hull.height = 4.6
	hull.radial_segments = 10
	hull.rings = 4
	_add(acc, hull, _xf(Vector3(0, 0, 0), Vector3(90, 0, 0), Vector3(1, 1, 0.8)), Color(0.28, 0.26, 0.25))
	var canopy := SphereMesh.new()
	canopy.radius = 0.7
	canopy.height = 1.4
	canopy.radial_segments = 10
	canopy.rings = 5
	_add(acc, canopy, _xf(Vector3(0, 0.35, -0.9), Vector3.ZERO, Vector3(0.8, 0.7, 1.3)), Color(1.0, 0.7, 0.3))
	var tail := BoxMesh.new()
	tail.size = Vector3(0.12, 1.0, 1.0)
	_add(acc, tail, _xf(Vector3(0, 0.5, 2.1), Vector3(-20, 0, 0)), Color(0.2, 0.19, 0.18))
	var engine := SphereMesh.new()
	engine.radius = 0.35
	engine.height = 0.7
	engine.radial_segments = 8
	engine.rings = 4
	_add(acc, engine, _xf(Vector3(0, 0, 2.45)), Color(1.0, 0.8, 0.3))
	return _finish(acc)


static func build_skiff_wing(sign_x: float) -> ArrayMesh:
	var acc := _new_acc()
	var w := BoxMesh.new()
	w.size = Vector3(3.6, 0.06, 1.1)
	_add(acc, w, _xf(Vector3(sign_x * 1.8, 0, 0)), Color(0.78, 0.62, 0.38))
	var rib := BoxMesh.new()
	rib.size = Vector3(3.6, 0.1, 0.12)
	_add(acc, rib, _xf(Vector3(sign_x * 1.8, 0.02, -0.5)), Color(0.25, 0.22, 0.2))
	return _finish(acc)
