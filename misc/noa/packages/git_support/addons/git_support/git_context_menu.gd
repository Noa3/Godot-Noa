@tool
extends EditorContextMenuPlugin
## The right-click menu of the project window: Git entries for the selected files and folders.

const Texts := preload("git_texts.gd")

var plugin: EditorPlugin


func _popup_menu(paths: PackedStringArray) -> void:
	var service = plugin.service
	if not service.is_repo():
		add_context_menu_item(Texts.t("Git: Start Git for this project..."), func(_p): plugin.dock.show_init_dialog())
		return
	var groups: Array = plugin.groups_for(paths)
	if not groups.is_empty():
		add_context_menu_item(Texts.t("Git: Commit..."), func(_p): plugin.dock.check_only(_group_paths(groups)))
		add_context_menu_item(Texts.t("Git: Show changes"), func(_p): plugin.dock.show_diff(groups[0]))
		add_context_menu_item(Texts.t("Git: Revert changes..."), func(_p): plugin.dock.revert_groups(groups))
	if paths.size() == 1:
		add_context_menu_item(Texts.t("Git: History"), func(_p): plugin.dock.show_history(plugin.repo_path_of(paths[0])))
	if paths.size() >= 1 and not paths[0].ends_with("/"):
		add_context_menu_item(Texts.t("Git: Lock file (LFS)"), func(_p): plugin.dock.lock_paths(paths, true))
		add_context_menu_item(Texts.t("Git: Unlock file (LFS)"), func(_p): plugin.dock.lock_paths(paths, false))
	add_context_menu_item(Texts.t("Git: Add to .gitignore"), func(_p): _ignore(paths))


func _group_paths(groups: Array) -> PackedStringArray:
	var result := PackedStringArray()
	for group in groups:
		result.append(group["path"])
	return result


func _ignore(paths: PackedStringArray) -> void:
	# What was right-clicked, as it is (a folder stays one entry), with the .import / .uid files of a resource.
	var items: Array = []
	for path in paths:
		var repo_path: String = plugin.repo_path_of(path)
		var all := PackedStringArray([repo_path])
		for companion in [".import", ".uid"]:
			if not path.ends_with("/") and FileAccess.file_exists(path + companion):
				all.append(repo_path + companion)
		items.append({"path": repo_path, "paths": all})
	plugin.dock.ignore_groups(items)
