extends SceneTree

# Usage: godot --headless --script check_pack.gd -- <pack.pck>
# Prints every .gd/.gdc file inside the pack, one per line, prefixed with "PACK:".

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
		elif name.ends_with(".gd") or name.ends_with(".gdc") or name.ends_with(".gd.remap"):
			out.append(dir_path.path_join(name))
		name = d.get_next()

func _init() -> void:
	var pack: String = OS.get_cmdline_user_args()[0]
	if not ProjectSettings.load_resource_pack(pack):
		print("PACK:ERROR could not load ", pack)
		quit(1)
		return
	var found := []
	_walk("res://", found)
	found.sort()
	for f in found:
		print("PACK:", f)
	quit(0)
