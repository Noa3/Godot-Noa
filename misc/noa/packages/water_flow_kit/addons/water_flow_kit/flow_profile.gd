class_name FlowProfile
extends RefCounted
## Speed, depth and slope of the water at every point along a line, worked out once with [WaterFlow]. The line is a list of
## points in the direction the water runs. Everything is sampled by the distance along the line (the "offset", metres).
##
## [codeblock]
## var profile := FlowProfile.build(points, 3.0, 0.5, WaterFlow.BROOK)
## var s := profile.sample(12.5)        # speed, depth, slope, froude, foam, width, position, direction
## var seconds := profile.travel_time(0.0, profile.length)
## [/codeblock]

var offsets := PackedFloat32Array()
var positions := PackedVector3Array()
var speeds := PackedFloat32Array()
var depths := PackedFloat32Array()
var slopes := PackedFloat32Array()
var widths := PackedFloat32Array()
## Length of the line in metres.
var length := 0.0


## Builds a profile.
## [param points]: the line, in the direction of the flow, at least two points (they are re-sampled every [param interval]).
## [param width]: width of the water in metres; [param width_profile] (optional Curve, 0..1 over the length) multiplies it.
## [param discharge]: total water, m3/s. The same water in a narrower place runs faster.
## [param smoothing]: the fall is measured over this many metres, so that a small bump of the line does not make a waterfall.
static func build(points: PackedVector3Array, width: float, discharge: float, roughness: float, smoothing := 6.0, interval := 1.0,
		max_depth := 0.6, max_speed := 4.0, width_profile: Curve = null) -> FlowProfile:
	var profile := FlowProfile.new()
	if points.size() < 2:
		return profile
	# arc length of the given points
	var raw_offsets := PackedFloat32Array([0.0])
	for i in range(1, points.size()):
		raw_offsets.append(raw_offsets[i - 1] + points[i].distance_to(points[i - 1]))
	profile.length = raw_offsets[raw_offsets.size() - 1]
	if profile.length <= 0.0:
		return profile
	var count := maxi(2, int(ceil(profile.length / maxf(interval, 0.05))) + 1)
	var step := profile.length / float(count - 1)
	# re-sample at equal spacing
	var cursor := 0
	for i in count:
		var offset := step * i
		while cursor < raw_offsets.size() - 2 and raw_offsets[cursor + 1] < offset:
			cursor += 1
		var span := raw_offsets[cursor + 1] - raw_offsets[cursor]
		var t := 0.0 if span <= 0.0 else clampf((offset - raw_offsets[cursor]) / span, 0.0, 1.0)
		profile.offsets.append(offset)
		profile.positions.append(points[cursor].lerp(points[cursor + 1], t))
	# slope over the smoothing window, speed and depth
	var half := maxf(smoothing, step) * 0.5
	for i in count:
		var from_offset := maxf(0.0, profile.offsets[i] - half)
		var to_offset := minf(profile.length, profile.offsets[i] + half)
		var drop := profile._height_at(from_offset) - profile._height_at(to_offset)
		var run := maxf(to_offset - from_offset, 0.001)
		var slope := drop / run
		var local_width := width
		if width_profile != null:
			local_width *= maxf(width_profile.sample_baked(profile.offsets[i] / profile.length), 0.05)
		var per_metre := discharge / maxf(local_width, 0.01)
		var v := WaterFlow.speed(slope, roughness, per_metre, max_depth, max_speed)
		profile.slopes.append(slope)
		profile.widths.append(local_width)
		profile.speeds.append(v)
		profile.depths.append(WaterFlow.depth(v, per_metre))
	return profile


func is_valid() -> bool:
	return offsets.size() >= 2


func _height_at(offset: float) -> float:
	var f := _index_at(offset)
	return lerpf(positions[f.x].y, positions[f.x + 1].y, f.y)


## Index of the sample before [param offset] and the fraction towards the next one, as Vector2i-like (x = index, y = fraction).
func _index_at(offset: float) -> Vector2:
	var o := clampf(offset, 0.0, length)
	var step := length / float(offsets.size() - 1)
	var index := mini(int(o / step), offsets.size() - 2)
	var fraction := (o - offsets[index]) / step
	return Vector2(index, clampf(fraction, 0.0, 1.0))


## Interpolated values at [param offset]: speed (m/s), depth (m), slope, froude, foam (0..1), width, position, direction (unit).
func sample(offset: float) -> Dictionary:
	if not is_valid():
		return {"speed": 0.0, "depth": 0.0, "slope": 0.0, "froude": 0.0, "foam": 0.0, "width": 0.0, "position": Vector3.ZERO, "direction": Vector3.FORWARD}
	var f := _index_at(offset)
	var i := int(f.x)
	var t := f.y
	var v := lerpf(speeds[i], speeds[i + 1], t)
	var d := lerpf(depths[i], depths[i + 1], t)
	var fr := WaterFlow.froude(v, d)
	var direction := (positions[i + 1] - positions[i]).normalized()
	return {
		"speed": v, "depth": d, "slope": lerpf(slopes[i], slopes[i + 1], t), "froude": fr, "foam": WaterFlow.foam_amount(fr),
		"width": lerpf(widths[i], widths[i + 1], t), "position": positions[i].lerp(positions[i + 1], t), "direction": direction,
	}


## Mean speed between two offsets (weighted by the time the water needs, i.e. the true mean speed of a floating thing).
func mean_speed(from_offset := 0.0, to_offset := -1.0) -> float:
	var end := length if to_offset < 0.0 else to_offset
	var seconds := travel_time(from_offset, end)
	return 0.0 if seconds <= 0.0 else (end - from_offset) / seconds


## Seconds a floating thing needs from one offset to another (downstream: from less than to).
func travel_time(from_offset: float, to_offset: float) -> float:
	if not is_valid():
		return 0.0
	var a := clampf(minf(from_offset, to_offset), 0.0, length)
	var b := clampf(maxf(from_offset, to_offset), 0.0, length)
	var step := length / float(offsets.size() - 1)
	var seconds := 0.0
	var o := a
	while o < b - 1e-6:
		var next := minf(b, (floorf(o / step) + 1.0) * step)
		if next <= o:
			next = b
		var mid := sample((o + next) * 0.5)
		seconds += (next - o) / maxf(mid["speed"], 0.001)
		o = next
	return seconds


## The closest point of the line to [param position]: offset (m), distance (m), index of the sample before it.
func nearest(position: Vector3) -> Dictionary:
	var best_distance := INF
	var best_offset := 0.0
	var best_index := 0
	for i in offsets.size() - 1:
		var a := positions[i]
		var b := positions[i + 1]
		var ab := b - a
		var t := clampf((position - a).dot(ab) / maxf(ab.length_squared(), 1e-9), 0.0, 1.0)
		var d := position.distance_to(a + ab * t)
		if d < best_distance:
			best_distance = d
			best_offset = offsets[i] + t * (offsets[i + 1] - offsets[i])
			best_index = i
	return {"offset": best_offset, "distance": best_distance, "index": best_index}
