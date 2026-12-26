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

	# The per-computer store: the installed archive is kept by hash and found again, a damaged one is dropped.
	var store := base.path_join("store")
	ExtensionCatalog.set_store_dir(store)
	ok = ok and ExtensionCatalog.store_find(sha) == ""
	var e2: Dictionary = ExtensionCatalog.entry_from_record("ext_a", manifest.extensions.ext_a)
	OS.execute("rm", ["-rf", ProjectSettings.globalize_path("res://addons/ext_a")])
	r = ExtensionCatalog.install_archive(e2, zip, true)
	ok = ok and r.error == 0
	var stored: String = ExtensionCatalog.store_find(sha)
	print("stored: ", stored)
	ok = ok and stored != "" and FileAccess.get_sha256(stored) == sha
	var damaged := FileAccess.open(stored, FileAccess.WRITE)
	damaged.store_string("broken")
	damaged.close()
	ok = ok and ExtensionCatalog.store_find(sha) == "" and not FileAccess.file_exists(stored)

	# Git skips an unchanged package; a change is noticed; "Take Over" commits it; license-bound ones cannot be taken over.
	ok = ok and FileAccess.get_file_as_string("res://addons/ext_a/.gitignore").contains("\n*\n")
	ok = ok and FileAccess.get_file_as_string("res://packages/folderpkg/.gitignore").contains("\n*\n")
	ok = ok and PackageManager.get_modified().is_empty()
	var w := FileAccess.open("res://packages/folderpkg/new.txt", FileAccess.WRITE)
	w.store_string("mine")
	w.close()
	ok = ok and PackageManager.get_modified() == PackedStringArray(["folderpkg"])
	r = PackageManager.adopt("folderpkg")
	print("adopt: ", r)
	ok = ok and r.error == 0 and not FileAccess.file_exists("res://packages/folderpkg/.gitignore")
	ok = ok and PackageManager.get_modified().is_empty()
	# Updating a package that was taken over does not bring the .gitignore back.
	r = PackageManager.update("folderpkg")
	print("update: ", r)
	ok = ok and not FileAccess.file_exists("res://packages/folderpkg/.gitignore")
	var nr_zip := base.path_join("nr.zip")
	_zip(nr_zip, {"n.txt": "N"})
	var nr := {"id": "nr_ext", "name": "NR", "version": "1", "install_to": "res://addons/nr_ext", "sha256": FileAccess.get_sha256(nr_zip), "download_url": "https://example.com/n.zip", "no_redistribute": true}
	var nre: Dictionary = ExtensionCatalog.parse_entry(JSON.stringify(nr)).entry
	ok = ok and nre.no_redistribute
	ProjectSettings.set_setting("godot_noa/packages/keep_in_git", true)
	r = ExtensionCatalog.install_archive(nre, nr_zip, true)
	ok = ok and r.error == 0 and FileAccess.file_exists("res://addons/nr_ext/.gitignore")
	r = PackageManager.adopt("nr_ext")
	ok = ok and r.error == ERR_UNAUTHORIZED and FileAccess.file_exists("res://addons/nr_ext/.gitignore")
	# With the setting on, other new packages are not ignored.
	r = ExtensionCatalog.install_archive(ExtensionCatalog.entry_from_record("ext_a", manifest.extensions.ext_a), zip, true)
	ok = ok and r.error == 0 and FileAccess.file_exists("res://addons/ext_a/.gitignore") # existing folder keeps its state
	ExtensionCatalog.remove_extension("nr_ext")
	ExtensionCatalog.set_store_dir("")

	# packages.wanted.json (written by the Unity import): valid ids the project does not have, no duplicates; the file goes away when nothing is left.
	var wf := FileAccess.open("res://packages.wanted.json", FileAccess.WRITE)
	wf.store_string(JSON.stringify({"wanted": ["spline_kit", "bad id!", "../x", "spline_kit", "ext_a", 5, "level_kit"]}))
	wf.close()
	var wanted: PackedStringArray = PackageLock.get_wanted()
	print("wanted: ", wanted)
	ok = ok and wanted == PackedStringArray(["spline_kit", "level_kit"]) # ext_a is in the project already
	ok = ok and FileAccess.file_exists("res://packages.wanted.json")
	wf = FileAccess.open("res://packages.wanted.json", FileAccess.WRITE)
	wf.store_string('{"wanted": ["ext_a"]}')
	wf.close()
	ok = ok and PackageLock.get_wanted().is_empty() and not FileAccess.file_exists("res://packages.wanted.json")
	wf = FileAccess.open("res://packages.wanted.json", FileAccess.WRITE)
	wf.store_string("not json")
	wf.close()
	ok = ok and PackageLock.get_wanted().is_empty() and not FileAccess.file_exists("res://packages.wanted.json")

	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit()
