@tool
class_name BuoyancyEffector2D
extends Effector2D
## Water: bodies that dip below the surface float, are slowed down and are carried by a current,
## like Unity's BuoyancyEffector2D.
##
## The water fills the rectangle of the node's CollisionShape2D children (RectangleShape2D). The
## surface lies [member surface_offset] pixels below the top of that rectangle. For every body
## the part of its shapes below the surface is cut out (rectangles, circles, capsules and convex
## polygons), the buoyant force is density * submerged area * gravity and acts at the center of
## that part, so tilted boards right themselves.

## Distance of the water surface below the top edge of the area, in pixels. 0 = top edge.
@export var surface_offset := 0.0
## Density of the water relative to the bodies (a body floats if its density is lower).
## The body's density is mass / area in meters, so use [member density] 1.0 for "same as a
## body with mass 1 per square meter".
@export var density := 2.0
## Linear drag of the water, scaled by the submerged part of the body.
@export var linear_drag := 5.0
## Angular drag of the water, scaled by the submerged part of the body.
@export var angular_drag := 2.0
## Direction of the current in degrees (0 = +x).
@export_range(-360.0, 360.0, 0.5, "degrees") var flow_angle := 0.0
## Speed of the current in meters per second.
@export var flow_magnitude := 0.0
## Random +/- added to the current speed every frame.
@export var flow_variation := 0.0

const CIRCLE_POINTS := 16


func _affect(body: RigidBody2D, _delta: float) -> void:
	var water := _water_rect_local()
	if water.size == Vector2.ZERO:
		return
	var surface_y := water.position.y + surface_offset
	var below := PackedVector2Array([
		Vector2(water.position.x, surface_y), Vector2(water.end.x, surface_y),
		Vector2(water.end.x, water.end.y), Vector2(water.position.x, water.end.y)])
	var to_local := global_transform.affine_inverse()
	var total_area := 0.0
	var sub_area := 0.0
	var centroid_sum := Vector2.ZERO
	for child in body.get_children():
		var shape_node := child as CollisionShape2D
		if shape_node == null or shape_node.disabled or shape_node.shape == null:
			continue
		var poly := _shape_polygon(shape_node.shape)
		if poly.size() < 3:
			continue
		var in_area_space := PackedVector2Array()
		var xf := to_local * shape_node.global_transform
		for p in poly:
			in_area_space.append(xf * p)
		total_area += _polygon_area(in_area_space)
		for piece in Geometry2D.intersect_polygons(in_area_space, below):
			var a := _polygon_area(piece)
			sub_area += a
			centroid_sum += _polygon_centroid(piece) * a
	if sub_area <= 0.0 or total_area <= 0.0:
		return
	var centroid_global := global_transform * (centroid_sum / sub_area)
	var ppm := PhysicsUnits.pixels_per_meter()
	var gravity := PhysicsUnits.gravity(get_world_2d())
	# Area in square meters times gravity in m/s^2 gives newtons; times ppm converts to pixel units.
	var force := -gravity * density * sub_area / (ppm * ppm)
	var fraction := sub_area / total_area
	var flow := Vector2.RIGHT.rotated(deg_to_rad(flow_angle) + global_rotation) * _varied(flow_magnitude, flow_variation) * ppm
	var offset := centroid_global - body.global_position
	var velocity_at_point := body.linear_velocity + Vector2(-body.angular_velocity * offset.y, body.angular_velocity * offset.x)
	force -= (velocity_at_point - flow) * linear_drag * fraction
	body.apply_force(force, offset)
	body.apply_torque(-body.angular_velocity * angular_drag * fraction)


func _water_rect_local() -> Rect2:
	var result := Rect2()
	var first := true
	for child in get_children():
		var cs := child as CollisionShape2D
		if cs == null or cs.shape == null:
			continue
		var rect := Rect2()
		if cs.shape is RectangleShape2D:
			var size := (cs.shape as RectangleShape2D).size
			rect = Rect2(cs.position - size * 0.5, size)
		else:
			rect = cs.transform * cs.shape.get_rect()
		result = rect if first else result.merge(rect)
		first = false
	return result


static func _shape_polygon(shape: Shape2D) -> PackedVector2Array:
	var pts := PackedVector2Array()
	if shape is RectangleShape2D:
		var h := (shape as RectangleShape2D).size * 0.5
		pts = PackedVector2Array([Vector2(-h.x, -h.y), Vector2(h.x, -h.y), Vector2(h.x, h.y), Vector2(-h.x, h.y)])
	elif shape is CircleShape2D:
		var r := (shape as CircleShape2D).radius
		for i in CIRCLE_POINTS:
			var a := TAU * i / CIRCLE_POINTS
			pts.append(Vector2(cos(a), sin(a)) * r)
	elif shape is CapsuleShape2D:
		var cap := shape as CapsuleShape2D
		var r := cap.radius
		var half := maxf(cap.height * 0.5 - r, 0.0)
		for i in CIRCLE_POINTS / 2 + 1:
			var a := PI * i / (CIRCLE_POINTS / 2)
			pts.append(Vector2(cos(a), sin(a)) * r + Vector2(0, half))
		for i in CIRCLE_POINTS / 2 + 1:
			var a := PI + PI * i / (CIRCLE_POINTS / 2)
			pts.append(Vector2(cos(a), sin(a)) * r + Vector2(0, -half))
	elif shape is ConvexPolygonShape2D:
		pts = (shape as ConvexPolygonShape2D).points
	return pts


static func _polygon_area(poly: PackedVector2Array) -> float:
	var a := 0.0
	for i in poly.size():
		var p := poly[i]
		var q := poly[(i + 1) % poly.size()]
		a += p.x * q.y - q.x * p.y
	return absf(a) * 0.5


static func _polygon_centroid(poly: PackedVector2Array) -> Vector2:
	var cx := 0.0
	var cy := 0.0
	var a2 := 0.0
	for i in poly.size():
		var p := poly[i]
		var q := poly[(i + 1) % poly.size()]
		var cross := p.x * q.y - q.x * p.y
		a2 += cross
		cx += (p.x + q.x) * cross
		cy += (p.y + q.y) * cross
	if absf(a2) < 0.000001:
		return poly[0]
	return Vector2(cx, cy) / (3.0 * a2)
