class_name ThermalSourceLoad
extends ThermalSource
## The honest fallback for platforms that report no heat state (Windows, macOS, iOS in this version, and any phone
## below Android 10): it does not measure heat, it measures how hard the game is struggling. A device that gets hot
## slows itself down, so a game that used to hold its frame rate and now misses it for a long time is often hot, but it can
## also just have reached a heavy scene. That is why this source is marked as a guess (real = false) and why the
## governor, by default, only uses it when no real sensor works.
##
## The level comes from the share of frames of the last [member window_seconds] that took longer than the budget
## ([member target_fps]) by more than [member tolerance]. With the default [member share_thresholds] a fifth of slow
## frames is light, two fifths moderate, three fifths severe and four fifths critical. Pair it with a rule's
## [member ThermalRule.enter_delay] of a minute or so, so that a short spike does not trigger reactions.

## The frame rate the game wants to hold, for example 60. 0 takes the engine's frame rate cap, or the screen's
## refresh rate when there is none, or 60.
@export var target_fps: float = 0.0
## How much longer than the budget a frame may take before it counts as slow (0.15 is 15 %).
@export_range(0.0, 1.0, 0.01) var tolerance: float = 0.15
## Length of the window the share of slow frames is taken over.
@export_range(2.0, 120.0, 1.0, "suffix:s") var window_seconds: float = 20.0
## Shares of slow frames (0 to 1) at which the level becomes light, moderate, severe and critical.
@export var share_thresholds: PackedFloat32Array = PackedFloat32Array([0.2, 0.4, 0.6, 0.8])
## Frames shorter than this are ignored: the first seconds of a game (loading, shader compiling) are not heat.
@export_range(0.0, 60.0, 1.0, "suffix:s") var warmup_seconds: float = 10.0

var _frames: PackedFloat32Array = PackedFloat32Array()  # frame times in the window, a ring buffer
var _times: PackedFloat32Array = PackedFloat32Array()   # the time each frame was recorded at
var _head: int = 0
var _count: int = 0
var _clock: float = 0.0
var _capacity: int = 4096
var _budget_override: float = -1.0


func get_id() -> String:
	return "frame_time"


func is_real_sensor() -> bool:
	return false


func start(_governor: Node) -> void:
	_frames.resize(_capacity)
	_times.resize(_capacity)
	_head = 0
	_count = 0
	_clock = 0.0


## The frame budget in seconds.
func get_budget() -> float:
	if _budget_override > 0.0:
		return _budget_override
	var fps := target_fps
	if fps <= 0.0:
		fps = float(Engine.max_fps)
	if fps <= 0.0:
		fps = DisplayServer.screen_get_refresh_rate() if DisplayServer.get_screen_count() > 0 else 0.0
	if fps <= 0.0:
		fps = 60.0
	return 1.0 / fps


func frame(delta: float) -> void:
	if _frames.size() != _capacity:
		_frames.resize(_capacity)
		_times.resize(_capacity)
	_clock += delta
	if _clock < warmup_seconds:
		return
	_frames[_head] = delta
	_times[_head] = _clock
	_head = (_head + 1) % _capacity
	_count = mini(_count + 1, _capacity)


## Share (0 to 1) of the frames in the window that were slow, and the frame count it is based on.
func slow_share() -> Dictionary:
	var budget := get_budget() * (1.0 + tolerance)
	var slow := 0
	var total := 0
	var oldest := _clock - window_seconds
	for i in _count:
		var idx := (_head - 1 - i + _capacity) % _capacity
		if _times[idx] < oldest:
			break
		total += 1
		if _frames[idx] > budget:
			slow += 1
	return {"share": float(slow) / float(total) if total > 0 else 0.0, "frames": total}


func poll() -> ThermalReading:
	if _clock < warmup_seconds:
		return ThermalReading.unavailable(get_id(), "warming up (%.0f s)" % (warmup_seconds - _clock))
	var s := slow_share()
	var r := ThermalReading.new()
	r.source = get_id()
	r.real = false
	var share: float = s["share"]
	var level := 0
	for i in mini(share_thresholds.size(), ThermalLevel.CRITICAL):
		if share >= share_thresholds[i]:
			level = i + 1
	r.level = level
	r.extra["slow_share"] = share
	r.extra["frames"] = s["frames"]
	r.extra["budget_ms"] = get_budget() * 1000.0
	r.note = "%.0f %% of the last frames missed %.1f ms (a guess, not a heat sensor)" % [share * 100.0, get_budget() * 1000.0 * (1.0 + tolerance)]
	return r
