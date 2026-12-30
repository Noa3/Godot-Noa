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

	# Update: version 2.0 replaces the folder as a whole. An unchanged old folder is deleted, a changed one is moved to
	# .godot/package_backups/<id>-<version>.
	var backups := ProjectSettings.globalize_path("res://.godot/package_backups")
	OS.execute("rm", ["-rf", backups])
	var v2 := base.path_join("v2.zip")
	_zip(v2, {"steam-2.0/": "", "steam-2.0/a.txt": "A2", "steam-2.0/c.txt": "C"})
	var e2 := _entry("steam_ext", v2, consent.duplicate().merged({"version": "2.0"}))
	r = ExtensionCatalog.install_archive(e2, v2, true)
	print("update: ", r)
	ok = ok and r.error == 0 and FileAccess.get_file_as_string("res://addons/steam_ext/a.txt") == "A2" and FileAccess.file_exists("res://addons/steam_ext/c.txt")
	ok = ok and not FileAccess.file_exists("res://addons/steam_ext/sub/b.txt") and not DirAccess.dir_exists_absolute(backups.path_join("steam_ext-1.0"))
	ok = ok and ExtensionCatalog.list_extensions().size() == 1 and ExtensionCatalog.list_extensions()[0].version == "2.0"
	var mf := FileAccess.open("res://addons/steam_ext/a.txt", FileAccess.WRITE)
	mf.store_string("mine")
	mf.close()
	r = ExtensionCatalog.install_archive(e, good, true)
	print("update over a changed folder: ", r)
	ok = ok and r.error == 0 and FileAccess.get_file_as_string("res://addons/steam_ext/a.txt") == "A" and not FileAccess.file_exists("res://addons/steam_ext/c.txt")
	ok = ok and FileAccess.get_file_as_string(backups.path_join("steam_ext-2.0/a.txt")) == "mine"
	# A folder the package manager never installed is kept as well.
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path("res://addons/handmade2"))
	var hf2 := FileAccess.open("res://addons/handmade2/my_work.txt", FileAccess.WRITE)
	hf2.store_string("precious")
	hf2.close()
	var h2 := base.path_join("h2.zip")
	_zip(h2, {"handmade2/new.txt": "n"})
	r = ExtensionCatalog.install_archive(_entry("handmade2", h2), h2, true)
	print("install over a folder that was not installed by the package manager: ", r)
	ok = ok and r.error == 0 and FileAccess.file_exists("res://addons/handmade2/new.txt") and not FileAccess.file_exists("res://addons/handmade2/my_work.txt")
	ok = ok and FileAccess.get_file_as_string(backups.path_join("handmade2-unmanaged/my_work.txt")) == "precious"
	ExtensionCatalog.remove_extension("handmade2")
	OS.execute("rm", ["-rf", backups])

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

	# Tools (kind "tool"): installed once for the editor, entries without kind keep working.
	var tools_dir := base.path_join("tools")
	var host := ExtensionCatalog.get_host_key()
	var tool_zip := base.path_join("tool.zip")
	_zip(tool_zip, {"ziglang/": "", "ziglang/zig": "#!/bin/sh\necho 0.1\n", "ziglang/zig.exe": "MZ", "ziglang/lib/a.txt": "A", "ziglang-0.1.dist-info/META": "x"})
	var tool_json := {"id": "zig", "kind": "tool", "name": "zig", "version": "0.1", "downloads": {
		host: {"url": "https://example.com/zig.zip", "sha256": FileAccess.get_sha256(tool_zip), "strip": "ziglang/", "executables": ["zig"]},
		"other.arm64": {"url": "https://example.com/z2.zip", "sha256": "b".repeat(64)}}}
	var extensions_before := ExtensionCatalog.list_extensions().size()
	var tr = ExtensionCatalog.parse_entry(JSON.stringify(tool_json))
	print("tool entry: ", tr.error)
	ok = ok and tr.error == 0 and tr.entry.kind == "tool" and tr.entry.downloads.has(host)
	var te = tr.entry
	r = ExtensionCatalog.install_tool_archive(te, tool_zip, false, host, tools_dir)
	print("tool install: ", r)
	ok = ok and r.error == 0 and FileAccess.file_exists(tools_dir.path_join("zig/0.1/zig")) and FileAccess.file_exists(tools_dir.path_join("zig/0.1/lib/a.txt"))
	ok = ok and not DirAccess.dir_exists_absolute(tools_dir.path_join("zig/0.1/ziglang")) and not FileAccess.file_exists(tools_dir.path_join("zig/0.1/META"))
	if OS.get_name() != "Windows":
		ok = ok and (FileAccess.get_unix_permissions(tools_dir.path_join("zig/0.1/zig")) & FileAccess.UNIX_EXECUTE_OWNER) != 0
	var listed := ExtensionCatalog.list_tools(tools_dir)
	print("tools: ", listed)
	ok = ok and listed.size() == 1 and listed[0].id == "zig" and listed[0].version == "0.1"
	ok = ok and ExtensionCatalog.list_extensions().size() == extensions_before # nothing is written into the project
	# Hash, host, consent and layout problems install nothing.
	var tbad = te.duplicate(true)
	tbad.downloads[host]["sha256"] = "0".repeat(64)
	r = ExtensionCatalog.install_tool_archive(tbad, tool_zip, true, host, tools_dir.path_join("x"))
	print("tool bad hash: ", r.error)
	ok = ok and r.error == ERR_FILE_CORRUPT and not DirAccess.dir_exists_absolute(tools_dir.path_join("x"))
	r = ExtensionCatalog.install_tool_archive(te, tool_zip, true, "other.x86_32", tools_dir.path_join("x"))
	print("tool no download for host: ", r.error)
	ok = ok and r.error == ERR_UNAVAILABLE
	var tconsent = te.duplicate(true)
	tconsent["requires_user_consent"] = {"title": "t", "text": "x"}
	r = ExtensionCatalog.install_tool_archive(tconsent, tool_zip, false, host, tools_dir.path_join("x"))
	ok = ok and r.error == ERR_UNAUTHORIZED
	var tmissing = te.duplicate(true)
	tmissing.downloads[host]["executables"] = ["nothere"]
	r = ExtensionCatalog.install_tool_archive(tmissing, tool_zip, true, host, tools_dir.path_join("y"))
	print("tool missing program: ", r.error)
	ok = ok and r.error == ERR_INVALID_DATA and ExtensionCatalog.list_tools(tools_dir.path_join("y")).is_empty()
	var evil_tool := base.path_join("evil_tool.zip")
	_zip(evil_tool, {"ziglang/zig": "x", "ziglang/../../evil.txt": "bad"})
	var tevil = te.duplicate(true)
	tevil.downloads[host]["sha256"] = FileAccess.get_sha256(evil_tool)
	r = ExtensionCatalog.install_tool_archive(tevil, evil_tool, true, host, tools_dir.path_join("z"))
	print("tool unsafe path: ", r.error)
	ok = ok and r.error == ERR_INVALID_DATA and not FileAccess.file_exists(tools_dir.path_join("evil.txt"))
	# Entry validation.
	for change in [{"downloads": {}}, {"downloads": {"linux": {"url": "https://e.com/a.zip", "sha256": "a".repeat(64)}}},
			{"downloads": {host: {"url": "http://e.com/a.zip", "sha256": "a".repeat(64)}}},
			{"downloads": {host: {"url": "https://e.com/a.zip", "sha256": "zz"}}},
			{"downloads": {host: {"url": "https://e.com/a.zip", "sha256": "a".repeat(64), "strip": "../x"}}},
			{"downloads": {host: {"url": "https://e.com/a.zip", "sha256": "a".repeat(64), "executables": ["/bin/sh"]}}},
			{"version": "../1"}, {"id": "../zig"}]:
		var d2 := tool_json.duplicate(true)
		d2.merge(change, true)
		var pr2 = ExtensionCatalog.parse_entry(JSON.stringify(d2))
		print("reject tool ", change, ": ", pr2.error)
		ok = ok and pr2.error != 0
	r = ExtensionCatalog.remove_tool("zig", tools_dir)
	print("tool remove: ", r)
	ok = ok and r.error == 0 and ExtensionCatalog.list_tools(tools_dir).is_empty()
	ok = ok and ExtensionCatalog.remove_tool("../x", tools_dir).error != 0
	# The real catalog of the repository stays valid, with and without kind.
	var cat_dir := ProjectSettings.globalize_path("res://").path_join("../../../../misc/noa/extensions/catalog")
	var cat_index := ExtensionCatalog.parse_index(FileAccess.get_file_as_string(cat_dir.path_join("index.json")))
	print("catalog files: ", cat_index)
	ok = ok and cat_index.has("steam.json") and cat_index.has("zig.json")
	for entry_file in cat_index:
		var cr = ExtensionCatalog.parse_entry(FileAccess.get_file_as_string(cat_dir.path_join(entry_file)))
		print("catalog entry ", entry_file, ": ", cr.error, " ", cr.message)
		ok = ok and cr.error == 0
		if cr.error == 0 and entry_file == "zig.json":
			ok = ok and cr.entry.kind == "tool" and cr.entry.downloads.size() == 6
		if cr.error == 0 and entry_file == "steam.json":
			ok = ok and cr.entry.kind == ""

	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit()
