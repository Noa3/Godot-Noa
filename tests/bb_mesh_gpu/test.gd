extends SceneTree

# Compares the GPU cluster selection with the CPU selection. Run with a Vulkan driver:
#   godot --rendering-driver vulkan --path tests/bb_mesh_gpu --script test.gd
# Prints PASS or FAIL (exit code 1), SKIP when no RenderingDevice exists.

func _init() -> void:
	var sphere := SphereMesh.new()
	sphere.radial_segments = 256
	sphere.rings = 128
	var data := BBMeshData.build_from_mesh(sphere)
	var gpu := BBMeshGPU.new()
	var rd := RenderingServer.create_local_rendering_device()
	if rd == null:
		print("SKIP: no local RenderingDevice")
		quit(0)
		return
	gpu.set_rendering_device(rd)
	if not gpu.create(data):
		print("FAIL: create")
		quit(1)
		return
	var ok := true
	var pixel_factor := 1080.0 / (2.0 * tan(deg_to_rad(75.0) / 2.0))
	for dist in [3.0, 10.0, 40.0, 200.0, 2000.0]:
		for thr in [1.0, 4.0]:
			var cam := Vector3(0, 0, dist)
			var cpu := data.select_indices(cam, pixel_factor, thr).size()
			gpu.select(cam, pixel_factor, thr, 0)
			var g := gpu.read_back_index_count()
			var match_ := cpu == g
			ok = ok and match_
			print("dist ", dist, " threshold ", thr, " cpu ", cpu, " gpu ", g, " ", "ok" if match_ else "MISMATCH")
	# Many random cameras, also on a terrain like mesh: the cut must be the same as on the CPU, not only at a few distances.
	var terrain := _heightfield(120)
	var tdata := BBMeshData.build_from_mesh(terrain)
	var tgpu := BBMeshGPU.new()
	tgpu.set_rendering_device(rd)
	if not tgpu.create(tdata):
		print("FAIL: create (terrain)")
		quit(1)
		return
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	var mismatches := 0
	var total := 0
	for i in 300:
		var cam := Vector3(rng.randf_range(-40, 40), rng.randf_range(0.2, 15), rng.randf_range(-60, 60))
		var thr: float = [0.5, 1.0, 2.0, 4.0][i % 4]
		var cpu := tdata.select_indices(cam, pixel_factor, thr).size()
		tgpu.select(cam, pixel_factor, thr, 0)
		var g := tgpu.read_back_index_count()
		total += 1
		if cpu != g:
			mismatches += 1
			print("terrain camera ", cam, " threshold ", thr, " cpu ", cpu, " gpu ", g)
	print("random cameras on a terrain mesh: ", total - mismatches, " of ", total, " identical")
	ok = ok and mismatches == 0
	print("PASS" if ok else "FAIL")
	# Free every BBMeshGPU first and then the local device: the objects free their RIDs through the device, so none may
	# outlive it (a crash at exit in the NVIDIA driver, and on lavapipe if only one of them was released before the device).
	gpu = null
	tgpu = null
	rd.free()
	quit(0 if ok else 1)


func _heightfield(n: int) -> ArrayMesh:
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	var noise := FastNoiseLite.new()
	noise.frequency = 0.02
	for z in n:
		for x in n:
			var p00 := Vector3(x, noise.get_noise_2d(x, z) * 8.0, z)
			var p10 := Vector3(x + 1, noise.get_noise_2d(x + 1, z) * 8.0, z)
			var p01 := Vector3(x, noise.get_noise_2d(x, z + 1) * 8.0, z + 1)
			var p11 := Vector3(x + 1, noise.get_noise_2d(x + 1, z + 1) * 8.0, z + 1)
			for v in [p00, p01, p10, p10, p01, p11]:
				st.add_vertex(v / n * 60.0 - Vector3(30, 0, 30))
	st.index()
	st.generate_normals()
	return st.commit()
