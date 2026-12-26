extends SceneTree
## Checks of the Git package without a window, against the installed git:
##   godot --headless --path misc/noa/packages/git_support -s tests/run.gd
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1.

const Parse := preload("res://addons/git_support/git_parse.gd")
const Providers := preload("res://addons/git_support/git_providers.gd")
const Secrets := preload("res://addons/git_support/git_secrets.gd")
const GitRepo := preload("res://addons/git_support/git_repo.gd")

var failures := 0
var base_dir := ""


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func write(path: String, text: String) -> void:
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())
	var file := FileAccess.open(path, FileAccess.WRITE)
	file.store_string(text)
	file.close()


func _init() -> void:
	base_dir = OS.get_cache_dir().path_join("git_support_test_%d" % Time.get_ticks_usec())
	DirAccess.make_dir_recursive_absolute(base_dir)
	test_parse()
	test_providers()
	test_secrets()
	test_repository()
	OS.execute("rm" if OS.get_name() != "Windows" else "cmd", ["-rf", base_dir] if OS.get_name() != "Windows" else ["/c", "rmdir", "/s", "/q", base_dir.replace("/", "\\")])
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


func test_parse() -> void:
	var text := """# branch.oid 1234567890abcdef
# branch.head main
# branch.upstream origin/main
# branch.ab +2 -1
1 .M N... 100644 100644 100644 aaa bbb scenes/level 1.tscn
1 M. N... 100644 100644 100644 aaa bbb scenes/level 1.tscn.uid
1 .M N... 100644 100644 100644 aaa bbb textures/rock.png
1 .M N... 100644 100644 100644 aaa bbb textures/rock.png.import
1 A. N... 000000 100644 100644 000 bbb new_script.gd
1 .D N... 100644 100644 000000 aaa aaa old.gd
2 R. N... 100644 100644 100644 aaa bbb R100 moved/b.gd\tmain/a.gd
u UU N... 100644 100644 100644 100644 a b c conflict.tscn
? untracked folder/file.txt
? "quoted\\tname.txt"
! .godot/
"""
	var parsed := Parse.parse_status(text)
	var branch: Dictionary = parsed["branch"]
	check(branch["head"] == "main" and branch["upstream"] == "origin/main", "branch names")
	check(branch["ahead"] == 2 and branch["behind"] == 1, "ahead and behind")
	var entries: Array = parsed["entries"]
	check(entries.size() == 11, "entry count %d" % entries.size())
	check(entries[0]["path"] == "scenes/level 1.tscn", "path with a space")
	check(entries[4]["kind"] == "new" and entries[5]["kind"] == "deleted", "added and deleted")
	check(entries[6]["kind"] == "renamed" and entries[6]["path"] == "moved/b.gd" and entries[6]["orig"] == "main/a.gd", "rename keeps both names")
	check(entries[7]["kind"] == "conflict", "unmerged is a conflict")
	check(entries[8]["untracked"] and entries[8]["path"] == "untracked folder/file.txt", "untracked with a space")
	check(entries[9]["path"] == "quoted\tname.txt", "quoted names are unquoted: %s" % entries[9]["path"])
	check(entries[10]["kind"] == "ignored", "ignored entry")
	check(Parse.unquote("\"caf\\303\\251.txt\"") == "café.txt", "octal escapes are utf-8")

	var groups := Parse.group_entries(entries)
	var by_path := {}
	for group in groups:
		by_path[group["path"]] = group
	check(by_path.has("scenes/level 1.tscn") and not by_path.has("scenes/level 1.tscn.uid"), "the .uid belongs to its scene")
	check(by_path["scenes/level 1.tscn"]["paths"].size() == 2, "scene group holds scene and .uid")
	check(by_path["textures/rock.png"]["paths"].size() == 2, ".import belongs to its texture")
	check(by_path["moved/b.gd"]["paths"].has("main/a.gd"), "rename group holds the old name")
	check(not by_path.has(".godot/"), "ignored entries are not groups")

	var companion_only := Parse.group_entries([{"path": "art/old.png.import", "orig": "", "x": "?", "y": "?", "kind": "new", "staged": false, "unstaged": true, "untracked": true}])
	check(companion_only[0]["path"] == "art/old.png" and companion_only[0]["kind"] == "modified", "a new .import next to a known texture is a change, not a new file")

	var marks := Parse.build_marks(groups, PackedStringArray(["build/", ".godot/"]), "", func(s): return s)
	check(marks.has("res://scenes/level 1.tscn") and marks["res://scenes/level 1.tscn"]["badge"] == "M", "file mark")
	check(marks.has("res://scenes"), "folder mark")
	check(marks.has("res://") and "changed files" in marks["res://"]["tooltip"], "root folder mark counts files")
	check(marks.has("res://build") and not marks.has("res://.godot"), "ignored folder marked, .godot left out")
	check(marks["res://conflict.tscn"]["badge"] == "!", "conflict mark")
	var in_game := Parse.build_marks(groups, PackedStringArray(), "game/", func(s): return s)
	check(in_game.is_empty(), "files outside the project folder get no marks")
	var game_groups := Parse.group_entries([{"path": "game/a.gd", "orig": "", "x": ".", "y": "M", "kind": "modified", "staged": false, "unstaged": true, "untracked": false}, {"path": "README.md", "orig": "", "x": ".", "y": "M", "kind": "modified", "staged": false, "unstaged": true, "untracked": false}])
	var game_marks := Parse.build_marks(game_groups, PackedStringArray(), "game/", func(s): return s)
	check(game_marks.has("res://a.gd") and not game_marks.has("res://README.md"), "project folder inside a larger repository")

	var log := Parse.parse_log("abc123\u001fNoa\u001f2026-12-26\u001fFirst\u001fHEAD -> main\u001e\ndef456\u001fNoa\u001f2026-12-25\u001fSecond | pipe\u001f\u001e")
	check(log.size() == 2 and log[1]["subject"] == "Second | pipe" and log[0]["short"] == "abc123", "log parsing")
	var names := Parse.parse_name_status("M\ta.gd\nR100\told.gd\tnew.gd\nA\tb.png\n")
	check(names.size() == 3 and names[1]["path"] == "new.gd" and names[1]["orig"] == "old.gd", "name-status parsing")


func test_providers() -> void:
	var cases := {
		"https://github.com/Noa3/Godot-Noa.git": ["github.com", "Noa3/Godot-Noa", "github"],
		"git@github.com:Noa3/Godot-Noa.git": ["github.com", "Noa3/Godot-Noa", "github"],
		"ssh://git@gitgud.io:22/user/game.git": ["gitgud.io", "user/game", "gitlab"],
		"https://gitlab.com/group/sub/game": ["gitlab.com", "group/sub/game", "gitlab"],
		"https://user@bitbucket.org/team/game.git": ["bitbucket.org", "team/game", "bitbucket"],
		"git@codeberg.org:me/game.git": ["codeberg.org", "me/game", "gitea"],
		"https://git.example.org/me/game.git": ["git.example.org", "me/game", "generic"],
	}
	for url in cases:
		var info := Providers.parse_remote(url)
		var expected: Array = cases[url]
		check(not info.is_empty() and info["host"] == expected[0] and info["path"] == expected[1] and info["kind"] == expected[2], "remote " + url)
	check(Providers.parse_remote("/some/local/path").is_empty(), "a local path is no host")
	check(Providers.parse_remote("https://git.example.org/me/game.git", {"git.example.org": "gitlab"}).get("kind") == "gitlab", "self-hosted host mapping")
	var github := Providers.parse_remote("git@github.com:Noa3/Godot-Noa.git")
	check(Providers.new_pull_request_url(github, "feature/x") == "https://github.com/Noa3/Godot-Noa/compare/feature%2Fx?expand=1", "github pull request address")
	check(Providers.commit_url(Providers.parse_remote("https://gitlab.com/a/b"), "abc") == "https://gitlab.com/a/b/-/commit/abc", "gitlab commit address")


func test_secrets() -> void:
	var dir := base_dir.path_join("secrets")
	write(dir.path_join("key.pem"), "x")
	write(dir.path_join("id_ed25519"), "x")
	write(dir.path_join(".env"), "A=1")
	write(dir.path_join(".env.example"), "A=")
	write(dir.path_join("a.gd"), "var k := \"-----BEGIN RSA PRIVATE KEY-----\"")
	write(dir.path_join("b.cfg"), "token=\"ghp_abcdefghijklmnopqrstuvwxyz0123456789\"")
	write(dir.path_join("c.json"), "{\"api_key\": \"abcdefghijklmnop1234\"}")
	write(dir.path_join("fine.gd"), "var password_label := \"Password\"\nvar speed := 3")
	write(dir.path_join("fine.tscn"), "[gd_scene format=3]")
	var scanner := Secrets.new()
	for name in ["key.pem", "id_ed25519", ".env", "a.gd", "b.cfg", "c.json"]:
		check(not scanner.scan_file(dir.path_join(name)).is_empty(), "secret found in " + name)
	for name in ["fine.gd", "fine.tscn", ".env.example"]:
		check(scanner.scan_file(dir.path_join(name)).is_empty(), "no false alarm in " + name)


func test_repository() -> void:
	var work := base_dir.path_join("game")
	DirAccess.make_dir_recursive_absolute(work)
	var repo := GitRepo.new(work)
	repo.runner.config = PackedStringArray(["user.name=Test", "user.email=test@example.org", "init.defaultBranch=main", "commit.gpgsign=false"])
	var state := repo.read_state()
	check(not state["is_repo"] and not state["git_missing"], "folder without repository")

	write(work.path_join("player.gd"), "extends Node\n")
	write(work.path_join("player.gd.uid"), "uid://abc\n")
	write(work.path_join("art/rock.png"), "fake png")
	write(work.path_join("art/rock.png.import"), "[remap]\n")
	var result := repo.init_repository(false, "main")
	check(result["ok"] and FileAccess.file_exists(work.path_join(".gitignore")) and FileAccess.file_exists(work.path_join(".gitattributes")), "init creates repository and ignore files")
	state = repo.read_state()
	check(state["is_repo"] and state["ok"] and not state["has_commits"], "fresh repository has no commits")
	var paths := {}
	for group in state["groups"]:
		paths[group["path"]] = group
	check(paths.has("player.gd") and paths["player.gd"]["paths"].size() == 2 and paths.has("art/rock.png"), "new files are grouped with their companions")
	check(paths["player.gd"]["kind"] == "new", "new kind")

	# Commit only the script (and its .uid), leave the picture out.
	var selected: PackedStringArray = paths["player.gd"]["paths"]
	selected.append(".gitignore")
	selected.append(".gitattributes")
	var unselected: PackedStringArray = paths["art/rock.png"]["paths"]
	result = repo.commit(selected, unselected, "First commit\n\nwith a body")
	check(result["ok"], "first commit: " + String(result["err"]))
	state = repo.read_state()
	check(state["has_commits"], "has commits now")
	var remaining := []
	for group in state["groups"]:
		remaining.append(group["path"])
	check(remaining == ["art/rock.png"], "unselected stays uncommitted: %s" % str(remaining))
	var log := repo.log()
	check(log.size() == 1 and log[0]["subject"] == "First commit", "log shows the commit")
	check(repo.commit_files(log[0]["sha"]).size() == 4, "commit has four files")

	# Edit, diff, discard.
	write(work.path_join("player.gd"), "extends Node\nvar speed := 5\n")
	state = repo.read_state()
	var group_player: Dictionary = {}
	for group in state["groups"]:
		if group["path"] == "player.gd":
			group_player = group
	check(not group_player.is_empty() and group_player["kind"] == "modified", "edited file is modified")
	var diff := repo.file_diff(group_player["entries"][0])
	check(diff.contains("+var speed := 5"), "diff shows the added line")
	var untracked_diff := repo.file_diff({"path": "art/rock.png", "untracked": true})
	check(untracked_diff.contains("+fake png"), "diff of a new file")
	result = repo.discard(PackedStringArray(["player.gd"]), PackedStringArray())
	check(result["ok"] and FileAccess.get_file_as_string(work.path_join("player.gd")) == "extends Node\n", "revert brings the old text back")
	check(repo.blob("HEAD", "player.gd").get_string_from_utf8() == "extends Node\n", "blob of an old version")

	# Ignore.
	result = repo.ignore("art/rock.png")
	check(result["ok"] and FileAccess.get_file_as_string(work.path_join(".gitignore")).contains("/art/rock.png"), "ignore writes .gitignore")
	repo.ignore("art/rock.png.import")
	state = repo.read_state()
	var changed := []
	for group in state["groups"]:
		changed.append(group["path"])
	check(not changed.has("art/rock.png"), "ignored file is no change any more")
	check((state["ignored"] as PackedStringArray).has("art/rock.png"), "ignored file is listed as ignored")

	# Branches and merge.
	result = repo.create_branch("feature")
	check(result["ok"] and repo.read_state()["branch"]["head"] == "feature", "new branch is current")
	write(work.path_join("feature.gd"), "extends Node\n")
	result = repo.commit(PackedStringArray(["feature.gd", ".gitignore"]), PackedStringArray(), "Add feature")
	check(result["ok"], "commit on the branch")
	result = repo.switch_branch("main")
	check(result["ok"] and not FileAccess.file_exists(work.path_join("feature.gd")), "switching back removes the branch's file")
	result = repo.delete_branch("feature", false)
	check(not result["ok"], "an unmerged branch is not deleted without force")
	result = repo.merge("feature")
	check(result["ok"] and FileAccess.file_exists(work.path_join("feature.gd")), "merge brings the file in")
	result = repo.delete_branch("feature", false)
	check(result["ok"], "a merged branch can be deleted")

	test_remote(work, repo)


func test_remote(work: String, repo: GitRepo) -> void:
	var bare := base_dir.path_join("server.git")
	var made := OS.execute("git", ["init", "--bare", "-b", "main", bare])
	check(made == 0, "bare repository for the test")
	var result := repo.add_remote(bare)
	check(result["ok"] and repo.remotes().has("origin"), "remote added")
	result = repo.push("origin", "main")
	check(result["ok"], "first push sets the upstream: " + String(result["err"]))
	var state := repo.read_state()
	check(state["branch"]["upstream"] == "origin/main" and state["branch"]["ahead"] == 0, "branch tracks origin/main after the push")

	# A second person pushes a commit.
	var other := base_dir.path_join("other")
	check(OS.execute("git", ["clone", "-q", bare, other]) == 0, "clone")
	OS.execute("git", ["-C", other, "config", "user.name", "Other"])
	OS.execute("git", ["-C", other, "config", "user.email", "other@example.org"])
	write(other.path_join("other.txt"), "hello")
	OS.execute("git", ["-C", other, "add", "."])
	OS.execute("git", ["-C", other, "commit", "-q", "-m", "Other commit"])
	OS.execute("git", ["-C", other, "push", "-q"])

	result = repo.fetch()
	check(result["ok"], "fetch")
	state = repo.read_state()
	check(state["branch"]["behind"] == 1, "one commit behind after fetch")
	result = repo.pull("ff")
	check(result["ok"] and FileAccess.file_exists(work.path_join("other.txt")), "fast-forward pull")

	# Both sides commit: ff refuses, merge works.
	write(other.path_join("other2.txt"), "again")
	OS.execute("git", ["-C", other, "add", "."])
	OS.execute("git", ["-C", other, "commit", "-q", "-m", "Other commit 2"])
	OS.execute("git", ["-C", other, "push", "-q"])
	write(work.path_join("mine.gd"), "extends Node\n")
	repo.commit(PackedStringArray(["mine.gd"]), PackedStringArray(), "Mine")
	repo.fetch()
	state = repo.read_state()
	check(state["branch"]["ahead"] == 1 and state["branch"]["behind"] == 1, "diverged")
	result = repo.pull("ff")
	check(not result["ok"], "ff-only pull refuses when diverged")
	result = repo.push()
	check(not result["ok"], "push is rejected when the server has newer commits")
	result = repo.pull("merge")
	check(result["ok"], "merge pull: " + String(result["err"]))
	result = repo.push()
	check(result["ok"], "push after the merge")

	# Somebody else changes a file that I am changing too.
	OS.execute("git", ["-C", other, "pull", "-q", "--no-rebase", "--no-edit"])
	write(other.path_join("player.gd"), "extends Node\n# theirs\n")
	OS.execute("git", ["-C", other, "commit", "-q", "-am", "player by other"])
	OS.execute("git", ["-C", other, "push", "-q"])
	write(work.path_join("player.gd"), "extends Node\n# mine\n")
	repo.fetch()
	state = repo.read_state()
	check((state["incoming"] as PackedStringArray).has("player.gd"), "incoming file is listed")
	check((state["overlap"] as PackedStringArray).has("player.gd"), "file changed on both sides is flagged")
	var overlap_marks := Parse.build_marks(state["groups"], PackedStringArray(), "", func(s): return s, {"incoming": state["incoming"], "overlap": state["overlap"], "locked": {"art/rock.png": "Noa"}})
	check(overlap_marks["res://player.gd"]["badge"] == "↕", "overlap mark")
	check(overlap_marks["res://art/rock.png"]["tooltip"].contains("Noa"), "lock mark names the owner")
	repo.discard(PackedStringArray(["player.gd"]), PackedStringArray())
	repo.pull("ff")
	check(Parse.parse_lfs_locks("[{\"id\":\"1\",\"path\":\"a.psd\",\"owner\":{\"name\":\"Anna\"}}]") == {"a.psd": "Anna"}, "lfs locks json")

	# Conflict.
	OS.execute("git", ["-C", other, "pull", "-q", "--no-rebase", "--no-edit"])
	write(other.path_join("c.txt"), "one\n")
	OS.execute("git", ["-C", other, "add", "."])
	OS.execute("git", ["-C", other, "commit", "-q", "-m", "c1"])
	OS.execute("git", ["-C", other, "push", "-q"])
	repo.pull("ff")
	write(other.path_join("c.txt"), "theirs\n")
	OS.execute("git", ["-C", other, "commit", "-q", "-am", "theirs"])
	OS.execute("git", ["-C", other, "push", "-q"])
	write(work.path_join("c.txt"), "mine\n")
	repo.commit(PackedStringArray(["c.txt"]), PackedStringArray(), "mine")
	repo.fetch()
	result = repo.pull("merge")
	check(not result["ok"], "conflicting merge stops")
	state = repo.read_state()
	check(state["merge_state"] == "merge", "merge in progress is noticed")
	var conflicted := false
	for group in state["groups"]:
		if group["kind"] == "conflict" and group["path"] == "c.txt":
			conflicted = true
	check(conflicted, "conflict is listed")
	result = repo.resolve(PackedStringArray(["c.txt"]), "theirs")
	check(result["ok"] and FileAccess.get_file_as_string(work.path_join("c.txt")) == "theirs\n", "take the other version")
	result = repo.continue_operation()
	check(result["ok"] and repo.merge_state() == "", "merge finished: " + String(result["err"]))
