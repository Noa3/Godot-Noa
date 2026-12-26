class_name DemoProps
extends RefCounted
## Small meshes for the demo, built from primitives: fence post, street lamp, tree, rock.


static func _merge(parts: Array) -> ArrayMesh:
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	for part in parts:
		st.append_from(part[0], 0, part[1])
	st.generate_tangents()
	return st.commit()


static func post(height := 1.3, width := 0.14) -> ArrayMesh:
	var box := BoxMesh.new()
	box.size = Vector3(width, height, width)
	var cap := BoxMesh.new()
	cap.size = Vector3(width * 1.25, 0.04, width * 1.25)
	return _merge([[box, Transform3D.IDENTITY], [cap, Transform3D(Basis.IDENTITY, Vector3(0, height * 0.5 + 0.02, 0))]])


## A street lamp whose arm reaches along -Z (toward the road when placed with face_curve).
static func lamp() -> ArrayMesh:
	var pole := CylinderMesh.new()
	pole.top_radius = 0.05
	pole.bottom_radius = 0.085
	pole.height = 6.4
	pole.radial_segments = 10
	var base := CylinderMesh.new()
	base.top_radius = 0.12
	base.bottom_radius = 0.15
	base.height = 0.5
	base.radial_segments = 10
	var arm := BoxMesh.new()
	arm.size = Vector3(0.07, 0.07, 1.8)
	var head := BoxMesh.new()
	head.size = Vector3(0.34, 0.1, 0.7)
	return _merge([
		[pole, Transform3D(Basis.IDENTITY, Vector3(0, 3.2, 0))],
		[base, Transform3D(Basis.IDENTITY, Vector3(0, 0.25, 0))],
		[arm, Transform3D(Basis(Vector3.RIGHT, deg_to_rad(8)), Vector3(0, 6.5, -0.85))],
		[head, Transform3D(Basis.IDENTITY, Vector3(0, 6.55, -1.7))],
	])


## A conifer: surface 0 is the trunk, surface 1 the needles.
static func tree() -> ArrayMesh:
	var trunk := CylinderMesh.new()
	trunk.top_radius = 0.1
	trunk.bottom_radius = 0.2
	trunk.height = 2.4
	trunk.radial_segments = 8
	var mesh := ArrayMesh.new()
	var trunk_st := SurfaceTool.new()
	trunk_st.begin(Mesh.PRIMITIVE_TRIANGLES)
	trunk_st.append_from(trunk, 0, Transform3D(Basis.IDENTITY, Vector3(0, 1.2, 0)))
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, trunk_st.commit_to_arrays())
	var needles := SurfaceTool.new()
	needles.begin(Mesh.PRIMITIVE_TRIANGLES)
	var levels := [[2.1, 1.9, 2.6], [3.4, 1.55, 2.4], [4.6, 1.15, 2.2], [5.7, 0.75, 2.0]]
	for lv in levels:
		var cone := CylinderMesh.new()
		cone.top_radius = 0.0
		cone.bottom_radius = lv[1]
		cone.height = lv[2]
		cone.radial_segments = 9
		cone.cap_bottom = true
		needles.append_from(cone, 0, Transform3D(Basis.IDENTITY, Vector3(0, lv[0] + lv[2] * 0.4, 0)))
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, needles.commit_to_arrays())
	return mesh


## A rough boulder.
static func rock(seed_value := 4) -> ArrayMesh:
	var sphere := SphereMesh.new()
	sphere.radial_segments = 14
	sphere.rings = 9
	sphere.radius = 1.0
	sphere.height = 2.0
	var arrays := sphere.get_mesh_arrays()
	var vertices: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	var noise := FastNoiseLite.new()
	noise.seed = seed_value
	noise.frequency = 0.9
	noise.fractal_octaves = 3
	for i in vertices.size():
		var v := vertices[i]
		var d := 1.0 + noise.get_noise_3dv(v * 1.4) * 0.45
		vertices[i] = Vector3(v.x * d * 1.15, v.y * d * 0.62, v.z * d)
	var normals := PackedVector3Array()
	for v in vertices:
		normals.push_back(Vector3(v.x * 0.9, v.y * 1.6, v.z * 0.9).normalized())
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_NORMAL] = normals
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return mesh
