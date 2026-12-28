extends Node3D
# Does the shared memory budget change the BBMesh picture? It must not: only the converted CPU copy of the vertex data
# is dropped (and built again when an instance needs it).
# Run (needs a renderer, e.g. Xvfb + lavapipe):
#   godot --path . --rendering-driver vulkan --audio-driver Dummy --resolution 640x360 -- [ram_mb=1] [shots=/tmp/x]
# Prints the cache bytes before and after the budget acted, and whether both screenshots are identical.

func _arg(name: String, default: String) -> String:
	for a in OS.get_cmdline_user_args():
		if a.begins_with(name + "="):
			return a.get_slice("=", 1)
	return default

func _frames(n: int) -> void:
	for i in n:
		await get_tree().process_frame

func _shot() -> Image:
	await RenderingServer.frame_post_draw
	return get_viewport().get_texture().get_image()

func _ready() -> void:
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, 9)
	add_child(cam)
	var light := DirectionalLight3D.new()
	light.rotation_degrees = Vector3(-40, 30, 0)
	add_child(light)
	var sphere := SphereMesh.new()
	sphere.radial_segments = 400
	sphere.rings = 200
	var data := BBMeshData.build_from_mesh(sphere)
	var instances: Array[BBMeshInstance] = []
	for i in 6:
		var inst := BBMeshInstance.new()
		inst.cluster_data = data
		inst.position = Vector3((i % 3 - 1) * 3.0, (i / 3 - 0.5) * 3.0, 0)
		add_child(inst)
		instances.append(inst)
	await _frames(8)
	var before := await _shot()
	var bytes_before := data.get_cache_bytes()

	# Set a tiny budget; the cache is not used any more, so after a second it may go.
	ProjectSettings.set_setting("godot_noa/memory/budget/ram_mb", int(_arg("ram_mb", "1")))
	var t0 := Time.get_ticks_msec()
	while Time.get_ticks_msec() - t0 < 2500:
		await get_tree().process_frame
	var bytes_dropped := data.get_cache_bytes()

	# Make every instance create its surface again (this needs the cache, which is built again).
	ProjectSettings.set_setting("godot_noa/memory/budget/ram_mb", 0)
	for inst in instances:
		inst.cluster_data = null
		inst.cluster_data = data
	await _frames(8)
	var after := await _shot()
	var bytes_rebuilt := data.get_cache_bytes()

	var same := before.get_data() == after.get_data()
	if _arg("shots", "") != "":
		before.save_png(_arg("shots", "") + "_before.png")
		after.save_png(_arg("shots", "") + "_after.png")
	print(JSON.stringify({"cache_bytes_before": bytes_before, "cache_bytes_after_budget": bytes_dropped, "cache_bytes_rebuilt": bytes_rebuilt, "pictures_identical": same}))
	get_tree().quit()
