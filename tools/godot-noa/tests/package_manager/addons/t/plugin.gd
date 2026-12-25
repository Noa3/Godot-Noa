@tool
extends EditorPlugin
func _enter_tree():
	await get_tree().create_timer(2.0).timeout
	var ok := true
	var base := OS.get_cache_dir().path_join("godot_noa_pm_test")
	OS.execute("rm", ["-rf", base])
	var repo := base.path_join("repo")
	var folder := base.path_join("folder")
	DirAccess.make_dir_recursive_absolute(repo)
	DirAccess.make_dir_recursive_absolute(folder.path_join("sub"))
	OS.execute("sh", ["-c", "cd '%s' && git init -q . && git config user.email a@b.c && git config user.name t && printf '{\"name\":\"cool_pkg\",\"displayName\":\"Cool Package\",\"version\":\"1.0.0\"}' > package.json && echo hi > data.txt && git add -A && git commit -qm v1" % repo])
	OS.execute("sh", ["-c", "cd '%s' && printf '{\"name\":\"folder_pkg\",\"version\":\"0.2.0\"}' > package.json && echo x > f.txt && echo y > sub/g.txt" % folder])
	var r = PackageManager.add_from_git(repo)
	print("add git: ", r)
	ok = ok and r.error == 0 and r.name == "cool_pkg" and FileAccess.file_exists("res://packages/cool_pkg/data.txt") and not DirAccess.dir_exists_absolute(ProjectSettings.globalize_path("res://packages/cool_pkg/.git"))
	r = PackageManager.add_from_folder(folder)
	print("add folder: ", r)
	ok = ok and r.error == 0 and FileAccess.file_exists("res://packages/folder_pkg/sub/g.txt")
	r = PackageManager.update("cool_pkg")
	print("update same: ", r)
	ok = ok and r.error == 0 and "up to date" in r.message
	# new commit in repo
	OS.execute("sh", ["-c", "cd '%s' && printf '{\"name\":\"cool_pkg\",\"displayName\":\"Cool Package\",\"version\":\"1.1.0\"}' > package.json && git commit -qam v2" % repo])
	r = PackageManager.update("cool_pkg")
	print("update new: ", r)
	var versions := {}
	for p in PackageManager.list_installed(): versions[p.name] = p.version
	print("versions: ", versions)
	ok = ok and versions.get("cool_pkg") == "1.1.0" and versions.get("folder_pkg") == "0.2.0"
	print("manifest: ", FileAccess.get_file_as_string("res://packages.json"))
	# restore after deleting the folder
	OS.execute("rm", ["-rf", ProjectSettings.globalize_path("res://packages/cool_pkg")])
	r = PackageManager.restore()
	print("restore: ", r)
	ok = ok and r.error == 0 and FileAccess.file_exists("res://packages/cool_pkg/data.txt")
	r = PackageManager.remove("folder_pkg")
	print("remove: ", r)
	ok = ok and r.error == 0 and not DirAccess.dir_exists_absolute(ProjectSettings.globalize_path("res://packages/folder_pkg"))
	ok = ok and not ("folder_pkg" in FileAccess.get_file_as_string("res://packages.json"))
	r = PackageManager.add_from_git("/nonexistent/repo")
	print("bad git: ", r)
	ok = ok and r.error != 0
	OS.execute("rm", ["-rf", base])
	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit()
