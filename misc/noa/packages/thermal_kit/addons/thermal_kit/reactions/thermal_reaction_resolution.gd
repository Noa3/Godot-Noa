class_name ThermalReactionResolution
extends ThermalReaction
## Lowers the 3D resolution of the main window while the rule is active. The biggest single lever against a hot GPU in 3D
## games, and the player sees it as a slightly softer picture, not as stutter. It works with every 3D scaling mode (bilinear,
## FSR 1, FSR 2, MetalFX); with FSR the softness is much less. 2D drawing and the user interface keep their full resolution.
##
## [b]Two ways, chosen at every poll:[/b]
## [br]- When [DynamicResolution] (a Godot-Noa module) is on, the reaction does not touch [member Viewport.scaling_3d_scale], because
## the dynamic resolution writes it every frame. It sets [member DynamicResolution.scale_cap] to the player's scale times
## [member factor] instead, so the dynamic resolution keeps working below that upper limit, and sets the cap back to 0 when
## the rule ends. If another system already set a cap, the lower one counts.
## [br]- Otherwise (the module is missing or off) it scales [member Viewport.scaling_3d_scale] of the main window itself, as before.
## Switching [DynamicResolution] on or off while the rule is active is handled: the old value is given back, the new way takes over.

const DYNAMIC_KEY := "DynamicResolution::scale_cap"
const VIEWPORT_KEY := "viewport::scaling_3d_scale"

## The new scale is the normal scale (the player's scale) times this.
@export_range(0.25, 1.0, 0.01) var factor: float = 0.85
## The scale never goes below this, whatever the factor says (and never above the normal scale).
@export_range(0.25, 1.0, 0.01) var minimum_scale: float = 0.5


## The DynamicResolution singleton while it is switched on, else null.
func _dynamic() -> Object:
	if not Engine.has_singleton("DynamicResolution"):
		return null
	var d := Engine.get_singleton("DynamicResolution")
	return d if d != null and d.get("enabled") == true else null


func _viewport_scale() -> float:
	var tree := Engine.get_main_loop() as SceneTree
	return tree.root.scaling_3d_scale if tree != null else 0.0


func get_key() -> String:
	return DYNAMIC_KEY if _dynamic() != null else VIEWPORT_KEY


func describe() -> String:
	return "3D resolution x%.2f (not below %.2f)%s" % [factor, minimum_scale, " via DynamicResolution.scale_cap" if _dynamic() != null else ""]


func read(governor: Node) -> Variant:
	return read_key(governor, get_key())


func write(governor: Node, value: Variant) -> void:
	write_key(governor, get_key(), value)


func read_key(governor: Node, key: String) -> Variant:
	if key == DYNAMIC_KEY:
		var d := Engine.get_singleton("DynamicResolution") if Engine.has_singleton("DynamicResolution") else null
		return d.get("scale_cap") if d != null else null
	return governor.get_tree().root.scaling_3d_scale


func write_key(governor: Node, key: String, value: Variant) -> void:
	if key == DYNAMIC_KEY:
		var d := Engine.get_singleton("DynamicResolution") if Engine.has_singleton("DynamicResolution") else null
		if d != null:
			d.set("scale_cap", value)
		return
	governor.get_tree().root.scaling_3d_scale = value


func target_value(baseline: Variant) -> Variant:
	var b: float = baseline
	var d := _dynamic()
	if d != null:
		# The baseline is the cap somebody else may have set (0 = none). The base for the factor is the player's scale.
		var base: float = d.call("get_user_scale")
		# The viewport is above the player's scale the dynamic resolution knows: somebody wrote it (the menu, or this reaction giving
		# the viewport scale back when the dynamic resolution was just switched on) and the dynamic resolution has not noticed yet.
		# It takes the new value as the player's scale at its next frame; a cap set before that would be computed from the old
		# scale and would stick. So wait one poll.
		if _viewport_scale() > base + 0.001:
			return baseline
		var cap := minf(base, maxf(minimum_scale, base * factor))
		return minf(cap, b) if b > 0.0 else cap
	return minf(b, maxf(minimum_scale, b * factor))
