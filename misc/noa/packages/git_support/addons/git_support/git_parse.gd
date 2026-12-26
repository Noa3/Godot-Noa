@tool
extends RefCounted
## Turns git's text output into data, and the data into marks for the project window.
## Pure functions, no editor and no git program needed: the tests feed them text.

## What the project window shows, strongest first. A folder takes the strongest of its files.
const KIND_ORDER := ["conflict", "overlap", "modified", "deleted", "renamed", "incoming", "new", "locked", "ignored"]

const KIND_COLORS := {
	"conflict": Color(1.0, 0.38, 0.35),
	"overlap": Color(1.0, 0.5, 0.25),
	"incoming": Color(0.5, 0.78, 1.0),
	"locked": Color(0.8, 0.6, 1.0),
	"modified": Color(0.95, 0.75, 0.28),
	"deleted": Color(0.9, 0.5, 0.5),
	"renamed": Color(0.45, 0.72, 1.0),
	"new": Color(0.5, 0.85, 0.5),
	"ignored": Color(0.55, 0.55, 0.55),
}

const KIND_BADGES := {
	"conflict": "!",
	"overlap": "↕",
	"incoming": "↓",
	"locked": "L",
	"modified": "M",
	"deleted": "D",
	"renamed": "R",
	"new": "+",
	"ignored": "",
}


static func unquote(path: String) -> String:
	## git writes unusual file names in quotes with C escapes.
	if not (path.length() >= 2 and path.begins_with("\"") and path.ends_with("\"")):
		return path
	var inner := path.substr(1, path.length() - 2)
	var bytes := PackedByteArray()
	var i := 0
	while i < inner.length():
		var c := inner[i]
		if c == "\\" and i + 1 < inner.length():
			var n := inner[i + 1]
			i += 2
			match n:
				"t": bytes.append(9)
				"n": bytes.append(10)
				"r": bytes.append(13)
				"\"": bytes.append(34)
				"\\": bytes.append(92)
				_:
					if n.is_valid_int():
						bytes.append(_octal(n + inner.substr(i, 2)))
						i += 2
					else:
						bytes.append_array(n.to_utf8_buffer())
			continue
		bytes.append_array(c.to_utf8_buffer())
		i += 1
	return bytes.get_string_from_utf8()


static func _octal(text: String) -> int:
	var value := 0
	for ch in text:
		value = value * 8 + int(ch)
	return value


static func _kind_of_xy(x: String, y: String) -> String:
	if x == "R" or y == "R" or x == "C":
		return "renamed"
	if x == "A" or y == "A":
		return "new"
	if x == "D" or y == "D":
		return "deleted"
	return "modified"


## Reads "git status --porcelain=v2 --branch" (text form, not -z).
## Result: branch {oid, head, upstream, ahead, behind}, entries [{path, orig, x, y, kind, staged, unstaged}].
static func parse_status(text: String) -> Dictionary:
	var branch := {"oid": "", "head": "", "upstream": "", "ahead": 0, "behind": 0}
	var entries: Array = []
	for line in text.split("\n", false):
		if line.begins_with("# branch.oid "):
			branch["oid"] = line.substr(13)
		elif line.begins_with("# branch.head "):
			branch["head"] = line.substr(14)
		elif line.begins_with("# branch.upstream "):
			branch["upstream"] = line.substr(18)
		elif line.begins_with("# branch.ab "):
			var parts := line.substr(12).split(" ")
			if parts.size() == 2:
				branch["ahead"] = absi(int(parts[0]))
				branch["behind"] = absi(int(parts[1]))
		elif line.begins_with("1 "):
			var f := line.split(" ", true, 8)
			if f.size() == 9:
				entries.append(_entry(unquote(f[8]), "", f[1]))
		elif line.begins_with("2 "):
			var f := line.split(" ", true, 9)
			if f.size() == 10:
				var paths := (f[9] as String).split("\t")
				entries.append(_entry(unquote(paths[0]), unquote(paths[1]) if paths.size() > 1 else "", f[1]))
		elif line.begins_with("u "):
			var f := line.split(" ", true, 10)
			if f.size() == 11:
				var entry := _entry(unquote(f[10]), "", f[1])
				entry["kind"] = "conflict"
				entries.append(entry)
		elif line.begins_with("? "):
			entries.append({"path": unquote(line.substr(2)), "orig": "", "x": "?", "y": "?", "kind": "new", "staged": false, "unstaged": true, "untracked": true})
		elif line.begins_with("! "):
			entries.append({"path": unquote(line.substr(2)), "orig": "", "x": "!", "y": "!", "kind": "ignored", "staged": false, "unstaged": false, "untracked": false})
	return {"branch": branch, "entries": entries}


static func _entry(path: String, orig: String, xy: String) -> Dictionary:
	var x := xy[0]
	var y := xy[1]
	return {
		"path": path, "orig": orig, "x": x, "y": y, "kind": _kind_of_xy(x, y),
		"staged": x != ".", "unstaged": y != ".", "untracked": false,
	}


## Godot keeps a ".import" or ".uid" file next to a resource. For git they are separate files, for
## the developer they belong to the resource: this gives the name the developer knows.
static func companion_owner(path: String) -> String:
	if path.ends_with(".import"):
		return path.trim_suffix(".import")
	if path.ends_with(".uid"):
		return path.trim_suffix(".uid")
	return path


static func stronger(a: String, b: String) -> String:
	if a.is_empty():
		return b
	return a if KIND_ORDER.find(a) <= KIND_ORDER.find(b) else b


## Puts the files of a resource together. Result: Array of groups {path, kind, entries, paths},
## sorted by path. "paths" holds every file of the group, also the companions and the old
## name of a renamed file: these are the files a commit of the group has to take.
static func group_entries(entries: Array) -> Array:
	var by_owner := {}
	for entry in entries:
		if entry["kind"] == "ignored":
			continue
		var owner := companion_owner(entry["path"])
		if not by_owner.has(owner):
			by_owner[owner] = {"path": owner, "kind": "", "entries": [], "paths": PackedStringArray()}
		var group: Dictionary = by_owner[owner]
		group["kind"] = stronger(group["kind"], entry["kind"])
		group["entries"].append(entry)
		group["paths"].append(entry["path"])
		if not entry["orig"].is_empty():
			group["paths"].append(entry["orig"])
	for group in by_owner.values():
		# A change that is only in the .import or .uid file (for example the first import of a texture that was
		# committed before) is a change of a file the repository already has.
		var has_main := false
		for entry in group["entries"]:
			if entry["path"] == group["path"] or entry["orig"] == group["path"]:
				has_main = true
		if not has_main and group["kind"] == "new":
			group["kind"] = "modified"
	var groups: Array = by_owner.values()
	groups.sort_custom(func(a, b): return a["path"] < b["path"])
	return groups


static func kind_label(kind: String) -> String:
	match kind:
		"conflict": return "Conflict"
		"modified": return "Changed"
		"deleted": return "Deleted"
		"renamed": return "Renamed"
		"new": return "New"
		"ignored": return "Ignored"
		"overlap": return "Changed here and on the server"
		"incoming": return "Changed on the server"
		"locked": return "Locked"
	return kind


## Maps a path relative to the repository to res://, or "" if it is outside the project.
## prefix is the project folder relative to the repository ("" or "game/").
static func to_res_path(repo_path: String, prefix: String) -> String:
	if not prefix.is_empty():
		if not repo_path.begins_with(prefix):
			return ""
		repo_path = repo_path.substr(prefix.length())
	repo_path = repo_path.trim_suffix("/")
	if repo_path.begins_with(".godot/") or repo_path == ".godot":
		return ""
	return "res://" + repo_path


## The marks for FileSystemDock.set_path_marks: files, and every folder above them with the
## strongest kind and a count. tr_func turns a message into the editor's language.
## extra: optional {"incoming": paths changed on the server, "overlap": paths changed on the server
## and here, "locked": {path: owner}} (paths relative to the repository).
static func build_marks(groups: Array, ignored_paths: PackedStringArray, prefix: String, tr_func: Callable, extra: Dictionary = {}) -> Dictionary:
	var kinds := {} # res path -> kind
	var details := {} # res path -> extra tooltip text
	for group in groups:
		var res_path := to_res_path(group["path"], prefix)
		if not res_path.is_empty():
			kinds[res_path] = group["kind"]
	for path in extra.get("incoming", PackedStringArray()):
		var res_path := to_res_path(companion_owner(path), prefix)
		if not res_path.is_empty():
			kinds[res_path] = stronger(kinds.get(res_path, ""), "incoming")
	for path in extra.get("overlap", PackedStringArray()):
		var res_path := to_res_path(companion_owner(path), prefix)
		if not res_path.is_empty():
			kinds[res_path] = stronger(kinds.get(res_path, ""), "overlap")
	var locks: Dictionary = extra.get("locked", {})
	for path in locks:
		var res_path := to_res_path(path, prefix)
		if not res_path.is_empty():
			kinds[res_path] = stronger(kinds.get(res_path, ""), "locked")
			details[res_path] = tr_func.call("Locked by %s") % locks[path]
	var marks := {}
	var folders := {}
	for res_path in kinds:
		var kind: String = kinds[res_path]
		var tooltip: String = "Git: " + tr_func.call(kind_label(kind))
		if details.has(res_path):
			tooltip += " - " + details[res_path]
		if kind == "overlap":
			tooltip += "\n" + tr_func.call("Pull before you change it further, or the two versions have to be merged.")
		marks[res_path] = {"color": KIND_COLORS[kind], "badge": KIND_BADGES[kind], "tooltip": tooltip}
		var folder: String = res_path.get_base_dir()
		while true:
			var entry: Dictionary = folders.get_or_add(folder, {"kind": "", "count": 0})
			entry["kind"] = stronger(entry["kind"], kind)
			entry["count"] += 1
			if folder == "res://" or folder.is_empty():
				break
			folder = folder.get_base_dir()
	for folder in folders:
		var info: Dictionary = folders[folder]
		var color: Color = KIND_COLORS[info["kind"]]
		marks[folder] = {
			"color": color.lerp(Color(1, 1, 1), 0.15), "badge": "",
			"tooltip": "Git: " + (tr_func.call("%d changed files") % info["count"]),
		}
	for ignored in ignored_paths:
		var res_path := to_res_path(ignored, prefix)
		if res_path.is_empty() or marks.has(res_path):
			continue
		marks[res_path] = {"color": KIND_COLORS["ignored"], "badge": "", "tooltip": "Git: " + tr_func.call("Ignored")}
	return marks


## "git log" with the separators the repo layer asks for: fields split by 0x1f, commits by 0x1e.
static func parse_log(text: String) -> Array:
	var commits: Array = []
	for record in text.split("\u001e", false):
		var f := record.strip_edges(true, false).split("\u001f")
		if f.size() < 5:
			continue
		commits.append({"sha": f[0], "short": f[0].substr(0, 8), "author": f[1], "date": f[2], "subject": f[3], "refs": f[4]})
	return commits


## "git show --name-status" / "git diff --name-status": lines like "M\tpath", "R100\told\tnew".
static func parse_name_status(text: String) -> Array:
	var files: Array = []
	for line in text.split("\n", false):
		var f := line.split("\t")
		if f.size() < 2:
			continue
		files.append({"status": f[0].substr(0, 1), "path": unquote(f[f.size() - 1]), "orig": unquote(f[1]) if f.size() > 2 else ""})
	return files


## "git branch --format" lines as "refname<TAB>HEAD marker<TAB>upstream".
static func parse_branches(text: String) -> Array:
	var branches: Array = []
	for line in text.split("\n", false):
		var f := line.split("\t")
		if f.size() < 2:
			continue
		branches.append({"name": f[0], "current": f[1] == "*", "upstream": f[2] if f.size() > 2 else ""})
	return branches


## "git lfs locks --json": [{"id", "path", "owner": {"name"}, "locked_at"}]. Result: path -> owner.
static func parse_lfs_locks(text: String) -> Dictionary:
	var locks := {}
	var data: Variant = JSON.parse_string(text)
	if data is Array:
		for item in data:
			if item is Dictionary and item.has("path"):
				var owner_info: Variant = item.get("owner", {})
				locks[item["path"]] = owner_info.get("name", "?") if owner_info is Dictionary else "?"
	return locks
