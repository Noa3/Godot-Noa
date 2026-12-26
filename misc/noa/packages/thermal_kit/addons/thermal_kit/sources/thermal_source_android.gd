class_name ThermalSourceAndroid
extends ThermalSource
## Android's own heat report: PowerManager.getCurrentThermalStatus() (Android 10, API 29, and newer) and
## PowerManager.getThermalHeadroom() (Android 11, API 30, and newer). The status is the system's decision after it
## weighed every sensor of the phone, which is why it beats reading single temperatures. The headroom is a forecast:
## 0 is cool, 1 is where the system starts severe throttling; ask for 10 seconds ahead.
##
## It reaches Android through the engine's own AndroidRuntime plugin and JavaClassWrapper, so it needs no extra
## plugin and no engine code. Needs an Android export; on every other platform it reports "unavailable".
##
## [b]Not tested on a real phone in this version.[/b] The mapping logic is covered by tests with a fake
## PowerManager; the calls into Android follow the engine's documented JavaClassWrapper use.

## How many seconds ahead the headroom forecast looks (the system allows 0 to 60).
@export_range(0, 60) var forecast_seconds: int = 10

var _power_manager: Object = null
var _tried: bool = false
var _note: String = ""
var _status_failed: bool = false
var _headroom_failed: bool = false


func get_id() -> String:
	return "android"


## Replaces the PowerManager object, for tests. Any object with the two methods will do.
func set_power_manager(p_power_manager: Object) -> void:
	_power_manager = p_power_manager
	_tried = true
	_note = ""
	_status_failed = false
	_headroom_failed = false


func start(_governor: Node) -> void:
	_connect()


func _connect() -> void:
	if _tried:
		return
	_tried = true
	if OS.get_name() != "Android":
		_note = "not running on Android"
		return
	if not Engine.has_singleton("AndroidRuntime"):
		_note = "the AndroidRuntime plugin is missing (enable it in the Android export or use Godot 4.4+)"
		return
	var runtime: Object = Engine.get_singleton("AndroidRuntime")
	var activity: Object = runtime.call("getActivity")
	if activity == null:
		_note = "no Android activity yet"
		_tried = false
		return
	var service: Variant = activity.call("getSystemService", "power")
	if service == null or not (service is Object):
		_note = "the power service is not available"
		return
	_power_manager = service


func poll() -> ThermalReading:
	_connect()
	if _power_manager == null:
		return ThermalReading.unavailable(get_id(), _note if _note != "" else "no PowerManager")
	var r := ThermalReading.new()
	r.source = get_id()
	r.real = true
	if not _status_failed:
		var status: Variant = _call_safe("getCurrentThermalStatus", [])
		if status is int:
			r.level = ThermalLevel.from_android_status(status)
			r.extra["android_status"] = status
		else:
			_status_failed = true
	if _status_failed:
		return ThermalReading.unavailable(get_id(), "getCurrentThermalStatus failed (needs Android 10 or newer)")
	if not _headroom_failed:
		var headroom: Variant = _call_safe("getThermalHeadroom", [forecast_seconds])
		if headroom is float or headroom is int:
			var h: float = float(headroom)
			# The system answers NaN when it has no forecast or when it is asked too often.
			if not is_nan(h) and h >= 0.0:
				r.headroom = h
		else:
			_headroom_failed = true
	r.note = "Android thermal status %s" % r.extra.get("android_status", "?")
	return r


func _call_safe(method: String, args: Array) -> Variant:
	# A wrapped Java object answers has_java_method(); a plain Object (the fake in the tests) has_method().
	var known: bool
	if _power_manager.has_method("has_java_method"):
		known = _power_manager.call("has_java_method", method)
	else:
		known = _power_manager.has_method(method)
	if not known:
		return null
	return _power_manager.callv(method, args)
