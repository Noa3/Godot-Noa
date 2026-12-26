extends SceneTree

# Usage: godot --headless --path <project> --script make_fixtures.gd -- <stage>
# Creates test files that cannot be written as plain text in the repository: images, a glTF model and an OBJ
# model with external textures, a binary scene, a binary material and a file in an unknown format.
#
# Stage 1 writes the files that need no import. The project is then imported, so that stage 2 can load the
# images and save the binary files that refer to them.

func _png(path: String, color: Color) -> void:
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())
	var img := Image.create(4, 4, false, Image.FORMAT_RGBA8)
	img.fill(color)
	img.save_png(path)

func _text(path: String, text: String) -> void:
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()

func _blob(path: String, ref: String) -> void:
	# A file in a format nobody knows: random-looking bytes with a path inside.
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_buffer(PackedByteArray([0, 1, 2, 255, 0, 7, 0, 0]))
	f.store_buffer(ref.to_utf8_buffer())
	f.store_buffer(PackedByteArray([0, 0, 9, 0, 200]))
	f.close()

func _stage1() -> void:
	_png("res://art/tex_scene.png", Color.RED)
	_png("res://art/tex_material.png", Color.GREEN)
	_png("res://art/tex_unused.png", Color.BLUE)
	_png("res://models/textures/ship_tex.png", Color.YELLOW)
	_png("res://models/textures/crate_tex.png", Color.ORANGE)

	var buf := PackedByteArray()
	buf.resize(60)
	for i in 9:
		buf.encode_float(i * 4, float([0, 0, 0, 1, 0, 0, 0, 1, 0][i]))
	for i in 6:
		buf.encode_float(36 + i * 4, float([0, 0, 1, 0, 0, 1][i]))
	var gltf := {
		"asset": {"version": "2.0"},
		"scene": 0,
		"scenes": [{"nodes": [0]}],
		"nodes": [{"mesh": 0}],
		"meshes": [{"primitives": [{"attributes": {"POSITION": 0, "TEXCOORD_0": 1}, "material": 0}]}],
		"materials": [{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}}],
		"textures": [{"source": 0}],
		"images": [{"uri": "textures/ship_tex.png"}],
		"buffers": [{"byteLength": 60, "uri": "data:application/octet-stream;base64," + Marshalls.raw_to_base64(buf)}],
		"bufferViews": [{"buffer": 0, "byteOffset": 0, "byteLength": 36}, {"buffer": 0, "byteOffset": 36, "byteLength": 24}],
		"accessors": [
			{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3", "min": [0, 0, 0], "max": [1, 1, 0]},
			{"bufferView": 1, "componentType": 5126, "count": 3, "type": "VEC2"},
		],
	}
	_text("res://models/ship.gltf", JSON.stringify(gltf))

	_text("res://models/crate.obj", "mtllib crate.mtl\no Crate\nv 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0 1\nusemtl crate\nf 1/1 2/2 3/3\n")
	_text("res://models/crate.mtl", "newmtl crate\nKd 1 1 1\nmap_Kd textures/crate_tex.png\n")

	_blob("res://data/blob.bin", "res://data/hidden_ref.json")
	_text("res://data/hidden_ref.json", "{\"hidden\": true}")
	_blob("res://data/unused_blob.bin", "res://data/only_in_unused_blob.json")
	_text("res://data/only_in_unused_blob.json", "{\"orphan\": true}")
	print("FIXTURE: stage 1 done")

func _stage2() -> void:
	DirAccess.make_dir_recursive_absolute("res://levels")
	var root := Node2D.new()
	root.name = "BinaryLevel"
	root.set_script(load("res://scripts/only_in_binary.gd"))
	var sprite := Sprite2D.new()
	sprite.name = "Sprite"
	sprite.texture = load("res://art/tex_scene.png")
	root.add_child(sprite)
	sprite.owner = root
	var scene := PackedScene.new()
	scene.pack(root)
	var err := ResourceSaver.save(scene, "res://levels/binary_level.scn")
	print("FIXTURE: binary scene saved, error code ", err)
	var mat := StandardMaterial3D.new()
	mat.albedo_texture = load("res://art/tex_material.png")
	var err2 := ResourceSaver.save(mat, "res://resources/mat.material")
	print("FIXTURE: binary material saved, error code ", err2)
	quit(0 if err == OK and err2 == OK else 1)

func _init() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() > 0 and args[0] == "2":
		_stage2()
	else:
		_stage1()
		quit(0)
