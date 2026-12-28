extends SceneTree
# Does what the project manager does when a Unity folder is imported: copy it and create the Godot project.
# Usage: godot --headless -s convert.gd -- SOURCE DESTINATION


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() != 2:
		printerr("usage: -s convert.gd -- SOURCE DESTINATION")
		quit(2)
		return
	var err: int = UnityProjectImport.import_folder(args[0], args[1])
	print("import_folder: ", error_string(err))
	quit(0 if err == OK else 1)
