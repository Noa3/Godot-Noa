@tool
class_name SplinePath3D
extends Path3D
## A [Path3D] with the extras a road or fence needs: a tangent mode and a width for every point, snapping to a grid or
## to the ground, inserting and subdividing, and reversing. It is still a normal Path3D with a normal Curve3D, so
## Godot's own point tools (add, move, handles, tilt) work on it, and everything that reads a Path3D reads this too.
##
## The per-point data lives in [member point_modes] and [member point_widths], one entry per curve point. They follow
## the curve when points are inserted or removed. A [SplineMesh3D] below this node multiplies its width by
## [method get_width_scale].
##
## Tangent modes: [b]Free[/b] leaves both handles alone, [b]Aligned[/b] keeps them on one line (the other handle turns
## with the one you drag), [b]Mirrored[/b] also makes them equally long, [b]Smooth[/b] computes both from the
## neighboring points (no handles to drag), [b]Linear[/b] has no handles (a corner).

enum TangentMode {
	FREE,
	ALIGNED,
	MIRRORED,
	SMOOTH,
	LINEAR,
}

## Tangent mode of every point, in the order of the curve's points. Missing entries count as [member default_mode].
@export_enum("Free", "Aligned", "Mirrored", "Smooth", "Linear") var point_modes: Array[int] = []:
	set(value):
		point_modes = value
		_data_changed()
## Width factor of every point (1 = the profile's own width). A [SplineMesh3D] blends it smoothly between points.
@export var point_widths := PackedFloat32Array():
	set(value):
		point_widths = value
		_data_changed()
@export_group("New points")
## Mode that points get when they are added with Godot's Path3D tools.
@export var default_mode := TangentMode.SMOOTH:
	set(value):
		default_mode = value
@export_group("Snapping")
## Moved points snap to this grid (local meters). 0 switches it off.
@export_range(0.0, 100.0, 0.01, "or_greater", "suffix:m") var snap_grid := 0.0
## Moved points are put on the ground (see the ground settings below). Heights come from the physics world or from a
## node with get_height_at(Vector3).
@export var snap_to_ground := false
@export var ground_mode := SplineGround.Mode.RAYCAST
@export_flags_3d_physics var ground_mask := 1
@export var ground_node: NodePath
## Height above the ground that snapped points get.
@export_range(-10.0, 10.0, 0.01, "or_greater", "or_less", "suffix:m") var ground_offset := 0.0

var _busy := false
var _cache_positions := PackedVector3Array()
var _cache_in := PackedVector3Array()
var _cache_out := PackedVector3Array()
var _cache_valid := false
var _point_offsets := PackedFloat32Array()
var _offsets_valid := false


func _ready() -> void:
	if not curve_changed.is_connected(_on_curve_changed):
		curve_changed.connect(_on_curve_changed)
	_on_curve_changed()


## Number of points of the curve.
func get_point_count() -> int:
	return curve.point_count if curve != null else 0


func get_point_mode(index: int) -> TangentMode:
	if index >= 0 and index < point_modes.size():
		return point_modes[index] as TangentMode
	return default_mode


## Sets the tangent mode of one point and applies it (Smooth and Linear move the handles, Mirrored and Aligned adjust
## the in handle to the out handle).
func set_point_mode(index: int, mode: TangentMode) -> void:
	if curve == null or index < 0 or index >= curve.point_count:
		return
	_fit_arrays()
	point_modes[index] = mode
	_busy = true
	if mode == TangentMode.MIRRORED or mode == TangentMode.ALIGNED:
		_enforce_handle(index, true)
	_apply_automatic_modes()
	_store_cache()
	_busy = false
	_emit_changed()


func get_point_width(index: int) -> float:
	if index >= 0 and index < point_widths.size():
		return point_widths[index]
	return 1.0


func set_point_width(index: int, width: float) -> void:
	if curve == null or index < 0 or index >= curve.point_count:
		return
	_fit_arrays()
	point_widths[index] = maxf(width, 0.0)
	_emit_changed()


## Sets the mode of all points.
func set_all_modes(mode: TangentMode) -> void:
	if curve == null:
		return
	_fit_arrays()
	for i in curve.point_count:
		point_modes[i] = mode
	_busy = true
	if mode == TangentMode.MIRRORED or mode == TangentMode.ALIGNED:
		for i in curve.point_count:
			_enforce_handle(i, true)
	_apply_automatic_modes()
	_store_cache()
	_busy = false
	_emit_changed()


## The width factor at a distance along the curve (meters), blended smoothly between the points.
func get_width_scale(offset: float) -> float:
	if curve == null or curve.point_count == 0:
		return 1.0
	_fit_arrays()
	_update_offsets()
	var n := curve.point_count
	if n == 1:
		return point_widths[0]
	if offset <= _point_offsets[0]:
		return point_widths[0]
	for i in n - 1:
		var a := _point_offsets[i]
		var b := _point_offsets[i + 1]
		if offset <= b:
			var t := 0.0 if b <= a else (offset - a) / (b - a)
			t = t * t * (3.0 - 2.0 * t)
			return lerpf(point_widths[i], point_widths[i + 1], t)
	return point_widths[n - 1]


## Everything that defines the path as a Dictionary, to put back with [method restore] (for undo).
func snapshot() -> Dictionary:
	var state := {"positions": PackedVector3Array(), "ins": PackedVector3Array(), "outs": PackedVector3Array(),
		"tilts": PackedFloat32Array(), "closed": false, "modes": point_modes.duplicate(), "widths": point_widths.duplicate()}
	if curve == null:
		return state
	for i in curve.point_count:
		state["positions"].push_back(curve.get_point_position(i))
		state["ins"].push_back(curve.get_point_in(i))
		state["outs"].push_back(curve.get_point_out(i))
		state["tilts"].push_back(curve.get_point_tilt(i))
	state["closed"] = curve.closed
	return state


func restore(state: Dictionary) -> void:
	if curve == null:
		curve = Curve3D.new()
	_busy = true
	curve.clear_points()
	var positions: PackedVector3Array = state["positions"]
	for i in positions.size():
		curve.add_point(positions[i], state["ins"][i], state["outs"][i])
		curve.set_point_tilt(i, state["tilts"][i])
	curve.closed = state["closed"]
	point_modes = state["modes"].duplicate()
	point_widths = state["widths"].duplicate()
	_store_cache()
	_busy = false
	_emit_changed()


## Adds a point at the end of the curve (in this node's space) and returns its index. The new point gets
## [member default_mode] and the width of the last point. With [param min_distance] above 0 nothing is added while the
## position is closer than that to the last point (so a moving object can call this every frame).
func append_point(local_position: Vector3, min_distance := 0.0) -> int:
	if curve == null:
		curve = Curve3D.new()
	var n := curve.point_count
	if n > 0 and min_distance > 0.0 and curve.get_point_position(n - 1).distance_to(local_position) < min_distance:
		return -1
	curve.add_point(local_position)
	return curve.point_count - 1


## Removes the points that lie before [param meters] along the curve, keeping at least two (the tail of a snake or a
## trail). The curve starts at the first kept point afterwards.
func trim_start(meters: float) -> int:
	if curve == null or curve.point_count <= 2:
		return 0
	_update_offsets()
	var removed := 0
	while curve.point_count > 2 and _point_offsets.size() > 1 and _point_offsets[1] <= meters:
		curve.remove_point(0)
		_update_offsets()
		removed += 1
	return removed


## Adds a point at a distance along the curve without changing the curve's shape. Returns its index.
func insert_point_at_offset(offset: float) -> int:
	if curve == null or curve.point_count < 2:
		return -1
	_fit_arrays()
	_update_offsets()
	var n := curve.point_count
	var last_segment := n - 1 if not curve.closed else n
	var length := curve.get_baked_length()
	offset = clampf(offset, 0.0, length)
	var k := 0
	for i in last_segment:
		var end_offset := _point_offsets[i + 1] if i + 1 < n else length
		k = i
		if offset <= end_offset:
			break
	var next := (k + 1) % n
	var a := _point_offsets[k]
	var b := _point_offsets[k + 1] if k + 1 < n else length
	var t := clampf(0.5 if b <= a else (offset - a) / (b - a), 0.02, 0.98)
	var p0 := curve.get_point_position(k)
	var p1 := p0 + curve.get_point_out(k)
	var p3 := curve.get_point_position(next)
	var p2 := p3 + curve.get_point_in(next)
	var q0 := p0.lerp(p1, t)
	var q1 := p1.lerp(p2, t)
	var q2 := p2.lerp(p3, t)
	var r0 := q0.lerp(q1, t)
	var r1 := q1.lerp(q2, t)
	var s := r0.lerp(r1, t)
	var width := lerpf(point_widths[k], point_widths[next], t)
	var tilt := lerpf(curve.get_point_tilt(k), curve.get_point_tilt(next), t)
	_busy = true
	curve.set_point_out(k, q0 - p0)
	curve.set_point_in(next, q2 - p3)
	curve.add_point(s, r0 - s, r1 - s, k + 1)
	curve.set_point_tilt(k + 1, tilt)
	point_modes.insert(k + 1, TangentMode.ALIGNED)
	point_widths.insert(k + 1, width)
	_store_cache()
	_busy = false
	_emit_changed()
	return k + 1


## Adds a point in the middle of every segment, which doubles the number of points and keeps the shape.
func subdivide() -> void:
	if curve == null or curve.point_count < 2:
		return
	var segments := curve.point_count - 1 if not curve.closed else curve.point_count
	_update_offsets()
	var offsets: Array[float] = []
	var length := curve.get_baked_length()
	for i in segments:
		var a := _point_offsets[i]
		var b := _point_offsets[i + 1] if i + 1 < curve.point_count else length
		offsets.push_back((a + b) * 0.5)
	for i in range(offsets.size() - 1, -1, -1):
		insert_point_at_offset(offsets[i])


## Turns the curve around: the last point becomes the first.
func reverse() -> void:
	if curve == null:
		return
	var state := snapshot()
	var n: int = state["positions"].size()
	var positions := PackedVector3Array()
	var ins := PackedVector3Array()
	var outs := PackedVector3Array()
	var tilts := PackedFloat32Array()
	var modes: Array[int] = []
	var widths := PackedFloat32Array()
	_fit_arrays()
	for i in range(n - 1, -1, -1):
		positions.push_back(state["positions"][i])
		ins.push_back(state["outs"][i])
		outs.push_back(state["ins"][i])
		tilts.push_back(-state["tilts"][i])
		modes.push_back(point_modes[i])
		widths.push_back(point_widths[i])
	restore({"positions": positions, "ins": ins, "outs": outs, "tilts": tilts, "closed": state["closed"], "modes": modes, "widths": widths})


## Moves every point onto the ground (needs a ground source, see the Snapping settings).
func snap_all_to_ground() -> void:
	if curve == null:
		return
	var ground := _make_ground()
	if ground == null:
		return
	_busy = true
	for i in curve.point_count:
		_snap_point_to_ground(i, ground)
	_apply_automatic_modes()
	_store_cache()
	_busy = false
	_emit_changed()


## Rounds every point to the grid.
func snap_all_to_grid() -> void:
	if curve == null or snap_grid <= 0.0:
		return
	_busy = true
	for i in curve.point_count:
		curve.set_point_position(i, curve.get_point_position(i).snapped(Vector3.ONE * snap_grid))
	_apply_automatic_modes()
	_store_cache()
	_busy = false
	_emit_changed()


# ---- Following the curve ------------------------------------------------------------------------------------------


func _data_changed() -> void:
	if is_inside_tree():
		_emit_changed()


func _emit_changed() -> void:
	_offsets_valid = false
	if is_inside_tree():
		update_gizmos()
	var was_busy := _busy
	_busy = true
	curve_changed.emit()
	_busy = was_busy


func _fit_arrays() -> void:
	var n := curve.point_count if curve != null else 0
	while point_modes.size() < n:
		point_modes.push_back(default_mode)
	while point_widths.size() < n:
		point_widths.push_back(1.0)
	if point_modes.size() > n:
		point_modes.resize(n)
	if point_widths.size() > n:
		point_widths.resize(n)


func _on_curve_changed() -> void:
	if _busy or curve == null:
		return
	_busy = true
	_offsets_valid = false
	_sync()
	_busy = false


func _store_cache() -> void:
	_cache_positions.resize(curve.point_count)
	_cache_in.resize(curve.point_count)
	_cache_out.resize(curve.point_count)
	for i in curve.point_count:
		_cache_positions[i] = curve.get_point_position(i)
		_cache_in[i] = curve.get_point_in(i)
		_cache_out[i] = curve.get_point_out(i)
	_cache_valid = true
	_offsets_valid = false


func _sync() -> void:
	var n := curve.point_count
	if not _cache_valid:
		_fit_arrays()
		_apply_automatic_modes()
		_store_cache()
		return
	var old := _cache_positions.size()
	if n == old + 1:
		var at := old
		for i in old:
			if not curve.get_point_position(i).is_equal_approx(_cache_positions[i]):
				at = i
				break
		_fit_arrays_before(old)
		point_modes.insert(at, default_mode)
		var before := maxi(at - 1, 0)
		var after := mini(at, point_widths.size() - 1)
		point_widths.insert(at, 1.0 if point_widths.is_empty() else (point_widths[before] + point_widths[after]) * 0.5)
		_fit_arrays()
	elif n == old - 1:
		var at := n
		for i in n:
			if not curve.get_point_position(i).is_equal_approx(_cache_positions[i]):
				at = i
				break
		_fit_arrays_before(old)
		point_modes.remove_at(at)
		point_widths.remove_at(at)
		_fit_arrays()
	elif n != old:
		_fit_arrays()
	else:
		_fit_arrays()
		# Same number of points: something moved. Snap moved points, then keep the tangent modes.
		var moved: Array[int] = []
		var handles: Array[int] = []
		for i in n:
			if not curve.get_point_position(i).is_equal_approx(_cache_positions[i]):
				moved.push_back(i)
			elif not curve.get_point_out(i).is_equal_approx(_cache_out[i]):
				handles.push_back(i * 2)
			elif not curve.get_point_in(i).is_equal_approx(_cache_in[i]):
				handles.push_back(i * 2 + 1)
		var ground: SplineGround = null
		if snap_to_ground and not moved.is_empty():
			ground = _make_ground()
		for i in moved:
			if snap_grid > 0.0:
				var p := curve.get_point_position(i)
				curve.set_point_position(i, Vector3(snappedf(p.x, snap_grid), p.y if snap_to_ground else snappedf(p.y, snap_grid), snappedf(p.z, snap_grid)))
			if ground != null:
				_snap_point_to_ground(i, ground)
		for code in handles:
			_enforce_handle(code / 2, code % 2 == 0)
	_apply_automatic_modes()
	_store_cache()
	_emit_changed()


func _fit_arrays_before(count: int) -> void:
	while point_modes.size() < count:
		point_modes.push_back(default_mode)
	while point_widths.size() < count:
		point_widths.push_back(1.0)
	if point_modes.size() > count:
		point_modes.resize(count)
	if point_widths.size() > count:
		point_widths.resize(count)


# After one handle of a point changed: turns the other one to match (Mirrored: same length, Aligned: opposite direction).
func _enforce_handle(index: int, out_changed: bool) -> void:
	var mode := get_point_mode(index)
	if mode != TangentMode.MIRRORED and mode != TangentMode.ALIGNED:
		return
	var source := curve.get_point_out(index) if out_changed else curve.get_point_in(index)
	var other := curve.get_point_in(index) if out_changed else curve.get_point_out(index)
	var result := -source
	if mode == TangentMode.ALIGNED:
		if source.length_squared() < 1e-10:
			return
		result = -source.normalized() * other.length()
	if out_changed:
		curve.set_point_in(index, result)
	else:
		curve.set_point_out(index, result)


# Smooth points get handles from their neighbors (Catmull-Rom), Linear points lose theirs.
func _apply_automatic_modes() -> void:
	var n := curve.point_count
	if n == 0:
		return
	var closed := curve.closed and n > 2
	for i in n:
		var mode := get_point_mode(i)
		if mode == TangentMode.LINEAR:
			if curve.get_point_in(i) != Vector3.ZERO:
				curve.set_point_in(i, Vector3.ZERO)
			if curve.get_point_out(i) != Vector3.ZERO:
				curve.set_point_out(i, Vector3.ZERO)
		elif mode == TangentMode.SMOOTH:
			var p := curve.get_point_position(i)
			var has_prev := i > 0 or closed
			var has_next := i < n - 1 or closed
			var prev := curve.get_point_position((i - 1 + n) % n) if has_prev else p
			var next := curve.get_point_position((i + 1) % n) if has_next else p
			var tangent := Vector3.ZERO
			if has_prev and has_next:
				tangent = (next - prev) / 6.0
				# Do not let a handle reach further than a third of its segment, or the curve loops back on itself.
				var in_limit := p.distance_to(prev) / 3.0
				var out_limit := p.distance_to(next) / 3.0
				var out_vec := tangent.limit_length(out_limit)
				var in_vec := -tangent.limit_length(in_limit)
				_set_handles(i, in_vec, out_vec)
				continue
			elif has_next:
				tangent = (next - p) / 3.0
			elif has_prev:
				tangent = (p - prev) / 3.0
			_set_handles(i, -tangent if has_prev else Vector3.ZERO, tangent if has_next else Vector3.ZERO)


func _set_handles(index: int, in_vec: Vector3, out_vec: Vector3) -> void:
	if not curve.get_point_in(index).is_equal_approx(in_vec):
		curve.set_point_in(index, in_vec)
	if not curve.get_point_out(index).is_equal_approx(out_vec):
		curve.set_point_out(index, out_vec)


func _update_offsets() -> void:
	if _offsets_valid and _point_offsets.size() == curve.point_count:
		return
	_point_offsets.resize(curve.point_count)
	var previous := 0.0
	for i in curve.point_count:
		var o := curve.get_closest_offset(curve.get_point_position(i))
		# Points of a closed or looping curve can map to an earlier offset; keep them ordered.
		o = maxf(o, previous)
		if i == 0:
			o = 0.0
		_point_offsets[i] = o
		previous = o
	_offsets_valid = true


func _make_ground() -> SplineGround:
	var node: Node = get_node_or_null(ground_node) if not ground_node.is_empty() else null
	var ground := SplineGround.make(self, ground_mode, ground_mask, node)
	return ground if ground != null and ground.is_active() else null


func _snap_point_to_ground(index: int, ground: SplineGround) -> void:
	var local := curve.get_point_position(index)
	var world := global_transform * local
	var h := ground.height_at(world)
	if is_nan(h):
		return
	world.y = h + ground_offset
	var snapped_local := global_transform.affine_inverse() * world
	if not snapped_local.is_equal_approx(local):
		curve.set_point_position(index, snapped_local)
