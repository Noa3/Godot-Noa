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
	print("PASS" if ok else "FAIL")
	quit(0 if ok else 1)
