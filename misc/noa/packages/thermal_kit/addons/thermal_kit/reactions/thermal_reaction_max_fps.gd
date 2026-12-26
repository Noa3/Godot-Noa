class_name ThermalReactionMaxFps
extends ThermalReaction
## Caps the frame rate ([member Engine.max_fps]) while the rule is active. A lower frame rate is the most reliable way to
## let a device cool down, for 2D and 3D alike, and often the one players notice least (60 instead of 120 on a phone).
## When the game already has a lower cap, that one stays.

## The frame rate cap while the rule is active.
@export_range(10, 240) var max_fps: int = 45


func get_key() -> String:
	return "Engine::max_fps"


func describe() -> String:
	return "frame rate cap %d" % max_fps


func read(_governor: Node) -> Variant:
	return Engine.max_fps


func write(_governor: Node, value: Variant) -> void:
	Engine.max_fps = value


func target_value(baseline: Variant) -> Variant:
	var b: int = baseline
	return max_fps if b <= 0 else mini(b, max_fps)
