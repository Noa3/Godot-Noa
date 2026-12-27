extends SceneTree

# Loads 12 streamed textures at a low mip, then forces them to full resolution with a flush and prints where the
# reload thread spent its time (TextureStreaming.get_load_stats()). Run it 3 times and use the best run;
# the first one reads from a cold disk cache.

const COUNT := 12

var _frame := 0
var _start_usec := 0


func _initialize() -> void:
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, 6)
	root.add_child(cam)
	for i in COUNT:
		var mat := StandardMaterial3D.new()
		mat.albedo_texture = load("res://tex/t%d.png" % i)
		var quad := QuadMesh.new()
		quad.material = mat
		var m := MeshInstance3D.new()
		m.mesh = quad
		m.position = Vector3((i % 4) * 1.6 - 2.4, (i / 4) * 1.6 - 1.6, 0)
		root.add_child(m)


func _process(_delta: float) -> bool:
	_frame += 1
	if _frame == 30:
		print("streamed memory before (MB): ", TextureStreaming.get_memory_budget_bytes_used() / 1048576.0)
		TextureStreaming.min_lod_override = 0
		TextureStreaming.max_lod_override = 0
		TextureStreaming.reset_load_stats()
		_start_usec = Time.get_ticks_usec()
		TextureStreaming.flush_completed.connect(_on_flush_completed, CONNECT_ONE_SHOT)
		TextureStreaming.flush_texture_streaming()
	return false


func _on_flush_completed() -> void:
	print("flush took (ms): ", (Time.get_ticks_usec() - _start_usec) / 1000.0)
	print("stats: ", TextureStreaming.get_load_stats())
	print("streamed memory after (MB): ", TextureStreaming.get_memory_budget_bytes_used() / 1048576.0)
	quit()
