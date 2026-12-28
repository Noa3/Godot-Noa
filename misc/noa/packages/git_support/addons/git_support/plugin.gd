@tool
extends EditorPlugin
## Git for the project: marks on the files in the project window, a Git dock to commit, push and
## pull, and entries in the right-click menu. It uses the git program that is installed, so
## sign-in, SSH keys, commit signing and Git LFS work exactly as set up on this computer.

const GitService := preload("git_service.gd")
const GitDock := preload("git_dock.gd")
const GitContextMenu := preload("git_context_menu.gd")
const GitRunner := preload("git_runner.gd")
const Parse := preload("git_parse.gd")
const Texts := preload("git_texts.gd")

const MARK_SOURCE := &"git"

var service: GitService
var dock: GitDock
var context_menu: EditorContextMenuPlugin
var _debounce: Timer
var _poll: Timer
var _marks_signature := 0
var _set_terminal_prompt := false


func _enter_tree() -> void:
	var settings := EditorInterface.get_editor_settings()
	_default_setting(settings, "git_support/executable", "")
	_default_setting(settings, "git_support/show_ignored_files", true)
	_default_setting(settings, "git_support/self_hosted_hosts", {})
	_default_setting(settings, "git_support/refresh_seconds", 30)

	# Git must never wait for a typed password: sign-in comes from a credential helper or an SSH agent.
	if OS.get_environment("GIT_TERMINAL_PROMPT").is_empty():
		OS.set_environment("GIT_TERMINAL_PROMPT", "0")
		_set_terminal_prompt = true

	var project_dir := ProjectSettings.globalize_path("res://")
	service = GitService.new(project_dir, GitRunner.find_executable(String(settings.get_setting("git_support/executable"))))
	service.show_ignored = bool(settings.get_setting("git_support/show_ignored_files"))
	service.extra_hosts = settings.get_setting("git_support/self_hosted_hosts")
	service.state_changed.connect(_on_state_changed)

	dock = GitDock.new()
	dock.setup(service)
	add_dock(dock)

	context_menu = GitContextMenu.new()
	context_menu.plugin = self
	add_context_menu_plugin(EditorContextMenuPlugin.CONTEXT_SLOT_FILESYSTEM, context_menu)
	add_tool_menu_item(Texts.t("Git: Commit..."), func(): dock.check_only(PackedStringArray(service.state.get("groups", []).map(func(g): return g["path"]))))

	_debounce = Timer.new()
	_debounce.one_shot = true
	_debounce.wait_time = 1.0
	_debounce.timeout.connect(service.refresh)
	add_child(_debounce)
	_poll = Timer.new()
	_poll.wait_time = maxf(5.0, float(settings.get_setting("git_support/refresh_seconds")))
	_poll.timeout.connect(_on_poll)
	add_child(_poll)
	_poll.start()
	EditorInterface.get_resource_filesystem().filesystem_changed.connect(_debounce.start)
	service.refresh()


func _exit_tree() -> void:
	if service == null:
		return
	if EditorInterface.get_resource_filesystem().filesystem_changed.is_connected(_debounce.start):
		EditorInterface.get_resource_filesystem().filesystem_changed.disconnect(_debounce.start)
	_clear_marks()
	remove_tool_menu_item(Texts.t("Git: Commit..."))
	remove_context_menu_plugin(context_menu)
	remove_dock(dock)
	dock.queue_free()
	if _set_terminal_prompt:
		OS.unset_environment("GIT_TERMINAL_PROMPT")


func _notification(what: int) -> void:
	if what == NOTIFICATION_APPLICATION_FOCUS_IN and service != null:
		_debounce.start()


func _default_setting(settings: EditorSettings, key: String, value: Variant) -> void:
	if not settings.has_setting(key):
		settings.set_setting(key, value)
	settings.set_initial_value(key, value, false)


func _on_poll() -> void:
	if DisplayServer.window_is_focused():
		service.refresh()


# ------------------------------------------------------------------ marks in the project window

func _on_state_changed(state: Dictionary) -> void:
	var dock_api := EditorInterface.get_file_system_dock()
	if not dock_api.has_method("set_path_marks"):
		return # an engine without the marks hook: the Git dock still works
	if not state.get("is_repo", false) or not state.get("ok", false):
		_clear_marks()
		return
	var extra := {"incoming": state.get("incoming", PackedStringArray()), "overlap": state.get("overlap", PackedStringArray()), "locked": service.locks}
	var marks := Parse.build_marks(state["groups"], state["ignored"], state["prefix"], Texts.t, extra)
	var signature := hash(marks)
	if signature == _marks_signature:
		return
	_marks_signature = signature
	dock_api.set_path_marks(MARK_SOURCE, marks)


func _clear_marks() -> void:
	_marks_signature = 0
	var dock_api := EditorInterface.get_file_system_dock()
	if dock_api.has_method("clear_path_marks"):
		dock_api.clear_path_marks(MARK_SOURCE)


## The path of a res:// file or folder as the repository knows it.
func repo_path_of(res_path: String) -> String:
	var relative := res_path.trim_prefix("res://").trim_suffix("/")
	return String(service.state.get("prefix", "")) + relative


## The changed resources at or below the given res:// paths.
func groups_for(paths: PackedStringArray) -> Array:
	var wanted: Array = []
	for path in paths:
		wanted.append(repo_path_of(path))
	var result: Array = []
	for group in service.state.get("groups", []):
		var group_path: String = group["path"]
		for target in wanted:
			if target == "" or group_path == target or group_path.begins_with(target + "/"):
				result.append(group)
				break
	return result
