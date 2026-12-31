extends Node2D
## A stand-in for gd_cubism's GDCubismUserModel, written from its public class reference, for the tests only. It has the same
## properties, methods and signals the backend uses, and none of Live2D's code: it does not read a .moc3 file, it makes a few
## sliders, parts, meshes and one motion up. What the real extension does with parameters while a motion plays is NOT known
## here; the stub assumes direct writes are overruled in FULL_PARAMETER mode (the class reference says that mode disables
## parameter control).

signal motion_event(value: String)
signal motion_finished()

class Value extends RefCounted:
	var id := ""
	var value := 0.0
	var minimum_value := 0.0
	var maximum_value := 1.0
	var default_value := 0.0

var assets := "":
	set(v):
		assets = v
		_load()
var parameter_mode := 0
var playback_process_mode := 1
var loaded := false
var expression := ""
var motion_time := -1.0
var motion_length := 0.0
var motion_loop := false
var advanced := 0.0
var _params: Array = []
var _parts: Array = []


func _load() -> void:
	_params.clear()
	_parts.clear()
	if not FileAccess.file_exists(assets) or assets.get_file().begins_with("broken"):
		loaded = false
		return
	loaded = true
	for spec: Array in [["ParamAngleX", -30.0, 30.0, 0.0], ["ParamEyeLOpen", 0.0, 1.0, 1.0], ["ParamEyeROpen", 0.0, 1.0, 1.0],
			["ParamMouthOpenY", 0.0, 1.0, 0.0], ["ParamBreath", 0.0, 1.0, 0.0]]:
		var v := Value.new()
		v.id = spec[0]
		v.minimum_value = spec[1]
		v.maximum_value = spec[2]
		v.default_value = spec[3]
		v.value = spec[3]
		_params.append(v)
	for id in ["PartCore", "PartHair"]:
		var p := Value.new()
		p.id = id
		p.value = 1.0
		_parts.append(p)


func get_parameters() -> Array:
	return _params


func get_part_opacities() -> Array:
	return _parts


func get_expressions() -> Array:
	return ["smile", "angry"] if loaded else []


func start_expression(id: String) -> void:
	expression = id


func stop_expression() -> void:
	expression = ""


func get_motions() -> Dictionary:
	return {"Idle": 2, "Tap": 1} if loaded else {}


func start_motion_loop(_group: String, _no: int, _priority: int, loop: bool, _fade: bool) -> Object:
	motion_time = 0.0
	motion_length = 3.0
	motion_loop = loop
	return null


func stop_motion() -> void:
	motion_time = -1.0


func get_hit_areas() -> Array:
	return [{"id": "HitAreaHead", "name": "Head"}] if loaded else []


func get_meshes() -> Dictionary:
	var mesh := ArrayMesh.new()
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = PackedVector3Array([Vector3(-50, -120, 0), Vector3(50, -120, 0), Vector3(0, -20, 0)])
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	var body := ArrayMesh.new()
	arrays[Mesh.ARRAY_VERTEX] = PackedVector3Array([Vector3(-80, -20, 0), Vector3(80, -20, 0), Vector3(0, 200, 0)])
	body.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return {"HitAreaHead": mesh, "Body": body}


func get_canvas_info() -> Dictionary:
	return {"size_in_pixels": Vector2(400, 600), "origin_in_pixels": Vector2(200, 300), "pixels_per_unit": 100.0}


func csm_get_version() -> Dictionary:
	return {"version": 0, "major": 0, "minor": 0, "patch": 0}


func csm_get_moc_version() -> int:
	return 5


func csm_get_latest_moc_version() -> int:
	return 5


func advance(delta: float) -> void:
	advanced += delta
	if motion_time >= 0.0:
		motion_time += delta
		if motion_time >= motion_length:
			if motion_loop:
				motion_time = fposmod(motion_time, motion_length)
			else:
				motion_time = -1.0
				motion_finished.emit()
