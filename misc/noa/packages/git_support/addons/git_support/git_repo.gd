@tool
extends RefCounted
## The git operations of the package. Every method blocks, so the editor calls them from a worker
## thread (GitService). Each returns a Dictionary with at least ok and, when something went
## wrong, err (git's own message). Nothing here loses work without being told to: the
## methods that can (discard, force push, delete branch, abort) are only ever called after
## the dock has asked the developer.

const GitRunner := preload("git_runner.gd")
const Parse := preload("git_parse.gd")

const IGNORE_TEMPLATE := """# Godot 4+ specific ignores
.godot/
/android/

# Local data of the editor and of tools
*.translation
export_credentials.cfg
# Generated MCP client configs hold the editor bearer token
mcp.json
.mcp.json
*.tmp
*.import~

# GDExtension temporary copies
~*.dll
~*.so
~*.dylib

# Mono / C#
.mono/
data_*/
mono_crash.*.json

# Operating system
.DS_Store
Thumbs.db
"""

const ATTRIBUTES_TEMPLATE := """# Normalize line endings for all files that git considers text files.
* text=auto eol=lf

# Godot's binary resource formats cannot be merged line by line.
*.scn binary
*.res binary
"""

const LFS_EXTENSIONS := ["psd", "kra", "xcf", "blend", "fbx", "glb", "exr", "hdr", "tga", "tif", "tiff", "wav", "flac", "mp3", "ogg",
	"mp4", "webm", "ogv", "mov", "zip", "7z", "png", "jpg", "jpeg", "webp", "dds", "ktx2"]

var runner := GitRunner.new()
var project_dir := ""
var root := ""
var prefix := ""
var git_dir := ""
var is_repo := false
var git_missing := false


func _init(p_project_dir: String = "", p_executable: String = "git") -> void:
	project_dir = p_project_dir
	runner.work_dir = p_project_dir
	runner.executable = p_executable


func _run(args: Array, optional_locks: bool = true) -> Dictionary:
	return runner.run(PackedStringArray(args), optional_locks)


## Chops a long list of paths so that no command line gets too long (Windows allows 32 000 characters).
static func _chunks(paths: PackedStringArray, size: int = 150) -> Array:
	var result: Array = []
	var i := 0
	while i < paths.size():
		result.append(paths.slice(i, i + size))
		i += size
	return result


func _run_paths(args: Array, paths: PackedStringArray) -> Dictionary:
	var last := {"ok": true, "out": "", "err": ""}
	for chunk in _chunks(paths):
		last = _run(args + ["--"] + Array(chunk))
		if not last["ok"]:
			return last
	return last


func detect() -> Dictionary:
	# Asked from the project folder; every other command runs in the repository's top folder, so
	# that the paths git reports (relative to the top) are the paths we hand back.
	runner.work_dir = project_dir
	var result := _run(["rev-parse", "--show-toplevel", "--show-prefix", "--absolute-git-dir"])
	is_repo = false
	git_missing = String(result["err"]).begins_with("Could not start git")
	if result["ok"]:
		var lines: PackedStringArray = String(result["out"]).split("\n")
		if lines.size() >= 3:
			root = lines[0].strip_edges()
			prefix = lines[1].strip_edges()
			git_dir = lines[2].strip_edges()
			is_repo = true
			runner.work_dir = root
	return {"ok": is_repo, "git_missing": git_missing, "err": result["err"]}


func merge_state() -> String:
	if git_dir.is_empty():
		return ""
	if FileAccess.file_exists(git_dir.path_join("MERGE_HEAD")):
		return "merge"
	if DirAccess.dir_exists_absolute(git_dir.path_join("rebase-merge")) or DirAccess.dir_exists_absolute(git_dir.path_join("rebase-apply")):
		return "rebase"
	if FileAccess.file_exists(git_dir.path_join("CHERRY_PICK_HEAD")):
		return "cherry-pick"
	if FileAccess.file_exists(git_dir.path_join("REVERT_HEAD")):
		return "revert"
	return ""


## One look at everything the dock and the marks need.
func read_state(with_ignored: bool = true) -> Dictionary:
	var detected := detect()
	if not detected["ok"]:
		return {"is_repo": false, "git_missing": git_missing, "err": detected["err"]}
	var status := _run(["status", "--porcelain=v2", "--branch", "--untracked-files=all"], false)
	if not status["ok"]:
		return {"is_repo": true, "ok": false, "err": status["err"], "root": root, "prefix": prefix}
	var parsed := Parse.parse_status(status["out"])
	var ignored := PackedStringArray()
	if with_ignored:
		var listed := _run(["ls-files", "--others", "--ignored", "--exclude-standard", "--directory"], false)
		if listed["ok"]:
			for line in String(listed["out"]).split("\n", false):
				ignored.append(Parse.unquote(line))
	var branch: Dictionary = parsed["branch"]
	# Other people's work on files you changed too: only worth the two extra calls when the server is ahead.
	var incoming := PackedStringArray()
	var overlap := PackedStringArray()
	if branch["behind"] > 0 and branch["upstream"] != "":
		var theirs := _run(["diff", "--name-only", "HEAD...@{u}"], false)
		if theirs["ok"]:
			incoming = PackedStringArray(Array(String(theirs["out"]).split("\n", false)).map(Parse.unquote))
		var mine := {}
		for entry in parsed["entries"]:
			if entry["kind"] != "ignored":
				mine[entry["path"]] = true
		if branch["ahead"] > 0:
			var committed := _run(["diff", "--name-only", "@{u}...HEAD"], false)
			if committed["ok"]:
				for line in String(committed["out"]).split("\n", false):
					mine[Parse.unquote(line)] = true
		for path in incoming:
			if mine.has(path) or mine.has(Parse.companion_owner(path)):
				overlap.append(path)
	return {
		"is_repo": true, "ok": true, "root": root, "prefix": prefix, "git_dir": git_dir,
		"branch": branch, "entries": parsed["entries"], "groups": Parse.group_entries(parsed["entries"]),
		"ignored": ignored, "incoming": incoming, "overlap": overlap, "has_commits": branch["oid"] != "(initial)", "merge_state": merge_state(),
		"remotes": remotes(),
	}


func remotes() -> Dictionary:
	var result := _run(["remote", "-v"])
	var remotes := {}
	if result["ok"]:
		for line in String(result["out"]).split("\n", false):
			if line.ends_with("(fetch)"):
				var parts := line.split("\t")
				if parts.size() >= 2:
					remotes[parts[0]] = parts[1].trim_suffix(" (fetch)")
	return remotes


func branches() -> Dictionary:
	var local := _run(["for-each-ref", "--format=%(refname:short)%09%(HEAD)%09%(upstream:short)", "refs/heads"])
	var remote := _run(["for-each-ref", "--format=%(refname:short)%09 %09", "refs/remotes"])
	var remote_list: Array = []
	if remote["ok"]:
		for branch in Parse.parse_branches(remote["out"]):
			if not String(branch["name"]).ends_with("/HEAD"):
				remote_list.append(branch)
	return {"local": Parse.parse_branches(local["out"]) if local["ok"] else [], "remote": remote_list}


func log(path: String = "", max_count: int = 200, ref: String = "") -> Array:
	var args := ["log", "--max-count=%d" % max_count, "--date=short", "--pretty=format:%H%x1f%an%x1f%ad%x1f%s%x1f%D%x1e"]
	if not ref.is_empty():
		args.append(ref)
	if not path.is_empty():
		args.append("--")
		args.append(path)
	var result := _run(args)
	return Parse.parse_log(result["out"]) if result["ok"] else []


func commit_files(sha: String) -> Array:
	var result := _run(["show", "--name-status", "--format=", "-M", "--first-parent", "-m", sha])
	return Parse.parse_name_status(result["out"]) if result["ok"] else []


## Differences of a file against the last commit, as git prints them. A new file has no
## earlier version: it is shown as all added.
func file_diff(entry: Dictionary) -> String:
	var path: String = entry["path"]
	if entry.get("untracked", false):
		var file := FileAccess.open(root.path_join(path), FileAccess.READ)
		if file == null:
			return ""
		var bytes := file.get_buffer(mini(file.get_length(), 400000))
		if bytes.has(0):
			return "Binary file (new)"
		var lines := bytes.get_string_from_utf8().split("\n")
		var text := "new file %s\n@@ -0,0 +1,%d @@\n" % [path, lines.size()]
		for line in lines:
			text += "+" + line + "\n"
		return text
	var args := ["diff", "--no-color", "--no-ext-diff", "-M"]
	args.append("HEAD" if _has_commits() else "--cached")
	var result := _run(args + ["--", path])
	return String(result["out"]) if result["ok"] else String(result["err"])


func commit_diff(sha: String, path: String) -> String:
	var result := _run(["show", "--no-color", "--no-ext-diff", "--format=", "-M", "--first-parent", "-m", sha, "--", path])
	return String(result["out"]) if result["ok"] else String(result["err"])


func _has_commits() -> bool:
	return bool(_run(["rev-parse", "--verify", "-q", "HEAD"])["ok"])


## The bytes of a file as it was in a commit ("HEAD", "abc123^", ...). Empty if it did not exist.
func blob(rev: String, path: String) -> PackedByteArray:
	var result := _run(["show", "%s:%s" % [rev, path]])
	return result["bytes"] if result["ok"] else PackedByteArray()


func identity() -> Dictionary:
	var name_result := _run(["config", "user.name"])
	var email_result := _run(["config", "user.email"])
	return {"name": String(name_result["out"]).strip_edges(), "email": String(email_result["out"]).strip_edges()}


func set_identity(user_name: String, email: String, everywhere: bool) -> Dictionary:
	var scope := "--global" if everywhere else "--local"
	var first := _run(["config", scope, "user.name", user_name])
	if not first["ok"]:
		return first
	return _run(["config", scope, "user.email", email])


## Takes exactly the chosen files into one commit. selected: every path to commit (also the
## companions of a resource). unselected: files that are staged but must stay out of this commit.
func commit(selected: PackedStringArray, unselected: PackedStringArray, message: String, amend: bool = false) -> Dictionary:
	if not selected.is_empty():
		var staged := _run_paths(["add", "-A"], selected)
		if not staged["ok"]:
			return staged
	if not unselected.is_empty():
		if _has_commits():
			_run_paths(["restore", "--staged"], unselected)
		else:
			_run_paths(["rm", "--cached", "-r", "-q", "--ignore-unmatch"], unselected)
	var message_file := OS.get_cache_dir().path_join("godot_git_support_message.txt")
	var file := FileAccess.open(message_file, FileAccess.WRITE)
	if file == null:
		return {"ok": false, "err": "Could not write the commit message to %s" % message_file}
	file.store_string(message)
	file.close()
	var args := ["commit", "-F", message_file]
	if amend:
		args.append("--amend")
	var result := _run(args)
	DirAccess.remove_absolute(message_file)
	return result


func fetch() -> Dictionary:
	return _run(["fetch", "--all", "--prune", "--no-progress"])


## mode: "ff" (only fast-forward, never a surprise), "merge" or "rebase".
func pull(mode: String = "ff") -> Dictionary:
	var args := ["pull", "--no-progress"]
	match mode:
		"ff": args.append("--ff-only")
		"merge": args.append_array(["--no-rebase", "--no-edit"])
		"rebase": args.append("--rebase")
	return _run(args)


func push(remote: String = "", branch: String = "", force_with_lease: bool = false) -> Dictionary:
	var args := ["push", "--no-progress"]
	if not remote.is_empty():
		args.append_array(["-u", remote, branch])
	if force_with_lease:
		args.append("--force-with-lease")
	return _run(args)


func switch_branch(branch: String) -> Dictionary:
	return _run(["switch", branch])


func create_branch(branch: String, start_point: String = "") -> Dictionary:
	var args := ["switch", "-c", branch]
	if not start_point.is_empty():
		args.append(start_point)
	return _run(args)


## force=false refuses a branch that has commits no other branch has (nothing is lost).
func delete_branch(branch: String, force: bool = false) -> Dictionary:
	return _run(["branch", "-D" if force else "-d", branch])


func merge(branch: String) -> Dictionary:
	return _run(["merge", "--no-edit", branch])


func abort_operation() -> Dictionary:
	match merge_state():
		"merge": return _run(["merge", "--abort"])
		"rebase": return _run(["rebase", "--abort"])
		"cherry-pick": return _run(["cherry-pick", "--abort"])
		"revert": return _run(["revert", "--abort"])
	return {"ok": true, "out": "", "err": ""}


func continue_operation() -> Dictionary:
	match merge_state():
		"merge": return _run(["-c", "core.editor=true", "merge", "--continue"])
		"rebase": return _run(["-c", "core.editor=true", "rebase", "--continue"])
		"cherry-pick": return _run(["-c", "core.editor=true", "cherry-pick", "--continue"])
		"revert": return _run(["-c", "core.editor=true", "revert", "--continue"])
	return {"ok": true, "out": "", "err": ""}


## Takes one side of a conflict ("ours" = your version, "theirs" = the other one) and marks it resolved.
func resolve(paths: PackedStringArray, side: String) -> Dictionary:
	var checked := _run_paths(["checkout", "--" + side], paths)
	if not checked["ok"]:
		return checked
	return _run_paths(["add"], paths)


func mark_resolved(paths: PackedStringArray) -> Dictionary:
	return _run_paths(["add"], paths)


## Throws away changes. tracked: back to the last commit. untracked: moved to the trash (not deleted).
func discard(tracked: PackedStringArray, untracked: PackedStringArray) -> Dictionary:
	var result := {"ok": true, "out": "", "err": ""}
	if not tracked.is_empty():
		if _has_commits():
			result = _run_paths(["restore", "--source=HEAD", "--staged", "--worktree"], tracked)
		else:
			result = _run_paths(["rm", "--cached", "-r", "-q", "--ignore-unmatch"], tracked)
		if not result["ok"]:
			return result
	for path in untracked:
		var absolute := root.path_join(path)
		var error := OS.move_to_trash(absolute)
		if error != OK:
			return {"ok": false, "err": "Could not move %s to the trash." % path}
	return result


func is_tracked(path: String) -> bool:
	return bool(_run(["ls-files", "--error-unmatch", "--", path])["ok"])


## Adds a path to .gitignore. If it is tracked already, git must forget it too ("rm --cached"): that
## keeps the file on disk.
func ignore(path: String) -> Dictionary:
	var ignore_file := root.path_join(".gitignore")
	var current := ""
	if FileAccess.file_exists(ignore_file):
		current = FileAccess.get_file_as_string(ignore_file)
	var line := "/" + path.trim_suffix("/")
	if not current.split("\n").has(line):
		if not current.is_empty() and not current.ends_with("\n"):
			current += "\n"
		var file := FileAccess.open(ignore_file, FileAccess.WRITE)
		if file == null:
			return {"ok": false, "err": "Could not write %s" % ignore_file}
		file.store_string(current + line + "\n")
		file.close()
	if is_tracked(path):
		return _run(["rm", "--cached", "-r", "-q", "--", path])
	return {"ok": true, "out": "", "err": ""}


func lfs_available() -> bool:
	return bool(_run(["lfs", "version"])["ok"])


func gitattributes_text(use_lfs: bool) -> String:
	var text := ATTRIBUTES_TEMPLATE
	if use_lfs:
		text += "\n# Large binary files go to Git LFS (needs git-lfs on every computer that uses the repository).\n"
		for extension in LFS_EXTENSIONS:
			text += "*.%s filter=lfs diff=lfs merge=lfs -text\n" % extension
	return text


## Makes the project folder a repository, with .gitignore and .gitattributes for Godot. Existing
## files are never overwritten.
func init_repository(use_lfs: bool, branch_name: String = "main") -> Dictionary:
	var result := _run(["init"])
	if not result["ok"]:
		return result
	_run(["symbolic-ref", "HEAD", "refs/heads/" + branch_name])
	var created: PackedStringArray = []
	for item in [[".gitignore", IGNORE_TEMPLATE], [".gitattributes", gitattributes_text(use_lfs)]]:
		var target := project_dir.path_join(item[0])
		if not FileAccess.file_exists(target):
			var file := FileAccess.open(target, FileAccess.WRITE)
			if file != null:
				file.store_string(item[1])
				file.close()
				created.append(item[0])
	if use_lfs:
		_run(["lfs", "install", "--local"])
	detect()
	result["created"] = created
	return result


func add_remote(url: String, remote_name: String = "origin") -> Dictionary:
	return _run(["remote", "add", remote_name, url])


func set_remote_url(remote_name: String, url: String) -> Dictionary:
	return _run(["remote", "set-url", remote_name, url])


## Git LFS file locks (the server must support them: GitHub, GitLab, GitGud, Gitea/Forgejo, Bitbucket do).
## Result of lfs_locks: path -> owner name.
func lfs_locks() -> Dictionary:
	var result := _run(["lfs", "locks", "--json"])
	if not result["ok"]:
		return {"ok": false, "err": result["err"], "locks": {}}
	return {"ok": true, "err": "", "locks": Parse.parse_lfs_locks(result["out"])}


func lfs_lock(paths: PackedStringArray) -> Dictionary:
	var last := {"ok": true, "out": "", "err": ""}
	for path in paths:
		last = _run(["lfs", "lock", "--", path])
		if not last["ok"]:
			return last
	return last


func lfs_unlock(paths: PackedStringArray, force: bool = false) -> Dictionary:
	var last := {"ok": true, "out": "", "err": ""}
	for path in paths:
		last = _run(["lfs", "unlock"] + (["--force"] if force else []) + ["--", path])
		if not last["ok"]:
			return last
	return last
