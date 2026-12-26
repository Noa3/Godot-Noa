extends SceneTree
## Writes big binary textures (ImageTexture .res files) and a scene that uses them: a loading time that
## needs no script loader. Run once: godot --headless --path . -s make_heavy.gd -- [count] [size]

func _init() -> void:
	var args := OS.get_cmdline_user_args()
	var count := int(args[0]) if args.size() > 0 else 12
	var size := int(args[1]) if args.size() > 1 else 4096
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	var scene := "[gd_scene format=3]\n\n"
	var ids := ""
	for i in count:
		var img := Image.create_empty(size, size, false, Image.FORMAT_RGBA8)
		var data := PackedByteArray()
		data.resize(size * size * 4)
		for j in range(0, data.size(), 4096):
			var chunk := PackedByteArray()
			chunk.resize(4096)
			for k in 4096:
				chunk[k] = rng.randi() & 255
			for k in 4096:
				data[j + k] = chunk[k]
		img.set_data(size, size, false, Image.FORMAT_RGBA8, data)
		var tex := ImageTexture.create_from_image(img)
		var path := "res://heavy_%02d.res" % i
		ResourceSaver.save(tex, path)
		scene += "[ext_resource type=\"Texture2D\" path=\"%s\" id=\"t%d\"]\n" % [path, i]
		ids += "ExtResource(\"t%d\")%s" % [i, ", " if i < count - 1 else ""]
	scene += "\n[ext_resource type=\"Script\" path=\"res://main.gd\" id=\"s\"]\n\n[node name=\"Main\" type=\"Control\"]\nlayout_mode = 3\nanchors_preset = 15\nanchor_right = 1.0\nanchor_bottom = 1.0\nscript = ExtResource(\"s\")\nparts = Array[Resource]([%s])\n\n[node name=\"Label\" type=\"Label\" parent=\".\"]\nlayout_mode = 1\nanchors_preset = 8\ntext = \"Game is running\"\n" % ids
	var f := FileAccess.open("res://main_heavy.tscn", FileAccess.WRITE)
	f.store_string(scene)
	quit()
