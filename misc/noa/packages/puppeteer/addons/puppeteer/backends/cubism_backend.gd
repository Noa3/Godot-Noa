class_name PuppeteerCubismBackend
extends PuppeteerBackend
## Plays a Live2D Cubism model (".model3.json") through the community extension gd_cubism (class GDCubismUserModel), so
## the model shows up as a [PuppeteerFigure] with sliders in the Inspector, expressions, motions and hit areas like every
## other figure.
##
## Puppeteer contains nothing of Live2D. The extension has to be built by the developer with the Cubism Core library of
## Live2D's SDK, which the developer downloads from Live2D after agreeing to Live2D's terms (see the README). The class is
## looked up by name at run time, so this script loads and does nothing but report a reason when the extension is missing.
##
## Written against the public documentation of gd_cubism (class reference of GDCubismUserModel, GDCubismParameter,
## GDCubismPartOpacity). Not yet run against the real extension: see docs/godot-noa/PUPPETEER.md.

const EXTENSION_CLASS := "GDCubismUserModel"
const PARAMETER_MODE_FULL := 0 # plays motions, parameters cannot be set directly
const PARAMETER_MODE_NONE := 1 # parameters are set directly, no motions
const PROCESS_MANUAL := 2 # the figure calls advance() itself
const PRIORITY_FORCE := 3

## Tests (and tools) can make the model from something else than the extension: Callable() -> Node.
static var model_factory := Callable()

var _model: Node
var _host: Node2D
var _info := {}
var _display := {}
var _error := ""
var _params := {} # id -> PuppeteerParameter
var _param_list: Array = []
var _handles := {} # id -> GDCubismParameter
var _values := {} # id -> float, what the figure set last (put back when motions end)
var _parts := {} # id -> GDCubismPartOpacity
var _part_list: Array = []
var _motion_ids := PackedStringArray()
var _motion_info := {} # id -> {group, no, duration}
var _hit_ids := {} # shown id -> mesh id
var _playing := false
var _standard := {}


## true if models can be played: the extension is loaded (or a test factory is set).
static func is_available() -> bool:
	return model_factory.is_valid() or ClassDB.class_exists(EXTENSION_CLASS)


## What to tell the developer when the extension is missing.
static func missing_text() -> String:
	return ("Live2D Cubism models are played through the extension gd_cubism, which is not installed in this project "
			+ "(class %s not found). Build it with the Cubism Core of Live2D's SDK and put it in the project; the Puppeteer README says how." % EXTENSION_CLASS)


## Registers this backend under the name "cubism" (the figure does this by itself; kept so scripts can swap the factory).
static func register() -> void:
	PuppeteerFigure.backend_factories["cubism"] = func(_d: PuppeteerFigureData) -> PuppeteerBackend: return PuppeteerCubismBackend.new()


func get_backend_name() -> String:
	return "Live2D Cubism"


func get_error_text() -> String:
	return _error


func setup(host: Node2D, data: Resource) -> Error:
	_host = host
	var fig := data as PuppeteerFigureData
	var model_path := PuppeteerCubismFiles.resolve_model_path(fig.document, fig.source_path) if fig != null else ""
	if model_path.is_empty():
		_error = "The figure names no Live2D model (\"model\" in the .puppet file)."
		return ERR_FILE_NOT_FOUND
	_info = PuppeteerCubismFiles.read_model(model_path)
	if not _info["ok"]:
		_error = _info["error"]
		return ERR_FILE_CORRUPT
	if not _info["missing"].is_empty():
		_error = "The model refers to files that are not there: %s." % ", ".join(PackedStringArray(_info["missing"]))
		return ERR_FILE_NOT_FOUND
	if not is_available():
		_error = missing_text()
		return ERR_UNAVAILABLE
	var made: Variant = model_factory.call() if model_factory.is_valid() else ClassDB.instantiate(EXTENSION_CLASS)
	if not (made is Node):
		_error = "The extension did not make a model node."
		return ERR_CANT_CREATE
	_model = made
	if not (_model is CanvasItem):
		_model.free()
		_model = null
		_error = "%s is not a 2D node in this version of the extension; update gd_cubism." % EXTENSION_CLASS
		return ERR_UNAVAILABLE
	_model.name = "CubismModel"
	_model.set("playback_process_mode", PROCESS_MANUAL)
	_model.set("parameter_mode", PARAMETER_MODE_NONE)
	host.add_child(_model)
	_model.set("assets", model_path)
	_handles.clear()
	_collect_parameters()
	_collect_parts()
	if _param_list.is_empty():
		var moc := ""
		if _model.has_method("csm_get_moc_version"):
			moc = " (moc3 version code %d, newest this build reads: %d)" % [int(_model.call("csm_get_moc_version")), int(_model.call("csm_get_latest_moc_version")) if _model.has_method("csm_get_latest_moc_version") else -1]
		_error = "The extension could not load %s%s. The Cubism Core it was built with may be older than the model." % [model_path.get_file(), moc]
		teardown()
		return ERR_FILE_CORRUPT
	_collect_motions()
	_collect_hit_areas()
	_build_standard()
	if _model.has_signal("motion_finished"):
		_model.connect("motion_finished", _on_motion_finished)
	return OK


func teardown() -> void:
	if _model != null and is_instance_valid(_model):
		if _model.has_signal("motion_finished") and _model.is_connected("motion_finished", _on_motion_finished):
			_model.disconnect("motion_finished", _on_motion_finished)
		if _model.get_parent() != null:
			_model.get_parent().remove_child(_model)
		_model.free()
	_model = null
	_handles.clear()
	_parts.clear()
	_param_list = []
	_part_list = []
	_params.clear()


# ---------------------------------------------------------------------------------------------------------------
# Parameters and parts

func _collect_parameters() -> void:
	_param_list = []
	_params.clear()
	_values.clear()
	_display = PuppeteerCubismFiles.read_display_info(_info)
	for h: Variant in _model.call("get_parameters"):
		var id := String(h.get("id"))
		var shown: Dictionary = _display["parameters"].get(id, {})
		var p := PuppeteerParameter.new(id, float(h.get("minimum_value")), float(h.get("maximum_value")), float(h.get("default_value")),
				String(shown.get("group", "")), String(shown.get("name", "")))
		_param_list.append(p)
		_params[id] = p
		_handles[id] = h
		_values[id] = p.default_value


func _collect_parts() -> void:
	_part_list = []
	_parts.clear()
	for h: Variant in _model.call("get_part_opacities"):
		var id := String(h.get("id"))
		_parts[id] = h
		_part_list.append({"id": id, "name": String(_display["parts"].get(id, id))})


func get_parameters() -> Array:
	return _param_list


func has_parameter(id: String) -> bool:
	return _params.has(id)


func get_parameter(id: String) -> float:
	if not _handles.has(id):
		return 0.0
	return float(_handles[id].get("value"))


func set_parameter(id: String, value: float) -> void:
	if not _handles.has(id):
		return
	var v: float = (_params[id] as PuppeteerParameter).clamp_value(value)
	_values[id] = v
	if not _playing:
		_handles[id].set("value", v)


func get_parts() -> Array:
	return _part_list


func get_part_opacity(id: String) -> float:
	return float(_parts[id].get("value")) if _parts.has(id) else 1.0


func set_part_opacity(id: String, value: float) -> void:
	if _parts.has(id):
		_parts[id].set("value", clampf(value, 0.0, 1.0))


# ---------------------------------------------------------------------------------------------------------------
# Expressions and motions

func get_expressions() -> PackedStringArray:
	var out := PackedStringArray()
	if _model == null:
		return out
	for e: Variant in _model.call("get_expressions"):
		if e is Dictionary:
			out.append(String((e as Dictionary).get("id", (e as Dictionary).get("name", ""))))
		else:
			out.append(String(e))
	return out


func set_expression(id: String) -> void:
	if _model == null:
		return
	if id.is_empty():
		_model.call("stop_expression")
	else:
		_model.call("start_expression", id)


func _collect_motions() -> void:
	_motion_ids = PackedStringArray()
	_motion_info.clear()
	var counts: Dictionary = _model.call("get_motions")
	for group: String in counts:
		var from_file: Array = _info["motions"].get(group, [])
		for no in int(counts[group]):
			var id := "%s/%d" % [group, no]
			_motion_ids.append(id)
			_motion_info[id] = {"group": group, "no": no, "duration": float(from_file[no]["duration"]) if no < from_file.size() else -1.0}


func get_motions() -> PackedStringArray:
	return _motion_ids


## [param id] is "Group/Number" as listed by [method get_motions]. Returns the length in seconds, -1 if unknown or not found.
func play_motion(id: String, loop := false) -> float:
	if _model == null or not _motion_info.has(id):
		return -1.0
	var m: Dictionary = _motion_info[id]
	_model.set("parameter_mode", PARAMETER_MODE_FULL)
	_playing = true
	_model.call("start_motion_loop", m["group"], m["no"], PRIORITY_FORCE, loop, true)
	return m["duration"]


func stop_motion() -> void:
	if _model == null:
		return
	if _playing:
		_model.call("stop_motion")
	_end_motion()


func is_motion_playing() -> bool:
	return _playing


func _on_motion_finished(_a: Variant = null) -> void:
	_end_motion()


## Back to direct control: the sliders show again what the figure had set.
func _end_motion() -> void:
	if not _playing:
		return
	_playing = false
	if _model == null:
		return
	_model.set("parameter_mode", PARAMETER_MODE_NONE)
	for id: String in _values:
		if _handles.has(id):
			_handles[id].set("value", _values[id])


# ---------------------------------------------------------------------------------------------------------------
# Hit areas, size, time

func _collect_hit_areas() -> void:
	_hit_ids.clear()
	var names := {}
	for h: Dictionary in _info["hit_areas"]:
		names[h["id"]] = h["name"]
	for h: Variant in _model.call("get_hit_areas"):
		if not (h is Dictionary):
			continue
		var mesh_id := String((h as Dictionary).get("id", ""))
		var shown := String((h as Dictionary).get("name", names.get(mesh_id, mesh_id)))
		_hit_ids[shown if not shown.is_empty() else mesh_id] = mesh_id


func get_hit_areas() -> PackedStringArray:
	return PackedStringArray(_hit_ids.keys())


## The area whose mesh box holds [param point] (the box of the mesh, not its outline), the one drawn on top if several do.
func get_hit_area_at(point: Vector2) -> String:
	if _model == null or _hit_ids.is_empty():
		return ""
	var meshes: Dictionary = _model.call("get_meshes")
	var local := (_model as Node2D).transform.affine_inverse() * point if _model is Node2D else point
	var found := ""
	for shown: String in _hit_ids:
		var mesh: Variant = meshes.get(_hit_ids[shown])
		if mesh is Mesh:
			var box: AABB = (mesh as Mesh).get_aabb()
			if Rect2(box.position.x, box.position.y, box.size.x, box.size.y).has_point(local):
				found = shown
	return found


## The picture's box: the union of the mesh boxes, or the canvas the model reports when it gives no meshes.
func get_rect() -> Rect2:
	if _model == null:
		return Rect2()
	var box := Rect2()
	var first := true
	var meshes: Variant = _model.call("get_meshes") if _model.has_method("get_meshes") else {}
	for key: Variant in meshes:
		var mesh: Variant = (meshes as Dictionary)[key]
		if mesh is Mesh:
			var b: AABB = (mesh as Mesh).get_aabb()
			var r := Rect2(b.position.x, b.position.y, b.size.x, b.size.y)
			box = r if first else box.merge(r)
			first = false
	if first and _model.has_method("get_canvas_info"):
		var canvas: Dictionary = _model.call("get_canvas_info")
		var size: Vector2 = canvas.get("size_in_pixels", Vector2.ZERO)
		box = Rect2(-size * 0.5, size)
	if _model is Node2D:
		box = (_model as Node2D).transform * box
	return box


func advance(delta: float) -> void:
	if _model != null:
		_model.call("advance", maxf(delta, 0.0))


func get_standard_parameters() -> Dictionary:
	return _standard


func _build_standard() -> void:
	_standard.clear()
	for key: String in PuppeteerCubismFiles.STANDARD_IDS:
		if _params.has(PuppeteerCubismFiles.STANDARD_IDS[key]):
			_standard[key] = PuppeteerCubismFiles.STANDARD_IDS[key]
	var lip: Array = _info["lipsync_ids"]
	if not lip.is_empty() and _params.has(String(lip[0])):
		_standard["mouth_open"] = String(lip[0])
	var blink: Array = _info["blink_ids"]
	if blink.size() >= 2 and _params.has(String(blink[0])) and _params.has(String(blink[1])):
		_standard["eye_open_left"] = String(blink[0])
		_standard["eye_open_right"] = String(blink[1])


func get_info() -> Dictionary:
	var out := {"backend": "Live2D Cubism", "model": _info.get("path", ""), "moc": _info.get("moc", ""),
			"parameters": _param_list.size(), "parts": _part_list.size(), "motions": _motion_ids.size(), "hit_areas": _hit_ids.size()}
	if _model != null:
		if _model.has_method("csm_get_version"):
			out["cubism_core"] = _model.call("csm_get_version")
		if _model.has_method("csm_get_moc_version"):
			out["moc_version"] = _model.call("csm_get_moc_version")
	return out
