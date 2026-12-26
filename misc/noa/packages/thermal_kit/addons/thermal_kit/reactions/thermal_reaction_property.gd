class_name ThermalReactionProperty
extends ThermalReaction
## Changes one property of one node while the rule is active: the most general reaction. Examples:
## [codeblock]
## target = /root/Main/WorldEnvironment   property = environment:glow_enabled      mode = Set      value = false
## target = /root/Main/Sun                property = shadow_enabled                mode = Set      value = false
## target = /root                         property = msaa_3d                       mode = Set      value = 0
## target = /root/Main/Rain               property = amount_ratio                  mode = Scale    value = 0.5
## [/codeblock]
## The property path may reach into sub-resources with a colon, like in the inspector. The path of the target is
## absolute ([code]/root/...[/code]) or relative to the [ThermalGovernor]. To change a property of an engine singleton instead
## (for example [code]Engine.physics_ticks_per_second[/code]), put its name in [member singleton]; the target path is then ignored.

enum Mode {
	SET, ## The property becomes [member value].
	SCALE, ## The property becomes its normal value times [member value] (numbers and vectors). Integers are rounded.
	LIMIT_MAX, ## The property becomes the smaller of its normal value and [member value].
	LIMIT_MIN, ## The property becomes the larger of its normal value and [member value].
}

@export var target: NodePath = NodePath("/root")
## Name of an engine singleton ("Engine", "RenderQuality", ...) to use instead of a node. Empty means the node at [member target].
@export var singleton: StringName = &""
@export var property: String = ""
@export var mode: Mode = Mode.SET
@export var value: Variant = 1.0


func get_key() -> String:
	if property == "":
		return ""
	return "%s::%s" % [singleton if singleton != &"" else str(target), property]


func describe() -> String:
	return "%s %s %s %s" % [singleton if singleton != &"" else target, property, ["=", "x", "at most", "at least"][mode], value]


func resolve(governor: Node) -> Object:
	if singleton != &"":
		return Engine.get_singleton(singleton) if Engine.has_singleton(singleton) else null
	if target.is_empty():
		return null
	return governor.get_node_or_null(target)


func read(governor: Node) -> Variant:
	var obj := resolve(governor)
	if obj == null or property == "":
		return null
	return obj.get_indexed(NodePath(property))


func write(governor: Node, new_value: Variant) -> void:
	var obj := resolve(governor)
	if obj != null:
		obj.set_indexed(NodePath(property), new_value)


func target_value(baseline: Variant) -> Variant:
	return apply_mode(mode, baseline, value)


func problem(governor: Node) -> String:
	if property == "":
		return "no property set"
	if resolve(governor) == null:
		return "target %s not found" % (singleton if singleton != &"" else target)
	if read(governor) == null:
		return "property %s not found on %s" % [property, target]
	return ""


## Shared by the value and the group reaction.
static func apply_mode(p_mode: int, baseline: Variant, p_value: Variant) -> Variant:
	match p_mode:
		Mode.SET:
			return p_value
		Mode.SCALE:
			if baseline is int and (p_value is float or p_value is int):
				return int(roundf(float(baseline) * float(p_value)))
			if baseline is float and (p_value is float or p_value is int):
				return baseline * float(p_value)
			if (baseline is Vector2 or baseline is Vector3 or baseline is Color) and (p_value is float or p_value is int):
				return baseline * float(p_value)
			return baseline
		Mode.LIMIT_MAX:
			if (baseline is int or baseline is float) and (p_value is int or p_value is float):
				var m: float = minf(float(baseline), float(p_value))
				return int(m) if baseline is int else m
			return baseline
		Mode.LIMIT_MIN:
			if (baseline is int or baseline is float) and (p_value is int or p_value is float):
				var m2: float = maxf(float(baseline), float(p_value))
				return int(m2) if baseline is int else m2
			return baseline
	return baseline
