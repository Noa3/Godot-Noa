@tool
class_name TextureGraphNodeProxy
extends RefCounted
## Shows the parameters of one generator node as ordinary properties, so the editor's Inspector
## (or the graph editor's inspector panel) can edit them: ranges, enums, colours, gradients, curves.
## Reading and writing go straight to the generator; `edited` tells the graph editor to redraw previews.

signal edited
## A parameter got a new value: both values are in the serialized form (see MMType.serialize_value),
## so the editor can put the change on its undo stack and give it back later.
signal value_changed(parameter : String, old_value : Variant, new_value : Variant)

var generator : MMGenBase
var _defs : Array = []
var _gradients : Dictionary = {}   # name -> Gradient (kept so the inspector can edit it in place)
var _curves : Dictionary = {}      # name -> Curve
var _widget_of : Dictionary = {}   # property name -> parameter name of the generator (only with labels)


## With [param use_labels] the properties are called like the parameters' labels (the exposed parameters of a
## graph have names such as "param0" but labels such as "Rust amount"); changes still use the parameter names.
func _init(gen : MMGenBase = null, use_labels : bool = false) -> void:
	generator = gen
	if gen != null:
		_defs = gen.get_parameter_defs()
		if use_labels:
			for i in _defs.size():
				var d : Dictionary = _defs[i].duplicate()
				var property : String = String(d.get("label", d.name)).replace("/", "-")
				while _widget_of.has(property):
					property += " "
				_widget_of[property] = d.name
				d.name = property
				_defs[i] = d


## Sets a parameter on the generator and reports the change.
func _apply(property : String, value : Variant) -> void:
	var parameter : String = _widget_of.get(property, property)
	var old_value : Variant = MMType.serialize_value(generator.get_parameter(parameter))
	generator.set_parameter(parameter, value)
	var new_value : Variant = MMType.serialize_value(generator.get_parameter(parameter))
	if typeof(old_value) != typeof(new_value) or old_value != new_value:
		value_changed.emit(parameter, old_value, new_value)

## Forget the cached Gradient/Curve objects (after the parameters were changed from outside, for example by undo).
func reload() -> void:
	_gradients.clear()
	_curves.clear()

func get_node_title() -> String:
	return generator.get_type_name() if generator != null else ""

func _find_def(property : String) -> Dictionary:
	for d in _defs:
		if d.name == property:
			return d
	return {}

func _label(d : Dictionary) -> String:
	return d.get("label", "") if d.get("label", "") != "" else String(d.name).capitalize()

func _get_property_list() -> Array[Dictionary]:
	var list : Array[Dictionary] = []
	for d in _defs:
		var p : Dictionary = { name = d.name, type = TYPE_NIL, hint = PROPERTY_HINT_NONE, hint_string = "", usage = PROPERTY_USAGE_DEFAULT }
		match d.get("type", ""):
			"float":
				p.type = TYPE_FLOAT
				p.hint = PROPERTY_HINT_RANGE
				p.hint_string = "%s,%s,%s,or_less,or_greater" % [str(d.get("min", 0.0)), str(d.get("max", 1.0)), str(d.get("step", 0.01))] if d.get("control", "None") == "None" else "%s,%s,%s" % [str(d.get("min", 0.0)), str(d.get("max", 1.0)), str(d.get("step", 0.01))]
			"size":
				p.type = TYPE_INT
				p.hint = PROPERTY_HINT_ENUM
				var names : Array = []
				for i in range(int(d.get("first", 0)), int(d.get("last", 0)) + 1):
					names.push_back("%d:%d" % [1 << i, i])
				p.hint_string = ",".join(names)
			"enum":
				p.type = TYPE_INT
				p.hint = PROPERTY_HINT_ENUM
				var items : Array = []
				for i in d.get("values", []).size():
					items.push_back("%s:%d" % [str(d.values[i].name), i])
				p.hint_string = ",".join(items)
			"boolean":
				p.type = TYPE_BOOL
			"color":
				p.type = TYPE_COLOR
			"gradient":
				p.type = TYPE_OBJECT
				p.hint = PROPERTY_HINT_RESOURCE_TYPE
				p.hint_string = "Gradient"
			"curve":
				p.type = TYPE_OBJECT
				p.hint = PROPERTY_HINT_RESOURCE_TYPE
				p.hint_string = "Curve"
			"string":
				p.type = TYPE_STRING
			"image_path":   # Texture Input: a picture of the project
				p.type = TYPE_STRING
				p.hint = PROPERTY_HINT_FILE
				p.hint_string = "*.png,*.jpg,*.jpeg,*.webp,*.tga,*.bmp"
			_:
				continue   # polygons, splines, pixel editors ...: not editable here yet
		list.push_back(p)
	return list

func _property_can_revert(property : StringName) -> bool:
	return not _find_def(String(property)).is_empty() and _find_def(String(property)).has("default")

func _property_get_revert(property : StringName) -> Variant:
	var d : Dictionary = _find_def(String(property))
	match d.get("type", ""):
		"float", "size", "string", "image_path": return d.get("default")
		"enum": return int(d.get("default", 0))
		"boolean": return bool(d.get("default", false))
		"color":
			var c = d.get("default")
			return Color(c.r, c.g, c.b, c.a) if c is Dictionary else Color.WHITE
	return null

func _get(property : StringName) -> Variant:
	var name : String = String(property)
	var d : Dictionary = _find_def(name)
	if d.is_empty():
		return null
	var value = generator.get_parameter(_widget_of.get(name, name))
	match d.type:
		"float":
			return float(value) if (value is float or value is int) else float(d.get("default", 0.0))
		"size", "enum":
			return int(value) if (value is float or value is int) else 0
		"boolean":
			return bool(value) if (value is float or value is int or value is bool) else false
		"color":
			return value if value is Color else Color.WHITE
		"string", "image_path":
			return str(value) if value != null else ""
		"gradient":
			if value is MMGradient:
				if not _gradients.has(name):
					var g : Gradient = Gradient.new()
					_to_godot_gradient(value, g)
					_gradients[name] = g
					g.changed.connect(_gradient_changed.bind(name))
				return _gradients[name]
			return null
		"curve":
			if value is MMCurve:
				if not _curves.has(name):
					var c : Curve = Curve.new()
					_to_godot_curve(value, c)
					_curves[name] = c
					c.changed.connect(_curve_changed.bind(name))
				return _curves[name]
			return null
	return null

func _set(property : StringName, value : Variant) -> bool:
	var name : String = String(property)
	var d : Dictionary = _find_def(name)
	if d.is_empty():
		return false
	match d.type:
		"float", "size", "enum":
			_apply(name, float(value))
		"boolean":
			_apply(name, 1.0 if value else 0.0)
		"color", "string", "image_path":
			_apply(name, value)
		"gradient":
			if value is Gradient:
				_gradients[name] = value
				if not value.changed.is_connected(_gradient_changed):
					value.changed.connect(_gradient_changed.bind(name))
				_gradient_changed(name)
			else:
				return false
		"curve":
			if value is Curve:
				_curves[name] = value
				if not value.changed.is_connected(_curve_changed):
					value.changed.connect(_curve_changed.bind(name))
				_curve_changed(name)
			else:
				return false
		_:
			return false
	edited.emit()
	return true

# Material Maker's gradient: points {v, c}, interpolation 0 constant, 1 linear, 2 smooth, 3 cubic.
static func _to_godot_gradient(source : MMGradient, target : Gradient) -> void:
	var sorted : Array = source.points.duplicate()
	sorted.sort_custom(func(a, b): return a.v < b.v)
	var offsets : PackedFloat32Array = PackedFloat32Array()
	var colors : PackedColorArray = PackedColorArray()
	for p in sorted:
		offsets.push_back(clampf(p.v, 0.0, 1.0))
		colors.push_back(p.c)
	target.offsets = offsets
	target.colors = colors
	match source.interpolation:
		MMGradient.Interpolation.CONSTANT: target.interpolation_mode = Gradient.GRADIENT_INTERPOLATE_CONSTANT
		MMGradient.Interpolation.CUBIC, MMGradient.Interpolation.SMOOTHSTEP: target.interpolation_mode = Gradient.GRADIENT_INTERPOLATE_CUBIC
		_: target.interpolation_mode = Gradient.GRADIENT_INTERPOLATE_LINEAR

func _gradient_changed(name : String) -> void:
	var g : Gradient = _gradients[name]
	var m : MMGradient = MMGradient.new()
	m.clear()
	for i in g.get_point_count():
		m.add_point(g.get_offset(i), g.get_color(i))
	match g.interpolation_mode:
		Gradient.GRADIENT_INTERPOLATE_CONSTANT: m.interpolation = MMGradient.Interpolation.CONSTANT
		Gradient.GRADIENT_INTERPOLATE_CUBIC: m.interpolation = MMGradient.Interpolation.SMOOTHSTEP
		_: m.interpolation = MMGradient.Interpolation.LINEAR
	_apply(name, m)
	edited.emit()

# Material Maker's curve points carry x, y and the slopes ls and rs; Godot's carry the same slopes.
static func _to_godot_curve(source : MMCurve, target : Curve) -> void:
	target.clear_points()
	for p in source.points:
		target.add_point(Vector2(p.p.x, p.p.y), p.ls, p.rs)

func _curve_changed(name : String) -> void:
	var c : Curve = _curves[name]
	var m : MMCurve = MMCurve.new()
	m.clear()
	for i in c.point_count:
		var pos : Vector2 = c.get_point_position(i)
		m.add_point(pos.x, pos.y, c.get_point_left_tangent(i), c.get_point_right_tangent(i))
	_apply(name, m)
	edited.emit()
