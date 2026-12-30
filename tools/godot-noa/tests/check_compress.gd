extends SceneTree

# Usage: godot --headless --script check_compress.gd -- <pack.pck> [<patch.pck>] [--list <file>...]
# Loads the pack(s) and prints what a game would see, so that two packs can be compared line by line:
#   FILE:<path>:<size>:<md5 of the whole file>
#   SEEK:<path>:<md5 of 64 bytes read from the middle>:<32-bit number read at the end minus 4>
#   TEX:<path>:<width>x<height>:<format>
#   STREAM:<path>:<md5 of many reads across chunk borders>   THREAD:<path>:<md5 read on a worker thread>
# Prints PACK:ERROR and exits with 1 if a pack cannot be loaded.

var jobs := []
var results := []

func _hash_job(i: int) -> void:
	var fa := FileAccess.open(jobs[i % jobs.size()], FileAccess.READ)
	results[i] = _md5(fa.get_buffer(fa.get_length()))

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
	# The imported textures live in a hidden folder; read them too (whole, seeks, streams, threads).
	var imported := DirAccess.open("res://.godot/imported")
	if imported:
		imported.list_dir_begin()
		var iname := imported.get_next()
		while iname != "":
			if iname.ends_with(".ctex"):
				files.append("res://.godot/imported/" + iname)
			iname = imported.get_next()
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
		if whole.size() > 1500000:
			# Reads like a game that streams: pieces of different sizes, across the 256 KiB chunk borders.
			var rng := RandomNumberGenerator.new()
			rng.seed = 3
			var mix := HashingContext.new()
			mix.start(HashingContext.HASH_MD5)
			for i in 40:
				var start := rng.randi() % (whole.size() - 10)
				var length := mini(rng.randi() % 3500000 + 1, whole.size() - start)
				if i % 4 == 0:
					start = maxi(0, (rng.randi() % (whole.size() / 262144) + 1) * 262144 - rng.randi() % 5)
					length = mini(rng.randi() % 50 + 1, whole.size() - start)
				f.seek(start)
				mix.update(f.get_buffer(length))
			f.seek(0)
			var guard := 0
			while not f.eof_reached() and guard < whole.size() / 100000 + 2:
				guard += 1
				var piece := f.get_buffer(100000)
				mix.update(piece)
				if piece.size() < 100000:
					break
			print("STREAM:", path, ":", mix.finish().hex_encode())
		f.close()
	# Loading on worker threads at the same time must not deadlock and must give the same data.
	for path in files:
		if path.ends_with("large.json") or path.ends_with("big.json") or path.ends_with("repeat.bin") or path.ends_with(".ctex"):
			jobs.append(path)
	results.resize(jobs.size() * 4)
	var group := WorkerThreadPool.add_group_task(_hash_job, results.size())
	WorkerThreadPool.wait_for_group_task_completion(group)
	for i in results.size():
		if results[i] != results[i % jobs.size()]:
			print("THREAD:MISMATCH ", jobs[i % jobs.size()])
	for i in jobs.size():
		print("THREAD:", jobs[i], ":", results[i])
	for path in ["res://tex_a.png", "res://tex_b.png", "res://tex_c.png", "res://tex_d.png"]:
		var tex = load(path)
		if tex is Texture2D:
			var img: Image = tex.get_image()
			print("TEX:", path, ":", tex.get_width(), "x", tex.get_height(), ":", img.get_format() if img else -1, ":", _md5(img.get_data()) if img else "")
		else:
			print("TEX:", path, ":NOT LOADED")
	quit(0)

func _md5(data: PackedByteArray) -> String:
	var ctx := HashingContext.new()
	ctx.start(HashingContext.HASH_MD5)
	ctx.update(data)
	return ctx.finish().hex_encode()
