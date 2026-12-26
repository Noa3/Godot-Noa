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

var _sensors: Array[Dictionary] = []
var _cpu_counters: PackedStringArray = []
var _last_throttle_total: int = -1
var _throttle_until_msec: int = 0
var _scanned: bool = false
var _now_msec: int = -1  # tests set this; -1 uses the real clock


func get_id() -> String:
	return "linux_sensors"


func start(_governor: Node) -> void:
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


## The text of a file below /sys or /proc. Read line by line: such files report a size (often 4096) that does not
## match their content, and get_as_text() / get_file_as_string() fail on them ("" and an error).
func _read_text(path: String) -> String:
	var f := FileAccess.open(path, FileAccess.READ)
	if f == null:
		return ""
	var text := ""
	while not f.eof_reached():
		text += f.get_line() + "\n"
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
		_sensors.append({"name": zone_type if zone_type != "" else zone, "path": base.path_join("temp")})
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
				_sensors.append({"name": "%s %s" % [hw_name, label if label != "" else file.trim_suffix("_input")], "path": base.path_join(file)})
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


func poll() -> ThermalReading:
	if not _scanned:
		_scan()
	if _sensors.is_empty() and _cpu_counters.is_empty():
		return ThermalReading.unavailable(get_id(), "no readable sensors under %s" % sys_root)
	var hottest := NAN
	var hottest_name := ""
	var read_count := 0
	for s in _sensors:
		var t := _read_temperature(s["path"])
		if is_nan(t):
			continue
		read_count += 1
		if is_nan(hottest) or t > hottest:
			hottest = t
			hottest_name = s["name"]
	var throttled := _check_throttle()
	if read_count == 0 and _cpu_counters.is_empty():
		return ThermalReading.unavailable(get_id(), "%d sensors found, none readable (the system hides them from apps)" % _sensors.size())
	var r := ThermalReading.new()
	r.source = get_id()
	r.real = true
	r.temperature_c = hottest
	r.level = ThermalLevel.from_temperature(hottest, thresholds_c)
	if throttled:
		r.level = maxi(r.level, ThermalLevel.MODERATE)
	r.extra["hottest_sensor"] = hottest_name
	r.extra["sensors_read"] = read_count
	r.extra["cpu_throttling"] = throttled
	r.note = "%d sensors, hottest %s" % [read_count, hottest_name if hottest_name != "" else "none"]
	return r


func _check_throttle() -> bool:
	if _cpu_counters.is_empty():
		return false
	var total := 0
	for path in _cpu_counters:
		var t := _read_text(path)
		if t.is_valid_int():
			total += t.to_int()
	var now := _now()
	if _last_throttle_total >= 0 and total > _last_throttle_total:
		_throttle_until_msec = now + int(throttle_hold_seconds * 1000.0)
	_last_throttle_total = total
	return now < _throttle_until_msec
