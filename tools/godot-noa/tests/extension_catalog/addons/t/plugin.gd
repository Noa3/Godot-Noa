@tool
extends EditorPlugin

func _zip(path: String, files: Dictionary) -> void:
	var z := ZIPPacker.new()
	z.open(path)
	for n in files:
		z.start_file(n)
		z.write_file(files[n].to_utf8_buffer())
		z.close_file()
	z.close()

func _entry(id: String, zip: String, extra := {}) -> Dictionary:
	var d := {"id": id, "name": id.capitalize(), "version": "1.0", "install_to": "res://addons/" + id,
		"download_url": "https://example.com/" + id + ".zip", "sha256": FileAccess.get_sha256(zip)}
	d.merge(extra, true)
	var r = ExtensionCatalog.parse_entry(JSON.stringify(d))
	if r.error != 0:
		print("parse failed: ", r)
		return {}
	return r.entry

func _enter_tree():
	await get_tree().create_timer(2.0).timeout
	var ok := true
	var base := OS.get_cache_dir().path_join("godot_noa_ext_test")
	OS.execute("rm", ["-rf", base])
	DirAccess.make_dir_recursive_absolute(base)
	DirAccess.remove_absolute(ProjectSettings.globalize_path("res://packages.json"))
	var consent := {"requires_user_consent": {"title": "Steam", "text": "You need a Steamworks account."}}

	# Good archive with one root folder: the folder is removed.
	var good := base.path_join("good.zip")
	_zip(good, {"steam-1.0/": "", "steam-1.0/a.txt": "A", "steam-1.0/sub/b.txt": "B"})
	var e := _entry("steam_ext", good, consent)
	ok = ok and not e.is_empty()
	var r = ExtensionCatalog.install_archive(e, good, false)
	print("no consent: ", r)
	ok = ok and r.error == ERR_UNAUTHORIZED and not DirAccess.dir_exists_absolute(ProjectSettings.globalize_path("res://addons/steam_ext"))
	r = ExtensionCatalog.install_archive(e, good, true)
	print("install: ", r)
	ok = ok and r.error == 0 and FileAccess.file_exists("res://addons/steam_ext/a.txt") and FileAccess.file_exists("res://addons/steam_ext/sub/b.txt")
	ok = ok and ExtensionCatalog.list_extensions().size() == 1
	ok = ok and not ("steam_ext" in FileAccess.get_file_as_string("res://project.godot"))

	# Archive laid out like a project: addons/<folder>/... goes straight into install_to.
	var proj := base.path_join("proj.zip")
	_zip(proj, {"addons/": "", "addons/godotsteam/": "", "addons/godotsteam/plugin.cfg": "c", "addons/godotsteam/win64/lib.dll": "L"})
	var pe := _entry("godotsteam", proj)
	r = ExtensionCatalog.install_archive(pe, proj, true)
	print("project layout: ", r)
	ok = ok and r.error == 0 and FileAccess.file_exists("res://addons/godotsteam/plugin.cfg") and FileAccess.file_exists("res://addons/godotsteam/win64/lib.dll") and not DirAccess.dir_exists_absolute(ProjectSettings.globalize_path("res://addons/godotsteam/godotsteam"))
	# Same layout with a second folder or a different folder name is refused.
	var other := base.path_join("other.zip")
	_zip(other, {"addons/godotsteam/a.txt": "a", "addons/evil/b.txt": "b"})
	r = ExtensionCatalog.install_archive(_entry("godotsteam", other), other, true)
	print("project layout, extra folder: ", r.error)
	ok = ok and r.error == ERR_INVALID_DATA and not DirAccess.dir_exists_absolute(ProjectSettings.globalize_path("res://addons/evil"))
	r = ExtensionCatalog.install_archive(_entry("steam2", proj, {"install_to": "res://addons/steam2"}), proj, true)
	print("project layout, other install_to: ", r.error)
	ok = ok and r.error == ERR_INVALID_DATA and not DirAccess.dir_exists_absolute(ProjectSettings.globalize_path("res://addons/steam2"))
	ExtensionCatalog.remove_extension("godotsteam")

	# Wrong hash.
	var bad := e.duplicate()
	bad["sha256"] = "0".repeat(64)
	bad["id"] = "other"; bad["install_to"] = "res://addons/other"
	r = ExtensionCatalog.install_archive(bad, good, true)
	print("bad hash: ", r)
	ok = ok and r.error == ERR_FILE_CORRUPT and not DirAccess.dir_exists_absolute(ProjectSettings.globalize_path("res://addons/other"))

	# Unsafe paths and links.
	for name in ["../evil.txt", "/abs.txt", "a/../../evil.txt", "C:/x.txt"]:
		var z := base.path_join("evil.zip")
		_zip(z, {"ok/file.txt": "x", name: "bad"})
		r = ExtensionCatalog.install_archive(_entry("evil", z), z, true)
		print("unsafe ", name, ": ", r.error)
		ok = ok and r.error == ERR_INVALID_DATA and not DirAccess.dir_exists_absolute(ProjectSettings.globalize_path("res://addons/evil"))
	ok = ok and not FileAccess.file_exists(base.path_join("evil.txt")) and not FileAccess.file_exists("res://evil.txt")

	# Entry validation.
	var good_json := {"id": "x", "install_to": "res://addons/x", "download_url": "https://e.com/x.zip", "sha256": "a".repeat(64)}
	ok = ok and ExtensionCatalog.parse_entry(JSON.stringify(good_json)).error == 0
	for change in [{"download_url": "http://e.com/x.zip"}, {"download_url": "https://u:p@e.com/x.zip"}, {"download_url": "file:///etc/passwd"},
			{"sha256": ""}, {"sha256": "zz"}, {"install_to": "res://addons/../x"}, {"install_to": "res://addons/a/b"},
			{"install_to": "res://"}, {"install_to": "res://scripts"}, {"install_to": "/tmp/x"}, {"id": "../x"}]:
		var d := good_json.duplicate()
		d.merge(change, true)
		var pr = ExtensionCatalog.parse_entry(JSON.stringify(d))
		print("reject ", change, ": ", pr.error)
		ok = ok and pr.error != 0
	ok = ok and ExtensionCatalog.parse_entry("not json").error != 0
	var idx := ExtensionCatalog.parse_index('{"entries":["steam.json","../x.json","a/b.json","noext","ok-1.json",5]}')
	print("index: ", idx)
	ok = ok and idx == PackedStringArray(["steam.json", "ok-1.json"])

	# The package manager only removes what it installed itself.
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path("res://addons/handmade"))
	var hf := FileAccess.open("res://addons/handmade/my_work.txt", FileAccess.WRITE)
	hf.store_string("precious")
	hf.close()
	for n in ["handmade", "t"]:
		r = PackageManager.remove(n)
		print("remove not managed ", n, ": ", r)
		ok = ok and r.error == ERR_UNAUTHORIZED
	ok = ok and FileAccess.file_exists("res://addons/handmade/my_work.txt") and FileAccess.file_exists("res://addons/t/plugin.gd")
	var managed := {}
	for p in PackageManager.list_installed(): managed[p.name] = p.managed
	print("managed: ", managed)
	ok = ok and managed.get("handmade") == false and managed.get("t") == false and managed.get("steam_ext") == true
	r = PackageManager.remove("steam_ext")
	print("remove via package manager: ", r)
	ok = ok and r.error == 0 and not DirAccess.dir_exists_absolute(ProjectSettings.globalize_path("res://addons/steam_ext")) and ExtensionCatalog.list_extensions().is_empty()
	OS.execute("rm", ["-rf", ProjectSettings.globalize_path("res://addons/handmade")])
	r = ExtensionCatalog.install_archive(e, good, true)
	ok = ok and r.error == 0

	# Remove, also with a manipulated packages.json.
	r = ExtensionCatalog.remove_extension("steam_ext")
	print("remove: ", r)
	ok = ok and r.error == 0 and not DirAccess.dir_exists_absolute(ProjectSettings.globalize_path("res://addons/steam_ext")) and ExtensionCatalog.list_extensions().is_empty()
	var f := FileAccess.open("res://packages.json", FileAccess.WRITE)
	f.store_string('{"dependencies":{},"extensions":{"x":{"install_to":"res://"}}}')
	f.close()
	r = ExtensionCatalog.remove_extension("x")
	print("remove hostile: ", r)
	ok = ok and r.error != 0 and FileAccess.file_exists("res://project.godot")

	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit()
