extends SceneTree
# Writes every key value of the imported "walk" animation, sampled 3 times per frame, to a JSON file.
# Usage: godot --headless --path P -s dump_animation.gd -- out.json

func _init() -> void:
	var out_path := OS.get_cmdline_user_args()[0]
	var scene: PackedScene = load("res://anim.gltf")
	var root := scene.instantiate()
	var player: AnimationPlayer = root.find_children("*", "AnimationPlayer", true, false)[0]
	var anim: Animation = player.get_animation("walk")
	var values := []
	var compressed := 0
	for i in anim.get_track_count():
		if anim.track_is_compressed(i):
			compressed += 1
		var row := []
		for s in int(anim.length * 90) + 1:
			var t := s / 90.0
			match anim.track_get_type(i):
				Animation.TYPE_POSITION_3D:
					var v := anim.position_track_interpolate(i, t)
					row.append([v.x, v.y, v.z])
				Animation.TYPE_ROTATION_3D:
					var q := anim.rotation_track_interpolate(i, t)
					row.append([q.x, q.y, q.z, q.w])
				Animation.TYPE_SCALE_3D:
					var v := anim.scale_track_interpolate(i, t)
					row.append([v.x, v.y, v.z])
		values.append(row)
	var f := FileAccess.open(out_path, FileAccess.WRITE)
	f.store_string(JSON.stringify({"tracks": anim.get_track_count(), "compressed_tracks": compressed, "values": values}))
	root.free()
	quit()
