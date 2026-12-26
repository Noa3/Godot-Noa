class_name ThermalReactionQualityCap
extends ThermalReaction
## Caps the quality level of the game ([RenderQuality], one of the Godot-Noa modules) while the rule is active:
## shadows, ambient occlusion, reflections, anti-aliasing and the rest of that level switch down together, and come back
## when the rule ends. The player's own choice of level stays as the baseline: the cap never raises it.
##
## It does nothing while [member RenderQuality.level] is Custom (the individual project settings are in charge), unless
## [member apply_when_custom] is on; and it does nothing in a build without the RenderQuality module. The report says so.

## The highest level allowed: 1 low, 2 medium, 3 high, 4 ultra.
@export_enum("Low:1", "Medium:2", "High:3", "Ultra:4") var max_level: int = 2
## When the game runs on Custom (0), switch to this cap anyway. Off by default: that would replace every individual setting.
@export var apply_when_custom: bool = false


func get_key() -> String:
	return "RenderQuality::level"


func describe() -> String:
	return "quality level at most %d" % max_level


func _singleton() -> Object:
	return Engine.get_singleton("RenderQuality") if Engine.has_singleton("RenderQuality") else null


func read(_governor: Node) -> Variant:
	var rq := _singleton()
	return rq.get("level") if rq != null else null


func write(_governor: Node, value: Variant) -> void:
	var rq := _singleton()
	if rq != null:
		rq.set("level", value)


func target_value(baseline: Variant) -> Variant:
	var b: int = baseline
	if b <= 0:
		return max_level if apply_when_custom else b
	return mini(b, max_level)


func problem(governor: Node) -> String:
	if _singleton() == null:
		return "this build has no RenderQuality module"
	if int(read(governor)) == 0 and not apply_when_custom:
		return "RenderQuality is on Custom, so the cap waits"
	return ""
