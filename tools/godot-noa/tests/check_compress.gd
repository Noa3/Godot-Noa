extends SceneTree

# Usage: godot --headless --script check_compress.gd -- <pack.pck> [<patch.pck>] [--list <file>...]
# Loads the pack(s) and prints what a game would see, so that two packs can be compared line by line:
#   FILE:<path>:<size>:<md5 of the whole file>
#   SEEK:<path>:<md5 of 64 bytes read from the middle>:<32-bit number read at the end minus 4>
#   TEX:<path>:<width>x<height>:<format>
# Prints PACK:ERROR and exits with 1 if a pack cannot be loaded.

func _walk(dir_path: String, out: Array) -> void:
	var d := DirAccess.open(dir_path)
	if d == null:
		return
	d.list_dir_begin()
	var name := d.get_next()
	while name != "":
		if d.current_is_dir():
			if not name.begins_with("."):
				_walk(dir_path.path_join(name), out)
		else:
			out.append(dir_path.path_join(name))
		name = d.get_next()

func _init() -> void:
	var packs := []
	for a in OS.get_cmdline_user_args():
		packs.append(a)
	for p in packs:
		if not ProjectSettings.load_resource_pack(p):
			print("PACK:ERROR could not load ", p)
			quit(1)
			return
	var files := []
	_walk("res://", files)
	files.sort()
	for path in files:
		if path.ends_with(".remap") or path.ends_with(".import"):
			continue
		var f := FileAccess.open(path, FileAccess.READ)
		if f == null:
			print("FILE:", path, ":UNREADABLE")
			continue
		var whole := f.get_buffer(f.get_length())
		print("FILE:", path, ":", whole.size(), ":", _md5(whole))
		if whole.size() > 200:
			f.seek(whole.size() / 2)
			var part := f.get_buffer(64)
			f.seek(whole.size() - 4)
			var tail := f.get_32()
			f.seek(10)
			var again := f.get_buffer(16)
			print("SEEK:", path, ":", _md5(part), ":", tail, ":", _md5(again), ":", f.eof_reached())
		f.close()
		if path.ends_with(".ctex"):
			continue
	for path in ["res://tex_a.png", "res://tex_b.png", "res://tex_c.png"]:
		var tex = load(path)
		if tex is Texture2D:
			var img: Image = tex.get_image()
			print("TEX:", path, ":", tex.get_width(), "x", tex.get_height(), ":", img.get_format() if img else -1)
		else:
			print("TEX:", path, ":NOT LOADED")
	quit(0)

func _md5(data: PackedByteArray) -> String:
	var ctx := HashingContext.new()
	ctx.start(HashingContext.HASH_MD5)
	ctx.update(data)
	return ctx.finish().hex_encode()
