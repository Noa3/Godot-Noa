class_name ThermalReactionHeadroom
extends ThermalReaction
## Limits how many steps the automatic quality ([member RenderQuality.auto_headroom]) may have on while the rule is
## active. In the battery mode (phones, laptops on battery) the game starts with the full chosen level and gives steps
## back, the render scale first, until only [member max_steps] are left on; on a PC that spends spare power it keeps the
## machine from climbing the ladder. The steps come back when the rule ends.
##
## Unlike [ThermalReactionQualityCap] this keeps the automatic level alive: setting the level from a script ends it.
## It does nothing in a build without the RenderQuality module, or while [code]rendering/quality/auto_headroom[/code] is
## off (the report says so).

## The most steps that may be on. 0 keeps the chosen level at its lowest point of the ladder, 3 leaves three steps.
@export_range(0, 32) var max_steps: int = 2


func get_key() -> String:
	return "RenderQuality::headroom_max_steps"


func describe() -> String:
	return "at most %d automatic quality steps" % max_steps


func _singleton() -> Object:
	return Engine.get_singleton("RenderQuality") if Engine.has_singleton("RenderQuality") else null


func read(_governor: Node) -> Variant:
	var rq := _singleton()
	return rq.get("headroom_max_steps") if rq != null else null


func write(_governor: Node, value: Variant) -> void:
	var rq := _singleton()
	if rq != null:
		rq.set("headroom_max_steps", value)


## -1 is "no limit": the rule's value is the limit. A limit that the game set itself stays when it is lower.
func target_value(baseline: Variant) -> Variant:
	var b: int = baseline
	if b < 0:
		return max_steps
	return mini(b, max_steps)


func problem(_governor: Node) -> String:
	var rq := _singleton()
	if rq == null:
		return "this build has no RenderQuality module"
	if not bool(rq.get("auto_headroom")):
		return "RenderQuality.auto_headroom is off, so there are no steps to limit"
	return ""
