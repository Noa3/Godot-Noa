class_name ThermalReactionResolution
extends ThermalReaction
## Lowers the 3D resolution of the main window ([member Viewport.scaling_3d_scale]) while the rule is active. The
## biggest single lever against a hot GPU in 3D games, and the player sees it as a slightly softer picture, not as stutter.
## It works with every 3D scaling mode (bilinear, FSR 1, FSR 2, MetalFX); with FSR the softness is much less.
## 2D drawing and the user interface keep their full resolution.

## The new scale is the normal scale times this.
@export_range(0.25, 1.0, 0.01) var factor: float = 0.85
## The scale never goes below this, whatever the factor says (and never above the normal scale).
@export_range(0.25, 1.0, 0.01) var minimum_scale: float = 0.5


func get_key() -> String:
	return "viewport::scaling_3d_scale"


func describe() -> String:
	return "3D resolution x%.2f (not below %.2f)" % [factor, minimum_scale]


func read(governor: Node) -> Variant:
	return governor.get_tree().root.scaling_3d_scale


func write(governor: Node, value: Variant) -> void:
	governor.get_tree().root.scaling_3d_scale = value


func target_value(baseline: Variant) -> Variant:
	var b: float = baseline
	return minf(b, maxf(minimum_scale, b * factor))
