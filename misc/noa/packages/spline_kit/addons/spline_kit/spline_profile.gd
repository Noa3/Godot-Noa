@tool
class_name SplineProfile
extends Resource
## The cross-section that a [SplineMesh3D] sweeps along a curve: a road with curbs, a fence rail,
## a pipe, a wall, a river bed.
##
## The profile is a list of 2D points: x is the distance to the right of the curve, y the height
## above it. The points are walked in order, and the surface faces to the [b]left[/b] of the walking
## direction. So an open profile that runs from left to right faces up, and a closed profile (pipe,
## wall, rail) is listed clockwise (seen with x to the right and y up) to face outward.
## Every edge belongs to a surface number, which picks the material of the [SplineMesh3D].

@export var points := PackedVector2Array([Vector2(-1, 0), Vector2(1, 0)]):
	set(value):
		points = value
		emit_changed()
## The last point connects to the first (pipe, wall, rail). Open profiles (road, river bed) are not closed.
@export var closed := false:
	set(value):
		closed = value
		emit_changed()
## Averages the normals where two edges meet, for round shapes. Off gives hard edges.
@export var smooth := false:
	set(value):
		smooth = value
		emit_changed()
## The surface number (material slot) of every edge. Missing entries mean 0.
@export var edge_surfaces := PackedInt32Array():
	set(value):
		edge_surfaces = value
		emit_changed()
## Closes the two ends of a closed profile when the curve is open (rail, wall, pipe with a solid core).
@export var cap_ends := true:
	set(value):
		cap_ends = value
		emit_changed()
## Surface number of the end caps.
@export var cap_surface := 0:
	set(value):
		cap_surface = value
		emit_changed()
## Set by [method road]: the curb and shoulder of the road, so that a [SplineJunction3D] can continue them round its corners.
@export var road_curb_height := 0.0
@export var road_curb_width := 0.0
@export var road_shoulder := 0.0
## One entry per point: 1 means the point is draped onto the ground (see [member SplineMesh3D.ground_mode]) instead of
## following the profile's own height. Used for the soft shoulder of a road. Missing entries mean 0.
@export var conform := PackedByteArray():
	set(value):
		conform = value
		emit_changed()
## Height of the draped points above the ground. A little below 0 buries the edge so that no gap shows.
@export_range(-1.0, 1.0, 0.001, "suffix:m") var conform_offset := -0.03:
	set(value):
		conform_offset = value
		emit_changed()


func get_edge_count() -> int:
	if points.size() < 2:
		return 0
	return points.size() if closed else points.size() - 1


func is_conform(point: int) -> bool:
	return point < conform.size() and conform[point] != 0


func has_conform() -> bool:
	for c in conform:
		if c != 0:
			return true
	return false


func get_edge_surface(edge: int) -> int:
	return edge_surfaces[edge] if edge < edge_surfaces.size() else 0


## Highest surface number in use, plus one.
func get_surface_count() -> int:
	var highest := cap_surface if (closed and cap_ends) else 0
	for e in get_edge_count():
		highest = maxi(highest, get_edge_surface(e))
	return highest + 1


## A flat strip of the given width (river surface, painted line, flat path). Surface 0.
static func flat(width := 4.0) -> SplineProfile:
	var p := SplineProfile.new()
	p.points = PackedVector2Array([Vector2(-width * 0.5, 0), Vector2(width * 0.5, 0)])
	return p


## A road: surface 0 is the driving surface, surface 1 the curbs (top and both faces), surface 2 the soft shoulders.
## With [param shoulder] above 0 the road gets a verge on both sides that is draped onto the ground when the
## [SplineMesh3D] has a ground, so the edge of the road blends into the terrain instead of hanging over it.
static func road(width := 6.0, curb_height := 0.15, curb_width := 0.3, shoulder := 0.0) -> SplineProfile:
	var p := SplineProfile.new()
	p.road_curb_height = curb_height
	p.road_curb_width = curb_width
	p.road_shoulder = shoulder
	var half := width * 0.5
	var outer := half + curb_width
	var pts := PackedVector2Array()
	var surfaces := PackedInt32Array()
	var drape := PackedByteArray()
	if shoulder > 0.0:
		pts.push_back(Vector2(-outer - shoulder, 0))
		drape.push_back(1)
		surfaces.push_back(2)
	pts.append_array(PackedVector2Array([
		Vector2(-outer, 0), Vector2(-outer, curb_height), Vector2(-half, curb_height), Vector2(-half, 0),
		Vector2(half, 0), Vector2(half, curb_height), Vector2(outer, curb_height), Vector2(outer, 0),
	]))
	for i in 8:
		drape.push_back(0)
	surfaces.append_array(PackedInt32Array([1, 1, 1, 0, 1, 1, 1]))
	if shoulder > 0.0:
		pts.push_back(Vector2(outer + shoulder, 0))
		drape.push_back(1)
		surfaces.push_back(2)
	p.points = pts
	p.edge_surfaces = surfaces
	p.conform = drape
	return p


## A rectangular bar, closed. [param sits_on_curve] puts the lower side on the curve, otherwise the bar is centered on it.
static func box(width := 0.1, height := 0.1, sits_on_curve := false) -> SplineProfile:
	var p := SplineProfile.new()
	var y0 := 0.0 if sits_on_curve else -height * 0.5
	var y1 := y0 + height
	p.points = PackedVector2Array([Vector2(-width * 0.5, y1), Vector2(width * 0.5, y1), Vector2(width * 0.5, y0), Vector2(-width * 0.5, y0)])
	p.closed = true
	return p


## A wall standing on the curve.
static func wall(thickness := 0.3, height := 2.0) -> SplineProfile:
	return box(thickness, height, true)


## A round pipe or cable, closed and smooth.
static func pipe(radius := 0.1, sides := 12) -> SplineProfile:
	var p := SplineProfile.new()
	var pts := PackedVector2Array()
	# Clockwise, starting at the top.
	for i in sides:
		var a := TAU * float(i) / float(sides)
		pts.push_back(Vector2(sin(a) * radius, cos(a) * radius))
	p.points = pts
	p.closed = true
	p.smooth = true
	return p


## A trench or river bed: banks at the curve's height, the bottom [param depth] below.
static func trench(width := 4.0, depth := 1.0) -> SplineProfile:
	var p := SplineProfile.new()
	var half := width * 0.5
	p.points = PackedVector2Array([Vector2(-half, 0), Vector2(-half * 0.55, -depth), Vector2(half * 0.55, -depth), Vector2(half, 0)])
	return p
