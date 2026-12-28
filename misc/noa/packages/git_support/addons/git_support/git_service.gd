@tool
extends RefCounted
## The state of the repository and the work that runs in the background. The editor never waits
## for git: status and every operation run on a worker thread, results come back as signals.
## Only one job runs at a time; a status request that arrives meanwhile is done afterwards.

const GitRepo := preload("git_repo.gd")
const Parse := preload("git_parse.gd")
const Providers := preload("git_providers.gd")
const Texts := preload("git_texts.gd")

signal state_changed(state: Dictionary)
signal busy_changed(busy: bool, label: String)
## Message for the status line. kind: "info", "error" or "good".
signal notice(text: String, kind: String, details: String)

var repo: GitRepo
var state: Dictionary = {}
var busy := false
var busy_label := ""
var show_ignored := true
## Files locked with Git LFS: path -> owner. Read on request and after a fetch (it asks the server).
var locks: Dictionary = {}
var extra_hosts: Dictionary = {}

var _refresh_wanted := false
var _jobs: Array = []
var _running := false
var _task_id := -1
var _result: Variant = null
var _on_done: Callable
var _last_marks_signature := 0
var _dock: Object = null


func _init(project_dir: String, executable: String) -> void:
	repo = GitRepo.new(project_dir, executable)


func is_repo() -> bool:
	return bool(state.get("is_repo", false))


## Names of the git host of the first remote, and its web addresses.
func remote_info() -> Dictionary:
	var remotes: Dictionary = state.get("remotes", {})
	if remotes.is_empty():
		return {}
	var remote_name: String = "origin" if remotes.has("origin") else remotes.keys()[0]
	var info := Providers.parse_remote(remotes[remote_name], extra_hosts)
	if not info.is_empty():
		info["remote"] = remote_name
	return info


## Runs work (a Callable that returns the result) on a worker thread and then calls done(result)
## on the main thread. Jobs queue up and run one after the other.
func run_job(label: String, work: Callable, done: Callable = Callable()) -> void:
	_jobs.append({"label": label, "work": work, "done": done})
	_next_job()


func _next_job() -> void:
	if _running or _jobs.is_empty():
		return
	var job: Dictionary = _jobs.pop_front()
	_running = true
	busy = true
	busy_label = job["label"]
	busy_changed.emit(true, busy_label)
	_on_done = job["done"]
	_task_id = WorkerThreadPool.add_task(_worker.bind(job["work"]), false, "git: " + String(job["label"]))
	_poll.call_deferred()


func _worker(work: Callable) -> void:
	_result = work.call()


func _poll() -> void:
	if not _running:
		return
	if not WorkerThreadPool.is_task_completed(_task_id):
		# Check again next frame without blocking the editor.
		if Engine.get_main_loop() is SceneTree:
			(Engine.get_main_loop() as SceneTree).process_frame.connect(_poll, CONNECT_ONE_SHOT)
		return
	WorkerThreadPool.wait_for_task_completion(_task_id)
	_running = false
	var result: Variant = _result
	_result = null
	var done := _on_done
	_on_done = Callable()
	if done.is_valid():
		done.call(result)
	if _jobs.is_empty():
		busy = false
		busy_label = ""
		busy_changed.emit(false, "")
		if _refresh_wanted:
			_refresh_wanted = false
			refresh()
	else:
		_next_job()


## Reads the status in the background. Many calls in a row become one.
func refresh() -> void:
	if _running or not _jobs.is_empty():
		_refresh_wanted = true
		return
	run_job("Reading the Git status", func(): return repo.read_state(show_ignored), _on_state)


func refresh_locks() -> void:
	run_job("Reading the file locks", func(): return repo.lfs_locks(), func(result: Dictionary):
		if result["ok"]:
			locks = result["locks"]
			state_changed.emit(state)
		else:
			notice.emit(describe_error(result), "error", String(result["err"]))
	)


func _on_state(new_state: Dictionary) -> void:
	state = new_state
	state_changed.emit(state)


## Runs an operation (a Callable returning the repo's result dictionary), tells how it went and
## reads the status again.
func do(label: String, work: Callable, success_text: String = "", then: Callable = Callable()) -> void:
	run_job(label, work, func(result):
		var details := (String(result.get("out", "")) + "\n" + String(result.get("err", ""))).strip_edges()
		if result.get("ok", false):
			notice.emit(success_text if not success_text.is_empty() else Texts.t("Done."), "good", details)
		else:
			notice.emit(describe_error(result), "error", details)
		if then.is_valid():
			then.call(result)
		refresh()
	)


## A short sentence for the usual failures, otherwise git's own last line.
func describe_error(result: Dictionary) -> String:
	var err := String(result.get("err", "")).strip_edges()
	var lower := err.to_lower()
	if lower.contains("could not read username") or lower.contains("authentication failed") or lower.contains("permission denied (publickey") or lower.contains("terminal prompts disabled"):
		return Texts.t("Sign-in failed. Git can't ask for a password here: sign in once with a credential helper (for example the GitHub CLI or Git Credential Manager) or an SSH agent, then try again.")
	if lower.contains("host key verification failed"):
		return Texts.t("The server is not trusted yet. Connect to it once from a terminal (ssh <host>) and accept its key, then try again.")
	if lower.contains("lfs") and (lower.contains("not found") or lower.contains("not a git command")):
		return Texts.t("Git LFS is not installed on this computer.")
	if lower.contains("non-fast-forward") or lower.contains("fetch first") or lower.contains("[rejected]"):
		return Texts.t("The server has newer commits. Pull first, then push again.")
	if lower.contains("not possible to fast-forward") or lower.contains("diverging"):
		return Texts.t("Your branch and the server's branch both have new commits. Choose merge or rebase when pulling.")
	if lower.contains("please commit your changes or stash them") or lower.contains("would be overwritten"):
		return Texts.t("Some changed files would be overwritten. Commit or discard them first.")
	if lower.contains("conflict"):
		return Texts.t("There are conflicts. Resolve the marked files, then commit.")
	if lower.contains("please tell me who you are") or lower.contains("empty ident"):
		return Texts.t("Git doesn't know your name and e-mail yet.")
	if err.is_empty():
		return Texts.t("Git reported an error.")
	var lines := err.split("\n", false)
	return lines[lines.size() - 1]
