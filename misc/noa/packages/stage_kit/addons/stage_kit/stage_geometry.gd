extends RefCounted
## Procedural meshes that Godot has no primitive for: torus knot, icosphere, lathe.
## Used through Stage.mesh(); all functions are static and return an ArrayMesh.


## Torus knot (p windings around the axis, q around the tube), `radius` of the knot, `tube` radius of the tube.
static func torus_knot(radius: float = 1.0, tube: float = 0.3, tubular: int = 256, radial: int = 48, p: int = 2, q: int = 3) -> ArrayMesh:
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	for i in tubular + 1:
		var u := float(i) / tubular * p * TAU
		var p1 := _knot_point(u, radius, p, q)
		var p2 := _knot_point(u + 0.01, radius, p, q)
		var tangent := (p2 - p1).normalized()
		var normal := (p2 + p1).normalized()
		var binormal := tangent.cross(normal).normalized()
		normal = binormal.cross(tangent).normalized()
		for j in radial + 1:
			var v := float(j) / radial * TAU
			var n := normal * cos(v) + binormal * sin(v)
			st.set_uv(Vector2(float(i) / tubular, float(j) / radial))
			st.set_normal(n)
			st.add_vertex(p1 + n * tube)
	for i in tubular:
		for j in radial:
			var a := i * (radial + 1) + j
			var b := (i + 1) * (radial + 1) + j
			st.add_index(a)
			st.add_index(b)
			st.add_index(a + 1)
			st.add_index(b)
			st.add_index(b + 1)
			st.add_index(a + 1)
	return st.commit()


static func _knot_point(u: float, radius: float, p: int, q: int) -> Vector3:
	var qu := float(q) / p * u
	var k := (2.0 + cos(qu)) * 0.5
	return Vector3(radius * k * cos(u), radius * k * sin(u), radius * sin(qu) * 0.5)


## Sphere made of triangles of a subdivided icosahedron. detail 0 is the plain 20-sided icosahedron.
## smooth = false gives flat faces (rocks, crystals), true gives smooth shading.
static func icosphere(radius: float = 1.0, detail: int = 1, smooth: bool = false) -> ArrayMesh:
	var g := (1.0 + sqrt(5.0)) * 0.5
	var verts: Array[Vector3] = []
	for s: Array in [[-1, g, 0], [1, g, 0], [-1, -g, 0], [1, -g, 0], [0, -1, g], [0, 1, g], [0, -1, -g], [0, 1, -g], [g, 0, -1], [g, 0, 1], [-g, 0, -1], [-g, 0, 1]]:
		verts.append(Vector3(s[0], s[1], s[2]).normalized())
	var tris: Array = [[0, 11, 5], [0, 5, 1], [0, 1, 7], [0, 7, 10], [0, 10, 11], [1, 5, 9], [5, 11, 4], [11, 10, 2], [10, 7, 6], [7, 1, 8], [3, 9, 4], [3, 4, 2], [3, 2, 6], [3, 6, 8], [3, 8, 9], [4, 9, 5], [2, 4, 11], [6, 2, 10], [8, 6, 7], [9, 8, 1]]
	for _level in detail:
		var cache := {}
		var next: Array = []
		for t: Array in tris:
			var m: Array[int] = []
			for e in 3:
				var a: int = t[e]
				var b: int = t[(e + 1) % 3]
				var key := Vector2i(mini(a, b), maxi(a, b))
				if not cache.has(key):
					cache[key] = verts.size()
					verts.append(((verts[a] + verts[b]) * 0.5).normalized())
				m.append(cache[key])
			next.append([t[0], m[0], m[2]])
			next.append([t[1], m[1], m[0]])
			next.append([t[2], m[2], m[1]])
			next.append([m[0], m[1], m[2]])
		tris = next
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	for t: Array in tris:
		for e in [0, 2, 1]: # Godot draws clockwise faces as front faces
			var v: Vector3 = verts[t[e]]
			if smooth:
				st.set_normal(v)
			st.add_vertex(v * radius)
	if not smooth:
		st.generate_normals()
	return st.commit()


## Surface of revolution around the Y axis. `profile` holds (radius, height) points from bottom to top.
static func lathe(profile: PackedVector2Array, segments: int = 48) -> ArrayMesh:
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	var count := profile.size()
	for i in count:
		var along := profile[mini(i + 1, count - 1)] - profile[maxi(i - 1, 0)]
		var n2 := Vector2(along.y, -along.x).normalized() # outward normal of the profile
		for j in segments + 1:
			var a := float(j) / segments * TAU
			st.set_uv(Vector2(float(j) / segments, float(i) / maxi(count - 1, 1)))
			st.set_normal(Vector3(n2.x * cos(a), n2.y, n2.x * sin(a)).normalized())
			st.add_vertex(Vector3(profile[i].x * cos(a), profile[i].y, profile[i].x * sin(a)))
	for i in count - 1:
		for j in segments:
			var a := i * (segments + 1) + j
			var b := (i + 1) * (segments + 1) + j
			st.add_index(a)
			st.add_index(a + 1)
			st.add_index(b)
			st.add_index(a + 1)
			st.add_index(b + 1)
			st.add_index(b)
	return st.commit()
