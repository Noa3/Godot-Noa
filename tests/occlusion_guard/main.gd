extends Node3D

# Builds a scene with a few thousand boxes and (depending on --scenario) an occluder in front of them, runs some frames and prints
# what the occlusion culling guard measured. Prints one line:
# "OCCLUSION scenario=<s> guard=<on|off> state=<state> reason=<r> pauses=<n> update_us=<f> saving_us=<f> tested=<f> occluded=<f> frame_ms=<f> drawn=<n>"
#
# User arguments (after "--"):
#   --scenario=dense|partial|open|none   dense: a wall hides all boxes; partial: a smaller wall hides some of them; open: the occluder hides nothing; none: no occluder at all
#   --retry=<seconds>            project setting rendering/occlusion_culling/guard/retry_seconds (default 5)
#   --guard=on|off               project setting rendering/occlusion_culling/guard/enabled (default on)
#   --frames=<n>                 number of frames to run (default 240)
#   --boxes=<n>                  boxes per side of the grid (default 60)

func _arg(name: String, default_value: String) -> String:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--" + name + "="):
			return a.substr(name.length() + 3)
	return default_value

func _ready() -> void:
	var scenario := _arg("scenario", "dense")
	var guard := _arg("guard", "on")
	var frames := int(_arg("frames", "240"))
	var side := int(_arg("boxes", "60"))
	ProjectSettings.set_setting("rendering/occlusion_culling/guard/enabled", guard == "on")
	ProjectSettings.set_setting("rendering/occlusion_culling/guard/retry_seconds", float(_arg("retry", "5")))

	var cam := Camera3D.new()
	cam.far = 500.0
	add_child(cam)

	var box_mesh := BoxMesh.new()
	box_mesh.size = Vector3(0.8, 0.8, 0.8)
	for x in side:
		for y in side:
			var mi := MeshInstance3D.new()
			mi.mesh = box_mesh
			mi.position = Vector3((x - side / 2.0) * 1.2, (y - side / 2.0) * 1.2, -30.0 - (x + y) % 7 * 2.0)
			add_child(mi)

	if scenario != "none":
		var occluder := OccluderInstance3D.new()
		var shape := BoxOccluder3D.new()
		if scenario == "dense":
			shape.size = Vector3(400.0, 400.0, 1.0)
			occluder.position = Vector3(0, 0, -10)
		elif scenario == "partial":
			shape.size = Vector3(10.0, 6.0, 1.0)
			occluder.position = Vector3(0, 0, -10)
		else:
			shape.size = Vector3(1.0, 1.0, 1.0)
			occluder.position = Vector3(300, 0, 100)
		occluder.occluder = shape
		add_child(occluder)

	var vp := get_viewport().get_viewport_rid()
	var total_us := 0
	var counted := 0
	for i in frames:
		await get_tree().process_frame
		if i >= frames - 60:
			total_us += Time.get_ticks_usec() - _last
			counted += 1
		_last = Time.get_ticks_usec()
	var info: Dictionary = RenderingServer.viewport_get_occlusion_culling_info(vp)
	var drawn := RenderingServer.viewport_get_render_info(vp, RenderingServer.VIEWPORT_RENDER_INFO_TYPE_VISIBLE, RenderingServer.VIEWPORT_RENDER_INFO_OBJECTS_IN_FRAME)
	print("OCCLUSION scenario=%s guard=%s state=%s reason=%s pauses=%d update_us=%.1f saving_us=%.1f tested=%.0f occluded=%.0f frame_ms=%.2f drawn=%d" % [
		scenario, guard, info.get("state"), info.get("pause_reason", ""), info.get("pause_count", 0), info.get("update_cost_us", 0.0),
		info.get("estimated_saving_us", 0.0), info.get("tested_objects", 0.0), info.get("occluded_objects", 0.0), total_us / 1000.0 / maxi(counted, 1), drawn])
	get_tree().quit()

var _last := 0
