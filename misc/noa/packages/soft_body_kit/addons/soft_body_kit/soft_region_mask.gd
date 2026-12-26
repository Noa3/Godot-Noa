@tool
class_name SoftRegionMask
extends Resource
## The painted weights of one soft region: for every vertex of the mesh how much of the region it
## belongs to (0 = not at all, 1 = fully soft). Saved with the scene or as its own resource.
##
## The weights follow the vertex order of the mesh's surfaces. If the mesh changes (re-imported with
## another vertex count), [method matches] is false and the region must be painted again.

enum PaintMode { ADD, ERASE, SMOOTH, SET }

## Per surface the weights as bytes (0..255). Use the methods, not this array.
@export var surfaces: Array[PackedByteArray] = []
## Vertex count of every surface when the mask was made, to notice a changed mesh.
@export var vertex_counts: PackedInt32Array = PackedInt32Array()


## True when the mask has been painted at all.
func is_empty() -> bool:
	for surface in surfaces:
		for value in surface:
			if value != 0:
				return false
	return true


## True when the mask was made for a mesh with these vertex counts per surface.
func matches(counts: PackedInt32Array) -> bool:
	return vertex_counts == counts


## Starts a mask for a mesh with these vertex counts (clears everything).
func reset_for(counts: PackedInt32Array) -> void:
	surfaces.clear()
	for c in counts:
		var data := PackedByteArray()
		data.resize(c)
		surfaces.append(data)
	vertex_counts = counts.duplicate()
	emit_changed()


func get_weight(surface: int, vertex: int) -> float:
	if surface < 0 or surface >= surfaces.size() or vertex < 0 or vertex >= surfaces[surface].size():
		return 0.0
	return surfaces[surface][vertex] / 255.0


func set_weight(surface: int, vertex: int, value: float) -> void:
	if surface < 0 or surface >= surfaces.size() or vertex < 0 or vertex >= surfaces[surface].size():
		return
	surfaces[surface][vertex] = int(round(clampf(value, 0.0, 1.0) * 255.0))


## The weights of a surface as floats (empty when the surface has none).
func get_weights(surface: int) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	if surface < 0 or surface >= surfaces.size():
		return out
	var data := surfaces[surface]
	out.resize(data.size())
	for i in data.size():
		out[i] = data[i] / 255.0
	return out


## Paints a ball: every vertex of [param positions] (mesh space, one array per surface) within
## [param radius] of [param center] is changed by [param strength] (0..1) with a soft edge
## ([param falloff] 0 = hard, 1 = linear). Returns how many vertices changed.
func paint_ball(positions: Array, center: Vector3, radius: float, strength: float, mode: PaintMode, falloff := 0.7) -> int:
	if surfaces.size() != positions.size():
		return 0
	var changed := 0
	var r2 := radius * radius
	var mean := 0.0
	if mode == PaintMode.SMOOTH:
		# Smoothing pulls the weights in the ball towards their mean.
		var sum := 0.0
		var norm := 0.0
		for s in surfaces.size():
			var pts: PackedVector3Array = positions[s]
			if pts.size() != surfaces[s].size():
				continue
			for i in pts.size():
				if pts[i].distance_squared_to(center) <= r2:
					sum += surfaces[s][i]
					norm += 1.0
		mean = sum / (norm * 255.0) if norm > 0.0 else 0.0
	for s in surfaces.size():
		var points: PackedVector3Array = positions[s]
		var data := surfaces[s]
		if points.size() != data.size():
			continue
		for i in points.size():
			var d2 := points[i].distance_squared_to(center)
			if d2 > r2:
				continue
			var t := sqrt(d2) / radius
			var amount := strength * (1.0 - clampf(t, 0.0, 1.0) * falloff)
			var current := data[i] / 255.0
			var next := current
			match mode:
				PaintMode.ADD:
					next = minf(1.0, current + amount)
				PaintMode.ERASE:
					next = maxf(0.0, current - amount)
				PaintMode.SET:
					next = lerpf(current, 1.0, amount)
				PaintMode.SMOOTH:
					next = lerpf(current, mean, amount)
			var byte := int(round(next * 255.0))
			if byte != data[i]:
				data[i] = byte
				changed += 1
		surfaces[s] = data
	if changed > 0:
		emit_changed()
	return changed


## Sets every vertex to [param value].
func fill(value: float) -> void:
	var byte := int(round(clampf(value, 0.0, 1.0) * 255.0))
	for s in surfaces.size():
		surfaces[s].fill(byte)
	emit_changed()


## Number of vertices with a weight above [param threshold].
func count_painted(threshold := 0.02) -> int:
	var count := 0
	var limit := int(threshold * 255.0)
	for surface in surfaces:
		for value in surface:
			if value > limit:
				count += 1
	return count
