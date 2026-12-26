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

func _enter_tree():
	await get_tree().create_timer(2.0).timeout
	var ok := true
	var base := OS.get_cache_dir().path_join("godot_noa_lock_test")
	OS.execute("rm", ["-rf", base])
	DirAccess.make_dir_recursive_absolute(base)
	OS.execute("rm", ["-rf", ProjectSettings.globalize_path("res://addons/ext_a"), ProjectSettings.globalize_path("res://packages")])

	var zip := base.path_join("a.zip")
	_zip(zip, {"a.txt": "A"})
	var sha := FileAccess.get_sha256(zip)
	var manifest := {
		"dependencies": {"folderpkg": {"source": "folder", "path": base.path_join("src")}},
		"extensions": {
			"ext_a": {"name": "Ext A", "version": "1.2", "install_to": "res://addons/ext_a", "sha256": sha, "download_url": "https://example.com/a.zip", "size_bytes": 2048, "license": "MIT", "consent_given": true},
			"bad_http": {"install_to": "res://addons/bad_http", "sha256": sha, "download_url": "http://example.com/a.zip"},
			"bad_sha": {"install_to": "res://addons/bad_sha", "sha256": "xyz", "download_url": "https://example.com/a.zip"},
			"bad_dir": {"install_to": "res://addons/../x", "sha256": sha, "download_url": "https://example.com/a.zip"},
		},
	}
	# A package folder to restore from.
	DirAccess.make_dir_recursive_absolute(base.path_join("src"))
	var f := FileAccess.open(base.path_join("src/package.json"), FileAccess.WRITE)
	f.store_string('{"name":"folderpkg","version":"3.0"}')
	f.close()
	var mf := FileAccess.open("res://packages.json", FileAccess.WRITE)
	mf.store_string(JSON.stringify(manifest, "\t", true))
	mf.close()

	var missing: Array = PackageLock.get_missing()
	print("missing: ", missing)
	# Invalid records never show up (they could never be installed).
	var ids := []
	for m in missing:
		ids.append(m.id)
	ids.sort()
	ok = ok and ids == ["ext_a", "folderpkg"]
	var text: String = PackageLock.describe(missing)
	print(text)
	ok = ok and "https://example.com/a.zip" in text and "MIT" in text and "2 package" in text
	var total: Dictionary = PackageLock.get_total_size(missing)
	ok = ok and total.bytes == 2048 and total.unknown == 1

	# The record is enough to install the extension again; the hash is checked.
	var entry: Dictionary = ExtensionCatalog.entry_from_record("ext_a", manifest.extensions.ext_a)
	ok = ok and not entry.is_empty() and entry.download_url == "https://example.com/a.zip"
	ok = ok and ExtensionCatalog.entry_from_record("bad_http", manifest.extensions.bad_http).is_empty()
	ok = ok and ExtensionCatalog.entry_from_record("bad_sha", manifest.extensions.bad_sha).is_empty()
	ok = ok and ExtensionCatalog.entry_from_record("bad_dir", manifest.extensions.bad_dir).is_empty()
	var other := base.path_join("b.zip")
	_zip(other, {"b.txt": "B"})
	var r = ExtensionCatalog.install_archive(entry, other, true)
	ok = ok and r.error == ERR_FILE_CORRUPT and not DirAccess.dir_exists_absolute(ProjectSettings.globalize_path("res://addons/ext_a"))
	r = ExtensionCatalog.install_archive(entry, zip, true)
	print("install: ", r)
	ok = ok and r.error == 0 and FileAccess.file_exists("res://addons/ext_a/a.txt")
	# install_archive rewrote packages.json: the record keeps what a restore needs.
	var after = JSON.parse_string(FileAccess.get_file_as_string("res://packages.json"))
	ok = ok and after.extensions.ext_a.download_url == "https://example.com/a.zip" and after.extensions.ext_a.license == "MIT"

	# Git/folder packages come back through the restorer.
	var rest := PackageRestorer.new()
	add_child(rest)
	var done := [null]
	rest.finished.connect(func(res): done[0] = res)
	rest.start()
	await get_tree().create_timer(1.0).timeout
	print("restorer: ", done[0])
	ok = ok and done[0] != null and done[0].error == 0 and DirAccess.dir_exists_absolute(ProjectSettings.globalize_path("res://packages/folderpkg"))
	ok = ok and PackageLock.get_missing().is_empty()

	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit()
