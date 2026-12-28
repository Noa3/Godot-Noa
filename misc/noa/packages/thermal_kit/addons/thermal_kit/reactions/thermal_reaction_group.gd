class_name ThermalReactionGroup
extends ThermalReaction
## Changes one property on every node of a group while the rule is active, for example the particle amount of all nodes in the
## group [code]heavy_effects[/code], or [code]visible[/code] of everything in [code]decoration[/code]. Nodes that join the group while
## the rule is active are changed too (at the next poll); nodes that leave the group keep what they have. When the rule ends,
## every node gets its own previous value back, unless the game changed it in the meantime.

@export var group: StringName = &""
@export var property: String = ""
@export var mode: ThermalReactionProperty.Mode = ThermalReactionProperty.Mode.SET
@export var value: Variant = 0.5

# instance id -> {"baseline": Variant, "set": Variant}
var _state: Dictionary = {}


func describe() -> String:
	return "group %s: %s %s %s" % [group, property, ["=", "x", "at most", "at least"][mode], value]


func problem(governor: Node) -> String:
	if group == &"" or property == "":
		return "no group or property set"
	if governor.get_tree().get_nodes_in_group(group).is_empty():
		return "no node is in the group %s right now" % group
	return ""


func apply(governor: Node) -> void:
	_state.clear()
	tick(governor)


func tick(governor: Node) -> void:
	if group == &"" or property == "":
		return
	for n in governor.get_tree().get_nodes_in_group(group):
		var id := n.get_instance_id()
		var current: Variant = n.get_indexed(NodePath(property))
		if current == null:
			continue
		var entry: Variant = _state.get(id)
		if entry != null and ThermalGovernor.values_match(current, entry["set"]):
			continue
		# New in the group, or changed by the game since we set it: what is there now is the baseline.
		var baseline: Variant = current
		var wanted := ThermalReactionProperty.apply_mode(mode, baseline, value)
		_state[id] = {"baseline": baseline, "set": wanted}
		if not ThermalGovernor.values_match(current, wanted):
			n.set_indexed(NodePath(property), wanted)


func restore(_governor: Node) -> void:
	for id in _state:
		var n := instance_from_id(id)
		if n == null or not is_instance_valid(n):
			continue
		var entry: Dictionary = _state[id]
		var current: Variant = n.get_indexed(NodePath(property))
		if ThermalGovernor.values_match(current, entry["set"]):
			n.set_indexed(NodePath(property), entry["baseline"])
	_state.clear()
