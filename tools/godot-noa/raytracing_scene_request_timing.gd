# Cost of the scene acceleration structure request (Godot-Noa, rt_scene_request.h) with many skinned instances.
# Turns on the debug requester (rendering/pathtracing/debug/scene_request_test), which also traces a grid of rays and
# prints "RT scene request test: N of 1024 rays hit ..." every 120 frames, so the printed hit count proves the structure
# exists. For 100 and 1000 skinned instances, with the request off and on, it prints the GPU and CPU time the viewport
# measured per frame. The difference between on and off is the cost of building the structure.
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_scene_request_timing.gd
#
# Path tracing stays off (raytracing mode 0): this measures the raster path plus the request.
extends SceneTree

const COUNTS := [100, 1000]
const WARMUP := 60
const MEASURE := 120

var _step := 0
var _skeletons: Array[Skeleton3D] = []
var _holder: Node3D
var _results := []
var _gpu_sum := 0.0
var _cpu_sum := 0.0

func _make_mesh() -> ArrayMesh:
	var verts := PackedVector3Array([
		Vector3(-0.2, 0, -0.2), Vector3(0.2, 0, -0.2), Vector3(0.2, 0, 0.2), Vector3(-0.2, 0, 0.2),
		Vector3(-0.2, 1, -0.2), Vector3(0.2, 1, -0.2), Vector3(0.2, 1, 0.2), Vector3(-0.2, 1, 0.2)])
	var idx := PackedInt32Array([0, 2, 1, 0, 3, 2, 4, 5, 6, 4, 6, 7, 0, 1, 5, 0, 5, 4, 1, 2, 6, 1, 6, 5, 2, 3, 7, 2, 7, 6, 3, 0, 4, 3, 4, 7])
	var bones := PackedInt32Array()
	var weights := PackedFloat32Array()
	for v in verts:
		bones.append_array([0 if v.y < 0.5 else 1, 0, 0, 0])
		weights.append_array([1.0, 0.0, 0.0, 0.0])
	var arr := []
	arr.resize(Mesh.ARRAY_MAX)
	arr[Mesh.ARRAY_VERTEX] = verts
	arr[Mesh.ARRAY_INDEX] = idx
	arr[Mesh.ARRAY_BONES] = bones
	arr[Mesh.ARRAY_WEIGHTS] = weights
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr)
	return mesh

func _populate(n: int) -> void:
	if _holder != null:
		_holder.queue_free()
	_skeletons.clear()
	_holder = Node3D.new()
	root.add_child(_holder)
	var mesh := _make_mesh()
	var skin := Skin.new()
	skin.add_bind(0, Transform3D.IDENTITY)
	skin.add_bind(1, Transform3D(Basis(), Vector3(0, -1, 0)))
	var side := int(ceil(sqrt(float(n))))
	for i in n:
		var sk := Skeleton3D.new()
		sk.add_bone("root")
		sk.add_bone("top")
		sk.set_bone_parent(1, 0)
		sk.set_bone_rest(1, Transform3D(Basis(), Vector3(0, 1, 0)))
		sk.position = Vector3(i % side, 0, i / side) * 1.5
		var mi := MeshInstance3D.new()
		mi.mesh = mesh
		mi.skin = skin
		sk.add_child(mi)
		_holder.add_child(sk)
		mi.skeleton = NodePath("..")
		_skeletons.append(sk)

func _initialize() -> void:
	var c := Camera3D.new()
	c.position = Vector3(15, 25, 40)
	root.add_child(c)
	c.look_at_from_position(Vector3(15, 25, 40), Vector3(15, 0, 15))
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	root.add_child(sun)
	RenderingServer.viewport_set_measure_render_time(root.get_viewport_rid(), true)
	RenderingServer.set_raytracing_mode(0)

func _process(_d: float) -> bool:
	var per := WARMUP + MEASURE
	var idx := _step / per
	if idx >= COUNTS.size() * 2:
		_report()
		quit()
		return false
	var n: int = COUNTS[idx / 2]
	var request := idx % 2 == 1
	var phase := _step % per
	if phase == 0:
		_populate(n)
		ProjectSettings.set_setting("rendering/pathtracing/debug/scene_request_test", request)
		_gpu_sum = 0.0
		_cpu_sum = 0.0
	# Move the top bone of every skeleton each frame, so every BLAS needs a refit.
	var t := float(_step) * 0.05
	for sk in _skeletons:
		sk.set_bone_pose_rotation(1, Quaternion(Vector3.FORWARD, sin(t) * 0.4))
	if phase >= WARMUP:
		var vp := root.get_viewport_rid()
		_gpu_sum += RenderingServer.viewport_get_measured_render_time_gpu(vp)
		_cpu_sum += RenderingServer.viewport_get_measured_render_time_cpu(vp)
	if phase == per - 1:
		_results.append([n, request, _gpu_sum / MEASURE, _cpu_sum / MEASURE])
	_step += 1
	return false

func _report() -> void:
	for i in range(0, _results.size(), 2):
		var off: Array = _results[i]
		var on: Array = _results[i + 1]
		print("%4d skinned: request off gpu %.2f ms cpu %.2f ms | on gpu %.2f ms cpu %.2f ms | cost gpu %.2f ms cpu %.2f ms" % [
			off[0], off[2], off[3], on[2], on[3], on[2] - off[2], on[3] - off[3]])
