class_name ThermalSourceLinux
extends ThermalSource
## Heat sensors of Linux and of Android phones that let apps read them: /sys/class/thermal/thermal_zone*/temp,
## /sys/class/hwmon/hwmon*/temp*_input (CPU, graphics card, SoC) and the CPU's own throttle counters
## (/sys/devices/system/cpu/cpu*/thermal_throttle). The hottest sensor decides, mapped to a level with the
## thresholds below. A throttle counter that grew since the last poll counts as at least [constant ThermalLevel.MODERATE]
## for [member throttle_hold_seconds], because then the processor is already slowing itself down.
##
## On other systems, and wherever the sensor files are not readable (most phones hide them from apps), the source
## reports "unavailable" with the reason, and the kit uses [ThermalSourceAndroid] or frame-time pressure instead.

## Temperatures in degrees Celsius at which the level becomes light, moderate, severe and critical.
@export var thresholds_c: PackedFloat32Array = PackedFloat32Array([80.0, 88.0, 95.0, 100.0])
## Sensors whose name or type contains one of these words (any case) are ignored. The defaults are sensors that do
## not measure what runs the game: fixed ACPI values, SSD, Wi-Fi and memory modules.
@export var ignore_names: PackedStringArray = ["acpitz", "nvme", "iwlwifi", "ath1", "ath9", "mt76", "spd5118", "ucsi", "pch_"]
## When not empty, only sensors whose name or type contains one of these words (any case) are read.
@export var only_names: PackedStringArray = []
## Seconds a growing throttle counter keeps the level at moderate or higher.
@export var throttle_hold_seconds: float = 30.0
## Where /sys is, for tests with a fake tree.
@export var sys_root: String = "/sys"
## Read the sensors in a worker thread (see [method poll]). Off: they are read inside poll().
@export var threaded: bool = true

## A sensor that could not be read this many polls in a row is paused for [constant SENSOR_PAUSE_MSEC].
const SENSOR_FAILS_BEFORE_PAUSE := 3
const SENSOR_PAUSE_MSEC := 60000

var _sensors: Array[Dictionary] = []
var _cpu_counters: PackedStringArray = []
var _last_throttle_total: int = -1
var _throttle_until_msec: int = 0
var _scanned: bool = false
var _now_msec: int = -1  # tests set this; -1 uses the real clock
var _mutex := Mutex.new()
var _snapshot: Dictionary = {}  # the last finished read, replaced as a whole under the mutex
var _task_id: int = -1


func get_id() -> String:
	return "linux_sensors"


func start(_governor: Node) -> void:
	if threaded:
		# The first read (it also scans the folders) starts now, so that the first poll already has values.
		_task_id = WorkerThreadPool.add_task(_read_all.bind(self), false, "Thermal kit: read sensors")
	else:
		_scan()


## Forgets the found sensors and looks again at the next poll.
func rescan() -> void:
	_scanned = false


func set_clock_msec(msec: int) -> void:
	_now_msec = msec


func _now() -> int:
	return _now_msec if _now_msec >= 0 else Time.get_ticks_msec()


func _matches(words: PackedStringArray, text: String) -> bool:
	var lower := text.to_lower()
	for w in words:
		if w != "" and lower.contains(w.to_lower()):
			return true
	return false


func _wanted(sensor_name: String) -> bool:
	if only_names.size() > 0:
		return _matches(only_names, sensor_name)
	return not _matches(ignore_names, sensor_name)


## The text of a file below /sys or /proc, at most [param max_lines] lines. Such files report a wrong size (0 or
## 4096), so get_as_text() fails on them; and a sensor that is not connected fails every read (ENODATA) without ever
## reporting the end of the file, so the loop must not wait for it: it stops after the line limit, at the first read
## error and at the first empty read at the end. A failed read gives "".
func _read_text(path: String, max_lines: int = 1) -> String:
	var f := FileAccess.open(path, FileAccess.READ)
	if f == null:
		return ""
	var text := ""
	for i in max_lines:
		var line := f.get_line()
		if f.get_error() != OK and f.get_error() != ERR_FILE_EOF:
			return ""
		if line == "" and (f.eof_reached() or i == 0):
			break
		text += line + "\n"
		if f.eof_reached():
			break
	return text.strip_edges()


## The names of the folders in [param path], or none when it does not exist (a normal case: not every system has all of /sys).
func _folders(path: String) -> PackedStringArray:
	return DirAccess.get_directories_at(path) if DirAccess.dir_exists_absolute(path) else PackedStringArray()


func _files(path: String) -> PackedStringArray:
	return DirAccess.get_files_at(path) if DirAccess.dir_exists_absolute(path) else PackedStringArray()


func _scan() -> void:
	_scanned = true
	_sensors.clear()
	_cpu_counters.clear()
	var thermal_dir := sys_root.path_join("class/thermal")
	for zone in _folders(thermal_dir):
		if not zone.begins_with("thermal_zone"):
			continue
		var base := thermal_dir.path_join(zone)
		var zone_type := _read_text(base.path_join("type"))
		if not _wanted(zone_type):
			continue
		_sensors.append({"name": zone_type if zone_type != "" else zone, "path": base.path_join("temp"), "fails": 0, "retry_at": 0})
	var hwmon_dir := sys_root.path_join("class/hwmon")
	for hw in _folders(hwmon_dir):
		if not hw.begins_with("hwmon"):
			continue
		var base := hwmon_dir.path_join(hw)
		var hw_name := _read_text(base.path_join("name"))
		if not _wanted(hw_name):
			continue
		for file in _files(base):
			if file.begins_with("temp") and file.ends_with("_input"):
				var label := _read_text(base.path_join(file.replace("_input", "_label")))
				_sensors.append({"name": "%s %s" % [hw_name, label if label != "" else file.trim_suffix("_input")], "path": base.path_join(file), "fails": 0, "retry_at": 0})
	var cpu_dir := sys_root.path_join("devices/system/cpu")
	for cpu in _folders(cpu_dir):
		if cpu.begins_with("cpu") and cpu.substr(3).is_valid_int():
			var counter := cpu_dir.path_join(cpu).path_join("thermal_throttle/core_throttle_count")
			if FileAccess.file_exists(counter):
				_cpu_counters.append(counter)


## Reads a temperature file. The kernel writes thousandths of a degree; a few drivers write whole degrees.
func _read_temperature(path: String) -> float:
	var text := _read_text(path)
	if text == "" or not text.is_valid_int():
		return NAN
	var value := float(text.to_int())
	if absf(value) >= 1000.0:
		value /= 1000.0
	# Impossible values (unplugged sensors report -273 or 0) are skipped.
	if value <= -50.0 or value > 150.0:
		return NAN
	return value


## Reads all sensors and the throttle counters. Runs in a worker thread (see [method poll]); the result is one
## Dictionary that replaces the previous one as a whole.
## [param keep_alive] is the source itself, bound by the callers: a running task then keeps it from being freed.
func _read_all(_keep_alive: Object = null) -> void:
	if not _scanned:
		_scan()
	var hottest := NAN
	var hottest_name := ""
	var read_count := 0
	var now := _now()
	for s in _sensors:
		# A sensor that gave nothing usable several times in a row is not asked again for a minute.
		if now < int(s["retry_at"]):
			continue
		var t := _read_temperature(s["path"])
		if is_nan(t):
			s["fails"] = int(s["fails"]) + 1
			if int(s["fails"]) >= SENSOR_FAILS_BEFORE_PAUSE:
				s["retry_at"] = now + SENSOR_PAUSE_MSEC
				s["fails"] = 0
			continue
		s["fails"] = 0
		read_count += 1
		if is_nan(hottest) or t > hottest:
			hottest = t
			hottest_name = s["name"]
	var counter_total := -1
	if not _cpu_counters.is_empty():
		counter_total = 0
		for path in _cpu_counters:
			var text := _read_text(path)
			if text.is_valid_int():
				counter_total += text.to_int()
	var snap := {
		"sensors_found": _sensors.size(),
		"counters": _cpu_counters.size(),
		"read_count": read_count,
		"hottest": hottest,
		"hottest_name": hottest_name,
		"counter_total": counter_total,
	}
	_mutex.lock()
	_snapshot = snap
	_mutex.unlock()


## The reading of the sensors. Reading the files takes 5 to 60 ms on a real machine, which would be a visible hitch
## on the main thread, so a worker thread reads them and this call returns the values of the last finished read
## (one poll old) and starts the next read. The first poll after [method start] may still have to say "not read yet".
## With [member threaded] off the files are read in this call (for tests and tools).
func poll() -> ThermalReading:
	if not threaded:
		_read_all()
	else:
		if _task_id >= 0 and WorkerThreadPool.is_task_completed(_task_id):
			WorkerThreadPool.wait_for_task_completion(_task_id)
			_task_id = -1
		if _task_id < 0:
			_task_id = WorkerThreadPool.add_task(_read_all.bind(self), false, "Thermal kit: read sensors")
	_mutex.lock()
	var snap := _snapshot
	_mutex.unlock()
	if snap.is_empty():
		return ThermalReading.unavailable(get_id(), "the sensors are being read for the first time")
	if int(snap["sensors_found"]) == 0 and int(snap["counters"]) == 0:
		return ThermalReading.unavailable(get_id(), "no readable sensors under %s" % sys_root)
	var throttled := _check_throttle(int(snap["counter_total"]))
	if int(snap["read_count"]) == 0 and int(snap["counters"]) == 0:
		return ThermalReading.unavailable(get_id(), "%d sensors found, none readable (the system hides them from apps)" % int(snap["sensors_found"]))
	var hottest: float = snap["hottest"]
	var hottest_name: String = snap["hottest_name"]
	var r := ThermalReading.new()
	r.source = get_id()
	r.real = true
	r.temperature_c = hottest
	r.level = ThermalLevel.from_temperature(hottest, thresholds_c)
	if throttled:
		r.level = maxi(r.level, ThermalLevel.MODERATE)
	r.extra["hottest_sensor"] = hottest_name
	r.extra["sensors_read"] = int(snap["read_count"])
	r.extra["cpu_throttling"] = throttled
	r.note = "%d sensors, hottest %s" % [int(snap["read_count"]), hottest_name if hottest_name != "" else "none"]
	return r


## Waits for the read that is running, if any (for tests).
func wait_for_read() -> void:
	if _task_id >= 0:
		WorkerThreadPool.wait_for_task_completion(_task_id)
		_task_id = -1


func _check_throttle(total: int) -> bool:
	if total < 0:
		return false
	var now := _now()
	if _last_throttle_total >= 0 and total > _last_throttle_total:
		_throttle_until_msec = now + int(throttle_hold_seconds * 1000.0)
	_last_throttle_total = total
	return now < _throttle_until_msec
