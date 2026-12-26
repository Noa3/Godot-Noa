extends Node3D
## Demo scene controller. Keys 1 to 3 switch the quality level (Low, Medium, High) while the game runs.
## The Mobile renderer has no screen-space effects or SDFGI, so a fourth level (Ultra) would look like High.
## Right mouse button + mouse look, W A S D move, Q / E down / up, Shift is faster.

@onready var info: Label = $UI/Info

var _timer := 0.0


func _ready() -> void:
	if Engine.has_singleton("RenderQuality"):
		Engine.get_singleton("RenderQuality").connect("level_changed", _update_info.unbind(1))
	_update_info()


func _process(delta: float) -> void:
	_timer -= delta
	if _timer <= 0.0:
		_timer = 0.25
		_update_info()


func _unhandled_key_input(event: InputEvent) -> void:
	if not Engine.has_singleton("RenderQuality"):
		return
	var key := event as InputEventKey
	if key and key.pressed and not key.echo:
		var level := key.physical_keycode - KEY_1 + 1
		if level >= 1 and level <= 3:
			Engine.get_singleton("RenderQuality").set_level(level)


func _update_info() -> void:
	var quality := "n/a"
	if Engine.has_singleton("RenderQuality"):
		var rq = Engine.get_singleton("RenderQuality")
		quality = rq.get_level_name(rq.level)
	info.text = "Quality: %s  (keys 1 to 3: Low / Medium / High)\n%d FPS\nW A S D move, right mouse button look around" % [quality, Engine.get_frames_per_second()]
