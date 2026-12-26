@tool
extends EditorDock
## The Git dock: branch and host, the list of changed files with check boxes, the commit message,
## commit / push / pull / fetch, and the history. It sits next to the project window.

const Texts := preload("git_texts.gd")
const Parse := preload("git_parse.gd")
const Providers := preload("git_providers.gd")
const Secrets := preload("git_secrets.gd")
const DiffWindow := preload("git_diff_window.gd")
const GitRunner := preload("git_runner.gd")

var service: RefCounted

var _root_box: VBoxContainer
var _no_repo_box: VBoxContainer
var _no_repo_label: Label
var _init_button: Button
var _repo_box: VBoxContainer
var _branch_button: Button
var _sync_label: Label
var _host_button: MenuButton
var _more_button: MenuButton
var _tabs: TabContainer
var _filter: LineEdit
var _changes: Tree
var _select_all: CheckBox
var _message: TextEdit
var _amend := false
var _commit_button: Button
var _commit_push_button: Button
var _pull_button: Button
var _push_button: Button
var _fetch_button: Button
var _status: Label
var _details_button: Button
var _cancel_button: Button
var _banner: HBoxContainer
var _banner_label: Label
var _overlap_label: Label
var _history: Tree
var _history_files: Tree
var _history_path := ""
var _history_loaded_sha := ""

var _unchecked: Dictionary = {}
var _details_text := ""
var _dialog_host: Control = self
var _diff_window: AcceptDialog


func setup(p_service: RefCounted) -> void:
	service = p_service
	title = "Git"
	default_slot = EditorDock.DOCK_SLOT_RIGHT_BL
	dock_icon = _icon("VcsBranches")
	_build()
	service.state_changed.connect(_on_state)
	service.busy_changed.connect(_on_busy)
	service.notice.connect(_on_notice)
	_on_state(service.state)


func _icon(icon_name: String) -> Texture2D:
	return EditorInterface.get_editor_theme().get_icon(icon_name, "EditorIcons")


func _build() -> void:
	var scroll := ScrollContainer.new()
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	add_child(scroll)
	_root_box = VBoxContainer.new()
	_root_box.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_root_box.size_flags_vertical = Control.SIZE_EXPAND_FILL
	scroll.add_child(_root_box)

	# --- No repository yet.
	_no_repo_box = VBoxContainer.new()
	_no_repo_box.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_root_box.add_child(_no_repo_box)
	_no_repo_label = Label.new()
	_no_repo_label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_no_repo_box.add_child(_no_repo_label)
	_init_button = Button.new()
	_init_button.text = Texts.t("Start Git for this project...")
	_init_button.pressed.connect(show_init_dialog)
	_no_repo_box.add_child(_init_button)

	# --- Repository.
	_repo_box = VBoxContainer.new()
	_repo_box.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_root_box.add_child(_repo_box)

	var top := HBoxContainer.new()
	_repo_box.add_child(top)
	_branch_button = Button.new()
	_branch_button.icon = _icon("VcsBranches")
	_branch_button.flat = true
	_branch_button.tooltip_text = Texts.t("Branches: switch, create, merge, delete")
	_branch_button.pressed.connect(show_branches_dialog)
	top.add_child(_branch_button)
	_sync_label = Label.new()
	_sync_label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	top.add_child(_sync_label)
	_host_button = MenuButton.new()
	_host_button.flat = true
	_host_button.icon = _icon("ExternalLink")
	_host_button.tooltip_text = Texts.t("Open on the Git host")
	_host_button.about_to_popup.connect(_fill_host_menu)
	_host_button.get_popup().id_pressed.connect(_on_host_menu)
	top.add_child(_host_button)
	_more_button = MenuButton.new()
	_more_button.flat = true
	_more_button.icon = _icon("GuiTabMenuHl")
	_more_button.about_to_popup.connect(_fill_more_menu)
	_more_button.get_popup().id_pressed.connect(_on_more_menu)
	top.add_child(_more_button)

	_banner = HBoxContainer.new()
	_banner.visible = false
	_repo_box.add_child(_banner)
	_banner_label = Label.new()
	_banner_label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_banner_label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_banner_label.add_theme_color_override("font_color", Color(1.0, 0.7, 0.4))
	_banner.add_child(_banner_label)
	var finish := Button.new()
	finish.text = Texts.t("Continue")
	finish.pressed.connect(func(): service.do(Texts.t("Continuing"), func(): return service.repo.continue_operation()))
	_banner.add_child(finish)
	var abort := Button.new()
	abort.text = Texts.t("Abort")
	abort.pressed.connect(_confirm_abort)
	_banner.add_child(abort)

	_overlap_label = Label.new()
	_overlap_label.visible = false
	_overlap_label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_overlap_label.add_theme_color_override("font_color", Color(1.0, 0.6, 0.35))
	_repo_box.add_child(_overlap_label)

	_tabs = TabContainer.new()
	_tabs.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_tabs.tab_changed.connect(_on_tab_changed)
	_repo_box.add_child(_tabs)

	# Tab 1: changes.
	var changes_box := VBoxContainer.new()
	changes_box.name = Texts.t("Changes")
	_tabs.add_child(changes_box)
	var filter_row := HBoxContainer.new()
	changes_box.add_child(filter_row)
	_select_all = CheckBox.new()
	_select_all.button_pressed = true
	_select_all.tooltip_text = Texts.t("Select or deselect all files")
	_select_all.toggled.connect(_on_select_all)
	filter_row.add_child(_select_all)
	_filter = LineEdit.new()
	_filter.placeholder_text = Texts.t("Filter")
	_filter.clear_button_enabled = true
	_filter.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_filter.text_changed.connect(func(_t): _rebuild_changes())
	filter_row.add_child(_filter)

	_changes = Tree.new()
	_changes.custom_minimum_size = Vector2(0, 150)
	_changes.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_changes.columns = 2
	_changes.column_titles_visible = false
	_changes.hide_root = true
	_changes.select_mode = Tree.SELECT_MULTI
	_changes.set_column_expand(1, false)
	_changes.set_column_custom_minimum_width(1, 80)
	_changes.item_edited.connect(_on_change_toggled)
	_changes.item_activated.connect(func(): show_diff_of_selected())
	_changes.item_mouse_selected.connect(_on_changes_mouse_selected)
	changes_box.add_child(_changes)

	_message = TextEdit.new()
	_message.custom_minimum_size = Vector2(0, 70)
	_message.placeholder_text = Texts.t("Commit message (what did you change and why?)")
	_message.wrap_mode = TextEdit.LINE_WRAPPING_BOUNDARY
	_message.text_changed.connect(_update_buttons)
	changes_box.add_child(_message)

	var button_row := HFlowContainer.new()
	changes_box.add_child(button_row)
	_commit_button = Button.new()
	_commit_button.text = Texts.t("Commit")
	_commit_button.pressed.connect(func(): _start_commit(false))
	button_row.add_child(_commit_button)
	_commit_push_button = Button.new()
	_commit_push_button.text = Texts.t("Commit and Push")
	_commit_push_button.pressed.connect(func(): _start_commit(true))
	button_row.add_child(_commit_push_button)

	var sync_row := HFlowContainer.new()
	changes_box.add_child(sync_row)
	_fetch_button = Button.new()
	_fetch_button.text = Texts.t("Fetch")
	_fetch_button.tooltip_text = Texts.t("Look for new commits on the server without changing your files")
	_fetch_button.pressed.connect(_fetch)
	sync_row.add_child(_fetch_button)
	_pull_button = Button.new()
	_pull_button.text = Texts.t("Pull")
	_pull_button.pressed.connect(func(): _pull("ff"))
	sync_row.add_child(_pull_button)
	_push_button = Button.new()
	_push_button.text = Texts.t("Push")
	_push_button.pressed.connect(func(): _push())
	sync_row.add_child(_push_button)

	# Tab 2: history.
	var history_box := VBoxContainer.new()
	history_box.name = Texts.t("History")
	_tabs.add_child(history_box)
	_history = Tree.new()
	_history.custom_minimum_size = Vector2(0, 120)
	_history.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_history.columns = 3
	_history.column_titles_visible = true
	_history.set_column_title(0, Texts.t("Message"))
	_history.set_column_title(1, Texts.t("Author"))
	_history.set_column_title(2, Texts.t("Date"))
	_history.set_column_expand(0, true)
	_history.set_column_expand(1, false)
	_history.set_column_expand(2, false)
	_history.set_column_custom_minimum_width(1, 90)
	_history.set_column_custom_minimum_width(2, 80)
	_history.hide_root = true
	_history.item_selected.connect(_on_commit_selected)
	_history.item_mouse_selected.connect(_on_history_mouse_selected)
	history_box.add_child(_history)
	_history_files = Tree.new()
	_history_files.custom_minimum_size = Vector2(0, 80)
	_history_files.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_history_files.hide_root = true
	_history_files.columns = 2
	_history_files.set_column_expand(1, false)
	_history_files.set_column_custom_minimum_width(1, 40)
	_history_files.item_activated.connect(_show_commit_file_diff)
	history_box.add_child(_history_files)

	# Status line.
	var status_row := HBoxContainer.new()
	_root_box.add_child(status_row)
	_status = Label.new()
	_status.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_status.clip_text = true
	_status.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	status_row.add_child(_status)
	_details_button = Button.new()
	_details_button.text = Texts.t("Details")
	_details_button.flat = true
	_details_button.visible = false
	_details_button.pressed.connect(_show_details)
	status_row.add_child(_details_button)
	_cancel_button = Button.new()
	_cancel_button.text = Texts.t("Cancel")
	_cancel_button.visible = false
	_cancel_button.pressed.connect(func(): GitRunner.cancel_all())
	status_row.add_child(_cancel_button)

	_diff_window = DiffWindow.new()
	add_child(_diff_window)


# ------------------------------------------------------------------ state

func _on_state(state: Dictionary) -> void:
	var is_repo: bool = state.get("is_repo", false)
	_repo_box.visible = is_repo
	_no_repo_box.visible = not is_repo
	if not is_repo:
		if state.get("git_missing", false):
			_no_repo_label.text = Texts.t("Git is not installed (or not found). Install git from git-scm.com, or set its path in the editor setting git_support/executable.")
			_init_button.visible = false
		elif state.is_empty():
			_no_repo_label.text = Texts.t("Looking for a Git repository...")
			_init_button.visible = false
		else:
			_no_repo_label.text = Texts.t("This project is not under version control yet. With Git you see which files changed, go back to older versions, and can share the project through GitHub, GitLab, GitGud, Codeberg and other hosts.")
			_init_button.visible = true
		_update_buttons()
		return
	if not state.get("ok", true):
		_set_status(String(state.get("err", "")), "error")
		return
	var branch: Dictionary = state["branch"]
	var branch_name: String = branch["head"]
	_branch_button.text = Texts.t("(detached)") if branch_name == "(detached)" else branch_name
	var sync := ""
	if branch["upstream"] != "":
		if branch["ahead"] > 0:
			sync += "↑%d " % branch["ahead"]
		if branch["behind"] > 0:
			sync += "↓%d" % branch["behind"]
		if sync.is_empty():
			sync = "✓ " + Texts.t("up to date")
	else:
		sync = Texts.t("not on a server yet")
	_sync_label.text = sync
	_host_button.visible = true
	var merge_state: String = state.get("merge_state", "")
	_banner.visible = not merge_state.is_empty()
	if not merge_state.is_empty():
		_banner_label.text = Texts.t("A %s is in progress. Resolve the files marked '!', commit them, then continue - or abort.") % merge_state
	var overlap: PackedStringArray = state.get("overlap", PackedStringArray())
	_overlap_label.visible = not overlap.is_empty()
	if not overlap.is_empty():
		var names: PackedStringArray = []
		for path in overlap.slice(0, 4):
			names.append(path.get_file())
		_overlap_label.text = Texts.t("Somebody else changed files you changed too: %s. Pull before you go on, or the two versions have to be merged.") % (", ".join(names) + ("..." if overlap.size() > 4 else ""))
	_rebuild_changes()
	_update_buttons()


func _on_busy(busy: bool, label: String) -> void:
	_cancel_button.visible = busy
	if busy:
		_set_status(Texts.t(label) + "...", "info")
	elif _status.text.ends_with("..."):
		_set_status("", "info")
	_update_buttons()


func _on_notice(text: String, kind: String, details: String) -> void:
	_set_status(text, kind)
	_details_text = details
	_details_button.visible = not details.is_empty()


func _set_status(text: String, kind: String) -> void:
	_status.text = text.replace("\n", " ")
	_status.tooltip_text = text
	match kind:
		"error": _status.add_theme_color_override("font_color", Color(1.0, 0.5, 0.45))
		"good": _status.add_theme_color_override("font_color", Color(0.55, 0.85, 0.55))
		_: _status.remove_theme_color_override("font_color")


func _show_details() -> void:
	var dialog := AcceptDialog.new()
	dialog.title = "Git"
	var text := TextEdit.new()
	text.editable = false
	text.text = _details_text
	text.custom_minimum_size = Vector2(700, 300)
	dialog.add_child(text)
	dialog.confirmed.connect(dialog.queue_free)
	dialog.canceled.connect(dialog.queue_free)
	add_child(dialog)
	dialog.popup_centered()


func _update_buttons() -> void:
	var busy: bool = service.busy
	var state: Dictionary = service.state
	var is_repo: bool = state.get("is_repo", false)
	var has_checked := false
	var has_conflict_checked := false
	for group in state.get("groups", []):
		if not _unchecked.has(group["path"]):
			has_checked = true
			if group["kind"] == "conflict":
				has_conflict_checked = true
	var has_message := not _message.text.strip_edges().is_empty()
	var can_commit := is_repo and not busy and has_message and (has_checked or _amend) and not has_conflict_checked
	_commit_button.disabled = not can_commit
	_commit_push_button.disabled = not can_commit
	var has_remote: bool = not state.get("remotes", {}).is_empty()
	var branch: Dictionary = state.get("branch", {})
	_fetch_button.disabled = busy or not has_remote
	_pull_button.disabled = busy or not has_remote or String(branch.get("upstream", "")).is_empty()
	_push_button.disabled = busy or not state.get("has_commits", false)
	_init_button.disabled = busy


# ------------------------------------------------------------------ changes list

func _rebuild_changes() -> void:
	var top_item := _changes.get_item_at_position(Vector2(8, 8))
	var top_path: String = ""
	if top_item != null and top_item.get_metadata(0) is Dictionary:
		top_path = top_item.get_metadata(0)["path"]
	_changes.clear()
	var root := _changes.create_item()
	var filter := _filter.text.strip_edges().to_lower()
	var groups: Array = service.state.get("groups", [])
	var shown := 0
	var checked_count := 0
	var selected_paths := {}
	for group in groups:
		var path: String = group["path"]
		if not filter.is_empty() and not path.to_lower().contains(filter):
			continue
		shown += 1
		var item := _changes.create_item(root)
		item.set_cell_mode(0, TreeItem.CELL_MODE_CHECK)
		item.set_editable(0, true)
		item.set_text(0, path.get_file())
		if path.contains("/"):
			item.set_suffix(0, "  " + path.get_base_dir())
		item.set_tooltip_text(0, path)
		var checked := not _unchecked.has(path)
		item.set_checked(0, checked)
		if checked:
			checked_count += 1
		item.set_text(1, Texts.t(Parse.kind_label(group["kind"])))
		item.set_custom_color(1, Parse.KIND_COLORS[group["kind"]])
		item.set_custom_color(0, Parse.KIND_COLORS[group["kind"]].lerp(Color(1, 1, 1), 0.55))
		item.set_metadata(0, group)
		item.set_selectable(1, true)
	_select_all.set_pressed_no_signal(shown > 0 and checked_count == shown)
	if not top_path.is_empty():
		for item in root.get_children():
			if item.get_metadata(0) is Dictionary and item.get_metadata(0)["path"] == top_path:
				_changes.scroll_to_item(item, true)
				break
	if shown == 0:
		var empty := _changes.create_item(root)
		empty.set_text(0, Texts.t("No changes. Everything is committed.") if filter.is_empty() else Texts.t("No file matches the filter."))
		empty.set_selectable(0, false)
		empty.set_selectable(1, false)


func _on_change_toggled() -> void:
	var item := _changes.get_edited()
	if item == null:
		return
	var group: Dictionary = item.get_metadata(0)
	if item.is_checked(0):
		_unchecked.erase(group["path"])
	else:
		_unchecked[group["path"]] = true
	_update_buttons()


func _on_select_all(pressed: bool) -> void:
	for group in service.state.get("groups", []):
		if pressed:
			_unchecked.erase(group["path"])
		else:
			_unchecked[group["path"]] = true
	_rebuild_changes()
	_update_buttons()


## Only these resources (paths relative to the repository) are checked for the next commit.
func check_only(group_paths: PackedStringArray) -> void:
	_unchecked.clear()
	for group in service.state.get("groups", []):
		if not group_paths.has(group["path"]):
			_unchecked[group["path"]] = true
	_filter.text = ""
	_rebuild_changes()
	_update_buttons()
	_tabs.current_tab = 0
	make_visible()
	_message.grab_focus()


func _selected_groups() -> Array:
	var result: Array = []
	var item := _changes.get_next_selected(null)
	while item:
		var meta: Variant = item.get_metadata(0)
		if meta is Dictionary:
			result.append(meta)
		item = _changes.get_next_selected(item)
	return result


func _on_changes_mouse_selected(_position: Vector2, mouse_button: int) -> void:
	if mouse_button != MOUSE_BUTTON_RIGHT:
		return
	var groups := _selected_groups()
	if groups.is_empty():
		return
	var menu := PopupMenu.new()
	menu.add_item(Texts.t("Show changes"), 0)
	menu.add_item(Texts.t("Show in project window"), 1)
	menu.add_separator()
	var has_conflict := groups.any(func(g): return g["kind"] == "conflict")
	if has_conflict:
		menu.add_item(Texts.t("Resolve: keep my version"), 4)
		menu.add_item(Texts.t("Resolve: take the other version"), 5)
		menu.add_item(Texts.t("Mark as resolved"), 6)
		menu.add_separator()
	menu.add_item(Texts.t("Revert changes..."), 2)
	menu.add_item(Texts.t("Add to .gitignore"), 3)
	menu.id_pressed.connect(func(id):
		match id:
			0: show_diff_of_selected()
			1: _show_in_project(groups)
			2: revert_groups(groups)
			3: ignore_groups(groups)
			4: _resolve(groups, "ours")
			5: _resolve(groups, "theirs")
			6: _resolve(groups, "")
		menu.queue_free()
	)
	menu.popup_hide.connect(menu.queue_free)
	add_child(menu)
	menu.popup(Rect2i(Vector2i(DisplayServer.mouse_get_position()), Vector2i.ZERO))


func _show_in_project(groups: Array) -> void:
	var res_path := Parse.to_res_path(groups[0]["path"], service.state.get("prefix", ""))
	if not res_path.is_empty():
		EditorInterface.get_file_system_dock().navigate_to_path(res_path)


func _resolve(groups: Array, side: String) -> void:
	var paths := PackedStringArray()
	for group in groups:
		paths.append_array(group["paths"])
	if side.is_empty():
		service.do(Texts.t("Marking resolved"), func(): return service.repo.mark_resolved(paths))
	else:
		service.do(Texts.t("Resolving"), func(): return service.repo.resolve(paths, side))


# ------------------------------------------------------------------ diff

func show_diff_of_selected() -> void:
	var groups := _selected_groups()
	if groups.is_empty():
		return
	show_diff(groups[0])


func show_diff(group: Dictionary) -> void:
	var entry: Dictionary = group["entries"][0]
	for candidate in group["entries"]:
		# The resource itself, not its .import or .uid file.
		if candidate["path"] == group["path"]:
			entry = candidate
	var path: String = group["path"]
	if DiffWindow.is_image(path):
		service.run_job("Reading the file", func():
			var before: PackedByteArray = service.repo.blob("HEAD", entry["orig"] if entry["orig"] != "" else path)
			var after := FileAccess.get_file_as_bytes(service.repo.root.path_join(path))
			return [before, after],
			func(result):
				_diff_window.show_images("Git: " + path, path, result[0], result[1])
				_diff_window.popup_centered()
		)
		return
	service.run_job("Reading the differences", func(): return service.repo.file_diff(entry), func(text):
		_diff_window.show_text("Git: " + path, text)
		_diff_window.popup_centered()
	)


# ------------------------------------------------------------------ commit

func _start_commit(push_after: bool) -> void:
	var message := _message.text.strip_edges()
	if message.is_empty():
		return
	var identity: Dictionary = service.repo.identity()
	if identity["name"].is_empty() or identity["email"].is_empty():
		_ask_identity(func(): _start_commit(push_after))
		return
	var selected := PackedStringArray()
	var unselected := PackedStringArray()
	var absolute_selected := PackedStringArray()
	for group in service.state.get("groups", []):
		if _unchecked.has(group["path"]):
			for entry in group["entries"]:
				if entry["staged"]:
					unselected.append(entry["path"])
					if entry["orig"] != "":
						unselected.append(entry["orig"])
		else:
			selected.append_array(group["paths"])
			for entry in group["entries"]:
				if entry["kind"] != "deleted":
					absolute_selected.append(service.repo.root.path_join(entry["path"]))
	var amend := _amend
	service.run_job("Checking the files", func(): return Secrets.new().scan(absolute_selected), func(findings: Array):
		if findings.is_empty():
			_confirm_amend_then_commit(selected, unselected, message, amend, push_after)
		else:
			_warn_secrets(findings, selected, unselected, message, amend, push_after)
	)


func _warn_secrets(findings: Array, selected: PackedStringArray, unselected: PackedStringArray, message: String, amend: bool, push_after: bool) -> void:
	var dialog := ConfirmationDialog.new()
	dialog.title = Texts.t("These files may contain secrets")
	var text := Texts.t("Passwords, keys and tokens must not go into a repository: everyone who can read it, and every copy of it, keeps them for good, even after you delete them later.") + "\n\n"
	for finding in findings:
		text += "• %s: %s\n" % [String(finding["path"]).replace(service.repo.root + "/", ""), Texts.t(finding["reason"])]
	dialog.dialog_text = text
	dialog.ok_button_text = Texts.t("Commit anyway")
	dialog.get_cancel_button().text = Texts.t("Cancel")
	dialog.add_button(Texts.t("Leave these files out"), true, "leave_out")
	dialog.confirmed.connect(func():
		_confirm_amend_then_commit(selected, unselected, message, amend, push_after)
		dialog.queue_free()
	)
	dialog.canceled.connect(dialog.queue_free)
	dialog.custom_action.connect(func(_action):
		var skip := {}
		for finding in findings:
			skip[String(finding["path"]).replace(service.repo.root + "/", "")] = true
		for group in service.state.get("groups", []):
			if skip.has(group["path"]):
				_unchecked[group["path"]] = true
		_rebuild_changes()
		_update_buttons()
		dialog.queue_free()
	)
	add_child(dialog)
	dialog.popup_centered(Vector2i(560, 0))


func _confirm_amend_then_commit(selected: PackedStringArray, unselected: PackedStringArray, message: String, amend: bool, push_after: bool) -> void:
	var branch: Dictionary = service.state.get("branch", {})
	if amend and branch.get("upstream", "") != "" and branch.get("ahead", 0) == 0:
		var dialog := ConfirmationDialog.new()
		dialog.title = Texts.t("Change a pushed commit?")
		dialog.dialog_text = Texts.t("The last commit is already on the server. Changing it makes your history different from the server's, and pushing it later needs a force push that can remove other people's work. Change it anyway?")
		dialog.confirmed.connect(func():
			_run_commit(selected, unselected, message, amend, push_after)
			dialog.queue_free()
		)
		dialog.canceled.connect(dialog.queue_free)
		add_child(dialog)
		dialog.popup_centered(Vector2i(520, 0))
		return
	_run_commit(selected, unselected, message, amend, push_after)


func _run_commit(selected: PackedStringArray, unselected: PackedStringArray, message: String, amend: bool, push_after: bool) -> void:
	service.do(Texts.t("Committing"), func(): return service.repo.commit(selected, unselected, message, amend), Texts.t("Committed."), func(result):
		if result["ok"]:
			_message.text = ""
			_set_amend(false)
			_unchecked.clear()
			if push_after:
				_push()
		_update_buttons()
	)


func _ask_identity(then: Callable) -> void:
	var dialog := ConfirmationDialog.new()
	dialog.title = Texts.t("Who are you?")
	var box := VBoxContainer.new()
	var info := Label.new()
	info.text = Texts.t("Git writes your name and e-mail into every commit. Other people see them when you share the project.")
	info.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	info.custom_minimum_size = Vector2(420, 0)
	box.add_child(info)
	var name_edit := LineEdit.new()
	name_edit.placeholder_text = Texts.t("Name")
	box.add_child(name_edit)
	var email_edit := LineEdit.new()
	email_edit.placeholder_text = Texts.t("E-mail (hosts such as GitHub offer a private one)")
	box.add_child(email_edit)
	var everywhere := CheckBox.new()
	everywhere.text = Texts.t("Use for all my projects")
	everywhere.button_pressed = true
	box.add_child(everywhere)
	dialog.add_child(box)
	dialog.confirmed.connect(func():
		if name_edit.text.strip_edges().is_empty() or email_edit.text.strip_edges().is_empty():
			return
		service.repo.set_identity(name_edit.text.strip_edges(), email_edit.text.strip_edges(), everywhere.button_pressed)
		then.call()
		dialog.queue_free()
	)
	dialog.canceled.connect(dialog.queue_free)
	add_child(dialog)
	dialog.popup_centered()


# ------------------------------------------------------------------ push, pull, fetch

func _fetch() -> void:
	service.do(Texts.t("Fetching"), func(): return service.repo.fetch(), Texts.t("Fetched."), func(_r):
		if not service.locks.is_empty():
			service.refresh_locks()
	)


## Locks (or unlocks) files with Git LFS so that nobody else changes them meanwhile.
func lock_paths(res_paths: PackedStringArray, lock: bool) -> void:
	var repo_paths := PackedStringArray()
	for path in res_paths:
		repo_paths.append(String(service.state.get("prefix", "")) + path.trim_prefix("res://"))
	var label := Texts.t("Locking") if lock else Texts.t("Unlocking")
	service.do(label, func(): return service.repo.lfs_lock(repo_paths) if lock else service.repo.lfs_unlock(repo_paths), Texts.t("Done."), func(_r): service.refresh_locks())


func _pull(mode: String) -> void:
	var branch: Dictionary = service.state.get("branch", {})
	if mode == "ff" and branch.get("ahead", 0) > 0 and branch.get("behind", 0) > 0:
		_ask_pull_mode()
		return
	service.do(Texts.t("Pulling"), func(): return service.repo.pull(mode), Texts.t("Pulled."), func(result):
		if not result["ok"] and mode == "ff" and String(result["err"]).to_lower().contains("fast-forward"):
			_ask_pull_mode()
	)


func _ask_pull_mode() -> void:
	var dialog := ConfirmationDialog.new()
	dialog.title = Texts.t("Both sides have new commits")
	dialog.dialog_text = Texts.t("You and the server both made commits. Merge joins the two lines with a merge commit (safe, the usual choice). Rebase puts your commits on top of the server's (cleaner history, but it rewrites your commits).")
	dialog.ok_button_text = Texts.t("Merge")
	dialog.get_cancel_button().text = Texts.t("Cancel")
	dialog.add_button(Texts.t("Rebase"), true, "rebase")
	dialog.confirmed.connect(func():
		_pull("merge")
		dialog.queue_free()
	)
	dialog.custom_action.connect(func(_a):
		_pull("rebase")
		dialog.queue_free()
	)
	dialog.canceled.connect(dialog.queue_free)
	add_child(dialog)
	dialog.popup_centered(Vector2i(520, 0))


func _push(force: bool = false) -> void:
	var state: Dictionary = service.state
	var remotes: Dictionary = state.get("remotes", {})
	if remotes.is_empty():
		show_connect_dialog()
		return
	var branch: Dictionary = state["branch"]
	if not force and branch.get("behind", 0) > 0:
		_set_status(Texts.t("The server has newer commits. Pull first, then push again."), "error")
		return
	var remote_name := ""
	var branch_name := ""
	if String(branch.get("upstream", "")).is_empty():
		remote_name = "origin" if remotes.has("origin") else String(remotes.keys()[0])
		branch_name = branch["head"]
	service.do(Texts.t("Pushing"), func(): return service.repo.push(remote_name, branch_name, force), Texts.t("Pushed."))


func _confirm_force_push() -> void:
	var dialog := ConfirmationDialog.new()
	dialog.title = Texts.t("Force push?")
	dialog.dialog_text = Texts.t("A force push replaces the branch on the server with yours. Commits that only exist on the server are removed from it, and other people's work can be lost. It stops if somebody pushed after your last fetch. Continue?")
	dialog.ok_button_text = Texts.t("Force push")
	dialog.confirmed.connect(func():
		_push(true)
		dialog.queue_free()
	)
	dialog.canceled.connect(dialog.queue_free)
	add_child(dialog)
	dialog.popup_centered(Vector2i(520, 0))


# ------------------------------------------------------------------ revert, ignore, abort

func revert_groups(groups: Array) -> void:
	var tracked := PackedStringArray()
	var untracked := PackedStringArray()
	var names := ""
	for group in groups:
		names += "• " + group["path"] + "\n"
		for entry in group["entries"]:
			if entry.get("untracked", false):
				untracked.append(entry["path"])
			else:
				tracked.append(entry["path"])
				if entry["orig"] != "":
					tracked.append(entry["orig"])
	var dialog := ConfirmationDialog.new()
	dialog.title = Texts.t("Revert changes?")
	dialog.dialog_text = Texts.t("These files go back to the last commit. Your changes in them are gone and cannot be brought back. New files are moved to the trash.") + "\n\n" + names
	dialog.ok_button_text = Texts.t("Revert")
	dialog.confirmed.connect(func():
		service.do(Texts.t("Reverting"), func(): return service.repo.discard(tracked, untracked), Texts.t("Reverted."), func(_r):
			EditorInterface.get_resource_filesystem().scan()
		)
		dialog.queue_free()
	)
	dialog.canceled.connect(dialog.queue_free)
	add_child(dialog)
	dialog.popup_centered(Vector2i(520, 0))


func ignore_groups(groups: Array) -> void:
	var paths := PackedStringArray()
	for group in groups:
		# A resource and its .import / .uid files are ignored together.
		paths.append_array(group["paths"] if group.has("paths") else PackedStringArray([group["path"]]))
	service.do(Texts.t("Updating .gitignore"), func():
		var result := {"ok": true, "out": "", "err": ""}
		for path in paths:
			result = service.repo.ignore(path)
			if not result["ok"]:
				break
		return result,
		Texts.t("Added to .gitignore."))


func _confirm_abort() -> void:
	var dialog := ConfirmationDialog.new()
	dialog.title = Texts.t("Abort?")
	dialog.dialog_text = Texts.t("Everything done so far in this merge or rebase is dropped and your files go back to how they were before it started.")
	dialog.ok_button_text = Texts.t("Abort")
	dialog.confirmed.connect(func():
		service.do(Texts.t("Aborting"), func(): return service.repo.abort_operation())
		dialog.queue_free()
	)
	dialog.canceled.connect(dialog.queue_free)
	add_child(dialog)
	dialog.popup_centered(Vector2i(520, 0))


# ------------------------------------------------------------------ menus

func _fill_more_menu() -> void:
	var popup := _more_button.get_popup()
	popup.clear()
	popup.add_item(Texts.t("Refresh"), 0)
	popup.add_separator()
	popup.add_check_item(Texts.t("Change the last commit instead of making a new one"), 6)
	popup.set_item_checked(popup.get_item_index(6), _amend)
	popup.set_item_tooltip(popup.get_item_index(6), Texts.t("Puts the checked changes into the last commit and lets you change its message. Do this only for a commit that is not pushed yet."))
	popup.add_separator()
	popup.add_item(Texts.t("Pull and merge"), 1)
	popup.add_item(Texts.t("Pull and rebase"), 2)
	popup.add_item(Texts.t("Force push (asks first)..."), 3)
	popup.add_separator()
	popup.add_item(Texts.t("Connect to a Git host..."), 4)
	popup.add_item(Texts.t("Branches..."), 5)
	popup.add_separator()
	popup.add_item(Texts.t("Show file locks (Git LFS)"), 7)


func _on_more_menu(id: int) -> void:
	match id:
		0: service.refresh()
		1: _pull("merge")
		2: _pull("rebase")
		3: _confirm_force_push()
		4: show_connect_dialog()
		5: show_branches_dialog()
		6: _set_amend(not _amend)
		7: service.refresh_locks()


func _set_amend(value: bool) -> void:
	_amend = value
	_commit_button.text = Texts.t("Amend last commit") if _amend else Texts.t("Commit")
	_update_buttons()


func _fill_host_menu() -> void:
	var popup := _host_button.get_popup()
	popup.clear()
	var info: Dictionary = service.remote_info()
	if info.is_empty():
		popup.add_item(Texts.t("Connect to a Git host..."), 0)
		return
	var kind_name := Providers.kind_name(info["kind"])
	popup.add_item(Texts.t("Open the repository on %s") % kind_name, 1)
	popup.add_item(Texts.t("Open this branch on %s") % kind_name, 2)
	if not Providers.new_pull_request_url(info, "x").is_empty():
		popup.add_item(Texts.t("New pull request / merge request for this branch"), 3)
	popup.add_separator()
	popup.add_item(Texts.t("Connect to a Git host..."), 0)


func _on_host_menu(id: int) -> void:
	var info: Dictionary = service.remote_info()
	var branch_name: String = service.state.get("branch", {}).get("head", "")
	match id:
		0: show_connect_dialog()
		1: OS.shell_open(info["web_url"])
		2: OS.shell_open(Providers.branch_url(info, branch_name))
		3: OS.shell_open(Providers.new_pull_request_url(info, branch_name))


# ------------------------------------------------------------------ dialogs: init, connect, branches

func show_init_dialog() -> void:
	var dialog := ConfirmationDialog.new()
	dialog.title = Texts.t("Start Git for this project")
	var box := VBoxContainer.new()
	var info := Label.new()
	info.text = Texts.t("This makes the project folder a Git repository and adds a .gitignore for Godot (the .godot folder stays out) and a .gitattributes. Nothing is uploaded anywhere. Afterwards you pick the files for the first commit in the Changes list.")
	info.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	info.custom_minimum_size = Vector2(460, 0)
	box.add_child(info)
	var lfs := CheckBox.new()
	lfs.text = Texts.t("Keep large files (pictures, audio, models) in Git LFS")
	var lfs_ok: bool = service.repo.lfs_available()
	lfs.disabled = not lfs_ok
	lfs.tooltip_text = Texts.t("Git LFS keeps big binary files out of the history so the repository stays small. Every computer that uses the repository needs git-lfs; GitHub, GitLab, GitGud, Codeberg and Bitbucket support it, some have a size limit.")
	if not lfs_ok:
		lfs.text += " " + Texts.t("(git-lfs is not installed)")
	box.add_child(lfs)
	var branch_row := HBoxContainer.new()
	var branch_label := Label.new()
	branch_label.text = Texts.t("First branch:")
	branch_row.add_child(branch_label)
	var branch_edit := LineEdit.new()
	branch_edit.text = "main"
	branch_edit.custom_minimum_size = Vector2(120, 0)
	branch_row.add_child(branch_edit)
	box.add_child(branch_row)
	dialog.add_child(box)
	dialog.confirmed.connect(func():
		var use_lfs := lfs.button_pressed
		var branch_name := branch_edit.text.strip_edges() if not branch_edit.text.strip_edges().is_empty() else "main"
		service.do(Texts.t("Starting Git"), func(): return service.repo.init_repository(use_lfs, branch_name), Texts.t("Git is set up for this project."))
		dialog.queue_free()
	)
	dialog.canceled.connect(dialog.queue_free)
	add_child(dialog)
	dialog.popup_centered()


func show_connect_dialog() -> void:
	var dialog := ConfirmationDialog.new()
	dialog.title = Texts.t("Connect to a Git host")
	var box := VBoxContainer.new()
	var info := Label.new()
	info.text = Texts.t("Git works with GitHub, GitLab, GitGud, Codeberg, Gitea, Bitbucket, SourceHut and your own server. 1) Make an empty repository on the host (the buttons open the page). 2) Paste its address here.")
	info.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	info.custom_minimum_size = Vector2(520, 0)
	box.add_child(info)
	var create_row := HFlowContainer.new()
	for host_name in Providers.CREATE_PAGES:
		var button := Button.new()
		button.text = Texts.t("New on %s") % host_name
		button.pressed.connect(func(): OS.shell_open(Providers.CREATE_PAGES[host_name]))
		create_row.add_child(button)
	box.add_child(create_row)
	var url_edit := LineEdit.new()
	url_edit.placeholder_text = "https://github.com/name/project.git   or   git@host:name/project.git"
	var current: Dictionary = service.state.get("remotes", {})
	if not current.is_empty():
		url_edit.text = current.values()[0]
	box.add_child(url_edit)
	dialog.add_child(box)
	dialog.confirmed.connect(func():
		var url := url_edit.text.strip_edges()
		if url.is_empty():
			return
		var remotes: Dictionary = service.state.get("remotes", {})
		if remotes.is_empty():
			service.do(Texts.t("Connecting"), func(): return service.repo.add_remote(url), Texts.t("Connected. Push to upload your commits."))
		else:
			var remote_name: String = "origin" if remotes.has("origin") else String(remotes.keys()[0])
			service.do(Texts.t("Connecting"), func(): return service.repo.set_remote_url(remote_name, url), Texts.t("Address changed."))
		dialog.queue_free()
	)
	dialog.canceled.connect(dialog.queue_free)
	add_child(dialog)
	dialog.popup_centered()


func show_branches_dialog() -> void:
	service.run_job("Reading the branches", func(): return service.repo.branches(), func(data: Dictionary):
		var dialog := AcceptDialog.new()
		dialog.title = Texts.t("Branches")
		dialog.ok_button_text = Texts.t("Close")
		var box := VBoxContainer.new()
		box.custom_minimum_size = Vector2(460, 360)
		var tree := Tree.new()
		tree.size_flags_vertical = Control.SIZE_EXPAND_FILL
		tree.hide_root = true
		var root := tree.create_item()
		var local_item := tree.create_item(root)
		local_item.set_text(0, Texts.t("On this computer"))
		local_item.set_selectable(0, false)
		for branch in data["local"]:
			var item := tree.create_item(local_item)
			item.set_text(0, ("● " if branch["current"] else "") + branch["name"] + ("   → " + branch["upstream"] if branch["upstream"] != "" else ""))
			item.set_metadata(0, branch)
		var remote_item := tree.create_item(root)
		remote_item.set_text(0, Texts.t("On the server"))
		remote_item.set_selectable(0, false)
		for branch in data["remote"]:
			var item := tree.create_item(remote_item)
			item.set_text(0, branch["name"])
			item.set_metadata(0, {"name": branch["name"], "current": false, "remote": true})
		box.add_child(tree)
		var row := HFlowContainer.new()
		box.add_child(row)
		var switch_button := Button.new()
		switch_button.text = Texts.t("Switch to")
		switch_button.pressed.connect(func():
			var picked := _picked_branch(tree)
			if picked.is_empty() or picked["current"]:
				return
			var target: String = picked["name"]
			if picked.get("remote", false):
				target = target.substr(target.find("/") + 1)
			service.do(Texts.t("Switching branch"), func(): return service.repo.switch_branch(target), Texts.t("Switched."), func(_r): EditorInterface.get_resource_filesystem().scan())
			dialog.queue_free()
		)
		row.add_child(switch_button)
		var new_button := Button.new()
		new_button.text = Texts.t("New branch...")
		new_button.pressed.connect(func():
			dialog.queue_free()
			_ask_new_branch()
		)
		row.add_child(new_button)
		var merge_button := Button.new()
		merge_button.text = Texts.t("Merge into current")
		merge_button.pressed.connect(func():
			var picked := _picked_branch(tree)
			if picked.is_empty() or picked["current"]:
				return
			var other: String = picked["name"]
			service.do(Texts.t("Merging"), func(): return service.repo.merge(other), Texts.t("Merged."), func(_r): EditorInterface.get_resource_filesystem().scan())
			dialog.queue_free()
		)
		row.add_child(merge_button)
		var delete_button := Button.new()
		delete_button.text = Texts.t("Delete...")
		delete_button.pressed.connect(func():
			var picked := _picked_branch(tree)
			if picked.is_empty() or picked["current"] or picked.get("remote", false):
				return
			dialog.queue_free()
			_confirm_delete_branch(picked["name"])
		)
		row.add_child(delete_button)
		dialog.add_child(box)
		dialog.confirmed.connect(dialog.queue_free)
		dialog.canceled.connect(dialog.queue_free)
		add_child(dialog)
		dialog.popup_centered()
	)


func _picked_branch(tree: Tree) -> Dictionary:
	var item := tree.get_selected()
	if item == null or not item.get_metadata(0) is Dictionary:
		return {}
	return item.get_metadata(0)


func _ask_new_branch() -> void:
	var dialog := ConfirmationDialog.new()
	dialog.title = Texts.t("New branch")
	var edit := LineEdit.new()
	edit.placeholder_text = Texts.t("Name, for example feature/new-level")
	edit.custom_minimum_size = Vector2(360, 0)
	dialog.add_child(edit)
	dialog.confirmed.connect(func():
		var branch_name := edit.text.strip_edges().replace(" ", "-")
		if not branch_name.is_empty():
			service.do(Texts.t("Creating branch"), func(): return service.repo.create_branch(branch_name), Texts.t("Branch created and switched to."))
		dialog.queue_free()
	)
	dialog.canceled.connect(dialog.queue_free)
	add_child(dialog)
	dialog.popup_centered()
	edit.grab_focus()


func _confirm_delete_branch(branch_name: String) -> void:
	var dialog := ConfirmationDialog.new()
	dialog.title = Texts.t("Delete branch?")
	dialog.dialog_text = Texts.t("Delete the branch '%s' on this computer? Git refuses if it has commits that are in no other branch, and then asks again before it removes them.") % branch_name
	dialog.ok_button_text = Texts.t("Delete")
	dialog.confirmed.connect(func():
		service.do(Texts.t("Deleting branch"), func(): return service.repo.delete_branch(branch_name, false), Texts.t("Branch deleted."), func(result):
			if not result["ok"] and String(result["err"]).contains("not fully merged"):
				_confirm_force_delete_branch(branch_name)
		)
		dialog.queue_free()
	)
	dialog.canceled.connect(dialog.queue_free)
	add_child(dialog)
	dialog.popup_centered(Vector2i(520, 0))


func _confirm_force_delete_branch(branch_name: String) -> void:
	var dialog := ConfirmationDialog.new()
	dialog.title = Texts.t("Delete unmerged commits?")
	dialog.dialog_text = Texts.t("The branch '%s' has commits that are in no other branch. Deleting it loses them (git can still find them for a while with 'git reflog'). Delete anyway?") % branch_name
	dialog.ok_button_text = Texts.t("Delete anyway")
	dialog.confirmed.connect(func():
		service.do(Texts.t("Deleting branch"), func(): return service.repo.delete_branch(branch_name, true), Texts.t("Branch deleted."))
		dialog.queue_free()
	)
	dialog.canceled.connect(dialog.queue_free)
	add_child(dialog)
	dialog.popup_centered(Vector2i(520, 0))


# ------------------------------------------------------------------ history

func show_history(path: String = "") -> void:
	_history_path = path
	_tabs.current_tab = 1
	make_visible()
	_load_history()


func _on_tab_changed(tab: int) -> void:
	if tab == 1:
		_load_history()


func _load_history() -> void:
	var path := _history_path
	service.run_job("Reading the history", func(): return service.repo.log(path), func(commits: Array):
		_history.clear()
		_history_files.clear()
		var root := _history.create_item()
		for commit in commits:
			var item := _history.create_item(root)
			item.set_text(0, commit["subject"])
			item.set_tooltip_text(0, "%s\n%s" % [commit["short"], commit["refs"]])
			item.set_text(1, commit["author"])
			item.set_text(2, commit["date"])
			item.set_metadata(0, commit)
			if commit["refs"] != "":
				item.set_custom_color(0, Color(0.95, 0.75, 0.28))
	)


func _on_commit_selected() -> void:
	var item := _history.get_selected()
	if item == null:
		return
	var commit: Dictionary = item.get_metadata(0)
	service.run_job("Reading the commit", func(): return service.repo.commit_files(commit["sha"]), func(files: Array):
		_history_files.clear()
		var root := _history_files.create_item()
		for file in files:
			var row := _history_files.create_item(root)
			row.set_text(0, file["path"])
			row.set_text(1, file["status"])
			row.set_metadata(0, {"file": file, "commit": commit})
	)


func _show_commit_file_diff() -> void:
	var item := _history_files.get_selected()
	if item == null:
		return
	var meta: Dictionary = item.get_metadata(0)
	var file: Dictionary = meta["file"]
	var sha: String = meta["commit"]["sha"]
	var path: String = file["path"]
	if DiffWindow.is_image(path):
		service.run_job("Reading the file", func(): return [service.repo.blob(sha + "^", file["orig"] if file["orig"] != "" else path), service.repo.blob(sha, path)], func(result):
			_diff_window.show_images("%s  %s" % [meta["commit"]["short"], path], path, result[0], result[1])
			_diff_window.popup_centered()
		)
		return
	service.run_job("Reading the differences", func(): return service.repo.commit_diff(sha, path), func(text):
		_diff_window.show_text("%s  %s" % [meta["commit"]["short"], path], text)
		_diff_window.popup_centered()
	)


func _on_history_mouse_selected(_position: Vector2, mouse_button: int) -> void:
	if mouse_button != MOUSE_BUTTON_RIGHT:
		return
	var item := _history.get_selected()
	if item == null:
		return
	var commit: Dictionary = item.get_metadata(0)
	var menu := PopupMenu.new()
	menu.add_item(Texts.t("Copy commit id"), 0)
	var info: Dictionary = service.remote_info()
	if not info.is_empty():
		menu.add_item(Texts.t("Open on %s") % Providers.kind_name(info["kind"]), 1)
	menu.id_pressed.connect(func(id):
		match id:
			0: DisplayServer.clipboard_set(commit["sha"])
			1: OS.shell_open(Providers.commit_url(info, commit["sha"]))
		menu.queue_free()
	)
	menu.popup_hide.connect(menu.queue_free)
	add_child(menu)
	menu.popup(Rect2i(Vector2i(DisplayServer.mouse_get_position()), Vector2i.ZERO))
