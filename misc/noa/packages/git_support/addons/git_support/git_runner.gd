@tool
extends RefCounted
## Runs the installed git program. Everything here blocks: call it from a worker thread
## (GitService does) or from a test. Nothing is stored: sign-in is left to git itself
## (credential helper, SSH agent), the package never sees a password.

## Process ids of running git programs, so that a Cancel button can stop them.
static var running_pids: Dictionary = {}
static var _mutex := Mutex.new()

var executable := "git"
var work_dir := ""
## Extra "-c key=value" settings in front of every command.
var config: PackedStringArray = PackedStringArray()


static func find_executable(custom: String = "") -> String:
	if not custom.is_empty():
		return custom
	if OS.get_name() == "Windows":
		for candidate in ["C:/Program Files/Git/cmd/git.exe", "C:/Program Files (x86)/Git/cmd/git.exe"]:
			if FileAccess.file_exists(candidate):
				return candidate
	return "git"


## Stops every git program started by this package (the Cancel button).
static func cancel_all() -> void:
	_mutex.lock()
	var pids: Array = running_pids.keys()
	_mutex.unlock()
	for pid in pids:
		OS.kill(pid)


## The pipes of the editor never block: they give what is there, so we poll them.
func _drain(pipe: FileAccess, into: PackedByteArray) -> bool:
	if pipe == null:
		return false
	var chunk := pipe.get_buffer(65536)
	if chunk.is_empty():
		return false
	into.append_array(chunk)
	return true


## Runs "git <args>" in work_dir. Result: ok (exit code 0), code, out and err (text),
## bytes (raw standard output, for binary files).
func run(args: PackedStringArray, optional_locks: bool = true, timeout_ms: int = 0) -> Dictionary:
	var full := PackedStringArray()
	if not work_dir.is_empty():
		full.append_array(["-C", work_dir])
	if not optional_locks:
		full.append("--no-optional-locks")
	full.append("--literal-pathspecs")
	for setting in config:
		full.append_array(["-c", setting])
	full.append_array(["-c", "core.quotepath=false", "-c", "color.ui=never"])
	full.append_array(args)

	var process := OS.execute_with_pipe(executable, full, false)
	if process.is_empty():
		return {"ok": false, "code": -1, "out": "", "err": "Could not start git (%s). Is git installed?" % executable, "bytes": PackedByteArray()}
	var pid: int = process["pid"]
	_mutex.lock()
	running_pids[pid] = true
	_mutex.unlock()
	var out_bytes := PackedByteArray()
	var err_bytes := PackedByteArray()
	var started := Time.get_ticks_msec()
	var timed_out := false
	while true:
		var got := _drain(process["stdio"], out_bytes)
		got = _drain(process["stderr"], err_bytes) or got
		if got:
			continue
		if not OS.is_process_running(pid):
			# One last look: the program can write its last bytes just before it ends.
			while _drain(process["stdio"], out_bytes) or _drain(process["stderr"], err_bytes):
				pass
			break
		if timeout_ms > 0 and Time.get_ticks_msec() - started > timeout_ms and not timed_out:
			timed_out = true
			OS.kill(pid)
		OS.delay_msec(3)
	var code := OS.get_process_exit_code(pid)
	_mutex.lock()
	running_pids.erase(pid)
	_mutex.unlock()
	var error_text := err_bytes.get_string_from_utf8()
	if timed_out:
		error_text = "Git did not answer in time and was stopped.\n" + error_text
	return {
		"ok": code == 0 and not timed_out,
		"code": code,
		"out": out_bytes.get_string_from_utf8(),
		"err": error_text,
		"bytes": out_bytes,
	}
