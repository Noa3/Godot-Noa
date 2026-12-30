@tool
extends EditorPlugin
## Adds the project setting physics_kit/pixels_per_meter (the unit the kit's forces, speeds and
## densities are given in) when the plugin is enabled. The nodes are global classes and work
## without the plugin; it only makes the setting visible.


func _enable_plugin() -> void:
	if not ProjectSettings.has_setting(PhysicsUnits.SETTING):
		ProjectSettings.set_setting(PhysicsUnits.SETTING, PhysicsUnits.DEFAULT_PIXELS_PER_METER)
	ProjectSettings.set_initial_value(PhysicsUnits.SETTING, PhysicsUnits.DEFAULT_PIXELS_PER_METER)
	ProjectSettings.add_property_info({
		"name": PhysicsUnits.SETTING,
		"type": TYPE_FLOAT,
		"hint": PROPERTY_HINT_RANGE,
		"hint_string": "0.01,10000,0.01,or_greater",
	})
	ProjectSettings.save()
