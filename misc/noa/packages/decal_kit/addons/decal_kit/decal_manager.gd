class_name DecalManager
extends Node
## Spawns and looks after all decals of a game: bullet holes, blood, scorch marks, footprints.
##
## One call at runtime puts a decal on a surface:
##   DecalManager.of(self).spawn_from_hit(&"bullet", hit)          # hit = intersect_ray result
##   DecalManager.of(self).spawn(&"blood", position, normal, {"surface": &"flesh", "scale": 1.5})
##
## The manager chooses the [DecalStyle] from the [DecalLibrary] (kind + surface + weather), reuses
## [Decal] nodes from a pool, keeps the total and the number in view below a budget, removes the
## oldest and least important decals first, fades decals by age and distance, and switches to a mesh
## decal when a spot is crowded. Put a DecalManager node in the scene to set it up in the Inspector,
## or just call [method of] and use the defaults.
##
## Decals are ordinary nodes below the manager's container (or below the thing they hit, when that
## moves), so a shift of the world origin carries them along.

signal decal_spawned(node: Node3D)
signal decal_removed(node: Node3D)

enum Technique { PROJECTED, MESH, BONE }

## The table of styles. Empty = nothing spawns until you set one (see [DecalExamples] for a ready one).
@export var library: DecalLibrary
@export_group("Budget")
## Most decals alive at once. The least important ones make room for new ones.
@export_range(1, 5000, 1) var max_decals := 256
## Most projected decals counted in front of the camera. -1 = by renderer (Forward+ 128, Mobile and Compatibility 48).
@export_range(-1, 1000, 1) var max_visible_projected := -1
## Decals farther from the camera than this are hidden (and cost nothing).
@export_range(1.0, 5000.0, 1.0, "or_greater", "suffix:m") var max_distance := 80.0
## At most this many decals on the same spot. Mobile and Compatibility draw 8 per mesh, more flicker.
@export_range(1, 16, 1) var max_overlap := 6
## Mobile and Compatibility draw at most 8 projected decals on one mesh, more of them flicker. In AUTO mode a
## thing that already carries this many projected decals gets mesh decals from then on (0 = never switch).
## Forward+ has no such limit and ignores this.
@export_range(0, 8, 1) var per_mesh_limit := 6
@export_group("Mesh decals")
## Meshes with more triangles than this are never cut (the decal stays projected).
@export var mesh_triangle_limit := 60000
## In AUTO mode, switch to mesh decals when the projected decals in view reach this share of their budget.
@export_range(0.1, 1.0, 0.05) var auto_mesh_share := 0.75
@export_group("Weather")
## Look for a [SurfaceWeather] node of the scene and follow its wetness and snow.
@export var follow_surface_weather := true
@export_range(0.0, 1.0, 0.01) var wetness := 0.0:
	set(value):
		wetness = clampf(value, 0.0, 1.0)
		_look_dirty = true
@export_range(0.0, 1.0, 0.01) var snow := 0.0:
	set(value):
		snow = clampf(value, 0.0, 1.0)
		_look_dirty = true
@export_group("Update")
@export_range(0.02, 1.0, 0.01, "suffix:s") var update_interval := 0.1

## The number of decals alive.
var count: int:
	get:
		return _records.size()

static var _instance: DecalManager

var _records: Array[DecalRecord] = []
var _pool: Array[Decal] = []
var _container: Node3D
var _attachments := {}
var _rng := RandomNumberGenerator.new()
var _time := 0.0
var _budget_timer := 0.0
var _look_dirty := false
var _weather_node: Node
var _origin_node: Node
var _container_seen := Vector3.ZERO
var _weather_search_timer := 0.0
var _origin_search_timer := 0.0
var _sorted_scratch: Array = []

const POOL_LIMIT := 128


## Lifecycle data of one decal.
class DecalRecord:
	extends RefCounted
	var node: Node3D
	var technique := Technique.PROJECTED
	var style: DecalStyle
	var born := 0.0
	var lifetime := 0.0
	var fade_in := 0.0
	var fade_out := 0.0
	var priority := 1.0
	var tint := Color.WHITE
	var emission := 1.0
	var width := 0.3
	var hidden_by_budget := false
	var target_id := 0
	var own_material := false
	var alpha := 1.0
	var kind: StringName = &""


## The manager of the scene: the one in the tree, or a new one under the root.
static func of(context: Node) -> DecalManager:
	if _instance != null and is_instance_valid(_instance):
		return _instance
	var manager := DecalManager.new()
	manager.name = "DecalManager"
	var tree := context.get_tree()
	if tree != null:
		tree.root.add_child.call_deferred(manager)
	_instance = manager
	return manager


func _enter_tree() -> void:
	if _instance == null or not is_instance_valid(_instance):
		_instance = self
	_rng.randomize()


func _exit_tree() -> void:
	if _instance == self:
		_instance = null


func _ready() -> void:
	_ensure_container()


func _process(delta: float) -> void:
	tick(delta)


## Advances the manager by [param delta] seconds. Called every frame; tests call it by hand.
func tick(delta: float) -> void:
	_time += delta
	_find_origin(delta)
	_follow_weather(delta)
	_update_records()
	_budget_timer += delta
	if _budget_timer >= update_interval:
		_budget_timer = 0.0
		_update_budget()


## Put a decal on the surface of a ray result ([method PhysicsDirectSpaceState3D.intersect_ray]).
func spawn_from_hit(kind: StringName, hit: Dictionary, options: Dictionary = {}) -> Node3D:
	if hit.is_empty():
		return null
	var opts := options.duplicate()
	if hit.has("collider") and not opts.has("collider"):
		opts["collider"] = hit["collider"]
	return spawn(kind, hit["position"], hit.get("normal", Vector3.UP), opts)


## Put a decal of [param kind] at [param position] on a surface with [param normal].
## Options (all optional):
##   surface: StringName   name of the surface (default: from the collider, see DecalSurface)
##   collider: Object      what was hit (decides surface, skeleton, parenting, mesh to cut)
##   style: DecalStyle     use this style instead of asking the library
##   scale: float          multiplies the size
##   size: float           width in meters (instead of the style's random width)
##   tint: Color           multiplies the colour
##   rotation: float       turn around the normal, radians (default: from the style)
##   forward: Vector3      direction the top of the texture points to (overrides rotation)
##   length: float         length in meters (instead of width * aspect), for smears and tracks
##   lifetime: float       seconds (instead of the style's)
##   priority: float       importance (instead of the style's)
##   technique: DecalStyle.Mode  force PROJECTED or MESH
##   variant: int          index of the variant (among the usable ones) instead of a random one
##   parent: Node3D        put the decal below this node
## Returns the node, or null when nothing fits (no style, or the budget has no room for it).
func spawn(kind: StringName, position: Vector3, normal: Vector3, options: Dictionary = {}) -> Node3D:
	var collider: Object = options.get("collider")
	var surface: StringName = options.get("surface", &"")
	if surface == &"" and collider != null:
		surface = DecalSurface.of(collider, library)
	var style: DecalStyle = options.get("style")
	if style == null and library != null:
		style = library.find_style(kind, surface, _weather_state())
	if style == null or not style.is_usable():
		return null
	var variant := style.pick_variant(_rng.randf())
	if options.has("variant"):
		variant = style.variant_at(int(options["variant"]))
	var scale_factor: float = options.get("scale", 1.0)
	var width: float = options.get("size", _rng.randf_range(style.size_min, maxf(style.size_min, style.size_max)))
	width *= variant.size_scale * scale_factor
	width = maxf(width, 0.005)
	var length: float = options.get("length", width * style.aspect)
	var size := DecalPainter.box_size(style, width, length)
	var priority: float = options.get("priority", style.priority)
	var up := normal.normalized() if normal.length_squared() > 1e-8 else Vector3.UP
	var xf := _decal_transform(position, up, options, style)
	# Make room first: on a crowded spot, then in the whole budget.
	if not _make_room(position, width * 0.5, priority):
		return null
	var technique := _choose_technique(style, options, collider)
	var tint: Color = style.tint_a.lerp(style.tint_b, _rng.randf()) * options.get("tint", Color.WHITE)
	var record := DecalRecord.new()
	record.style = style
	record.kind = kind
	record.born = _time
	record.lifetime = options.get("lifetime", style.lifetime)
	record.fade_in = style.fade_in
	record.fade_out = minf(style.fade_out, record.lifetime) if record.lifetime > 0.0 else 0.0
	record.priority = priority
	record.tint = tint
	record.emission = style.emission_energy
	record.width = width
	record.target_id = collider.get_instance_id() if collider != null else 0
	var node: Node3D = null
	var parent: Node3D = options.get("parent")
	if technique == Technique.MESH:
		node = _build_mesh_decal(xf, size, style, variant, tint, collider, options)
		if node == null:
			technique = Technique.PROJECTED
	if technique != Technique.MESH:
		if technique == Technique.BONE:
			parent = _bone_parent(collider, position)
			if parent == null:
				technique = Technique.PROJECTED
		node = _make_projected(style, variant, size)
	record.technique = technique
	record.node = node
	if parent == null:
		parent = _default_parent(collider, style)
	parent.add_child(node)
	_set_world_transform(node, xf)
	node.set_meta(&"decal_kit", true)
	_records.append(record)
	_apply_look(record)
	decal_spawned.emit(node)
	return node


## Tells the manager that the world was moved by [param displacement] (a floating origin shifted it).
## A [FloatingOrigin] of the scene is connected automatically; call this yourself for another way of
## recentring the world. The decals keep their place in the world: the container of the manager moves with it,
## unless the world's own recentring already moved it (the manager lies below the world root).
func shift_world(displacement: Vector3) -> void:
	var container := _ensure_container()
	if container.is_inside_tree():
		if container.global_position.is_equal_approx(_container_seen):
			container.global_position += displacement
		_container_seen = container.global_position
	else:
		container.position += displacement
		_container_seen = container.position


## One decal stretched along a path: a blood smear where something was dragged, a skid mark.
## The decal is as long as the path (a little more, so that it closes up with the next one) and as wide as the style.
func spawn_line(kind: StringName, from: Vector3, to: Vector3, normal: Vector3, options: Dictionary = {}) -> Node3D:
	var path := to - from
	var length := path.length()
	if length < 1e-4:
		return null
	var opts := options.duplicate()
	opts["forward"] = path / length
	opts["length"] = length * 1.05
	return spawn(kind, (from + to) * 0.5, normal, opts)


## Removes every decal. With [param below], only those that are below that node.
func clear(below: Node = null) -> void:
	for i in range(_records.size() - 1, -1, -1):
		var record := _records[i]
		if below == null or (is_instance_valid(record.node) and below.is_ancestor_of(record.node)):
			_remove(record)


## Number of decals alive of a kind.
func count_of(kind: StringName) -> int:
	var total := 0
	for record in _records:
		if record.kind == kind:
			total += 1
	return total


## The decal nodes alive, oldest first.
func get_decals() -> Array[Node3D]:
	var list: Array[Node3D] = []
	for record in _records:
		if is_instance_valid(record.node):
			list.append(record.node)
	return list


## Number of projected decals that are visible right now.
func visible_projected_count() -> int:
	var total := 0
	for record in _records:
		if record.technique != Technique.MESH and is_instance_valid(record.node) and record.node.visible:
			total += 1
	return total


## Effective budget of projected decals in view.
func projected_budget() -> int:
	if max_visible_projected >= 0:
		return max_visible_projected
	return 128 if RenderingServer.get_current_rendering_method() == "forward_plus" else 48


## Cut meshes ahead of time (loading screen), so that the first mesh decal does not stutter.
func prepare(root: Node) -> int:
	var prepared := 0
	for node in root.find_children("*", "MeshInstance3D", true, false):
		if DecalMeshBuilder.prepare((node as MeshInstance3D).mesh, mesh_triangle_limit):
			prepared += 1
	return prepared


# --- spawning ---------------------------------------------------------------------------

func _decal_transform(position: Vector3, up: Vector3, options: Dictionary, style: DecalStyle) -> Transform3D:
	var angle := 0.0
	if options.has("rotation"):
		angle = options["rotation"]
	elif style.random_rotation:
		angle = _rng.randf() * TAU
	else:
		angle = deg_to_rad(_rng.randf_range(-style.rotation_jitter, style.rotation_jitter))
	var forward: Vector3 = options.get("forward", Vector3.ZERO)
	if forward != Vector3.ZERO and style.rotation_jitter > 0.0 and not options.has("rotation"):
		# A little scatter around the given direction (footprints are never perfectly aligned).
		forward = forward.rotated(up, deg_to_rad(_rng.randf_range(-style.rotation_jitter, style.rotation_jitter)))
	return DecalPainter.surface_transform(position, up, forward, angle)


func _choose_technique(style: DecalStyle, options: Dictionary, collider: Object) -> Technique:
	var mode: int = options.get("technique", style.mode)
	if style.follow_skeleton and _skeleton_of(collider) != null and mode != DecalStyle.Mode.MESH:
		return Technique.BONE
	if mode == DecalStyle.Mode.PROJECTED:
		return Technique.PROJECTED
	if mode == DecalStyle.Mode.MESH:
		return Technique.MESH
	# AUTO: a mesh decal when the thing already carries the most the renderer can draw on one mesh ...
	if per_mesh_limit > 0 and collider != null and RenderingServer.get_current_rendering_method() != "forward_plus":
		if _projected_on(collider.get_instance_id()) >= per_mesh_limit:
			return Technique.MESH
	# ... or when the budget in view is nearly used.
	var budget := projected_budget()
	if budget > 0 and float(visible_projected_count()) >= float(budget) * auto_mesh_share:
		return Technique.MESH
	return Technique.PROJECTED


func _projected_on(target_id: int) -> int:
	var total := 0
	for record in _records:
		if record.target_id == target_id and record.technique != Technique.MESH:
			total += 1
	return total


func _make_room(position: Vector3, radius: float, priority: float) -> bool:
	# 1. Too many on the same spot: the oldest and least important of them go.
	var overlapping: Array[DecalRecord] = []
	for record in _records:
		if not is_instance_valid(record.node):
			continue
		var reach := radius + record.width * 0.5
		if _world_position(record.node).distance_squared_to(position) < reach * reach * 0.36:
			overlapping.append(record)
	while overlapping.size() >= max_overlap:
		var weakest := _weakest(overlapping)
		if weakest == null:
			break
		if weakest.priority > priority:
			return false
		overlapping.erase(weakest)
		_remove(weakest)
	# 2. The whole budget.
	while _records.size() >= max_decals:
		var weakest := _weakest(_records)
		if weakest == null:
			return false
		if weakest.priority > priority:
			return false
		_remove(weakest)
	return true


# The record that should go first: lowest priority, then oldest.
func _weakest(list: Array) -> DecalRecord:
	var best: DecalRecord = null
	for record in list:
		if best == null or record.priority < best.priority or (record.priority == best.priority and record.born < best.born):
			best = record
	return best


func _make_projected(style: DecalStyle, variant: DecalVariant, size: Vector3) -> Decal:
	var decal: Decal
	if _pool.is_empty():
		decal = Decal.new()
	else:
		decal = _pool.pop_back()
	DecalPainter.configure(decal, style, variant, size)
	return decal


func _build_mesh_decal(xf: Transform3D, size: Vector3, style: DecalStyle, variant: DecalVariant, tint: Color, collider: Object, options: Dictionary) -> Node3D:
	var targets := _mesh_targets(collider, options, xf, size)
	if targets.is_empty():
		return null
	return DecalPainter.make_mesh_decal(targets, xf, size, style, variant, tint, mesh_triangle_limit)


func _mesh_targets(collider: Object, options: Dictionary, xf: Transform3D, size: Vector3) -> Array:
	var candidates: Array = []
	if options.has("meshes"):
		candidates = options["meshes"]
	elif collider is Node:
		var node: Node = collider
		if node is MeshInstance3D:
			candidates.append(node)
		candidates.append_array(node.find_children("*", "MeshInstance3D", true, false))
		var parent := node.get_parent()
		if candidates.is_empty() and parent != null:
			candidates.append_array(parent.find_children("*", "MeshInstance3D", true, false))
	var result: Array = []
	var radius := size.length() * 0.5
	for candidate in candidates:
		var instance := candidate as MeshInstance3D
		if instance == null or not instance.is_inside_tree() or instance.mesh == null:
			continue
		var box := instance.global_transform * instance.mesh.get_aabb()
		if box.grow(radius).has_point(xf.origin):
			result.append(instance)
	return result


func _ensure_container() -> Node3D:
	if _container == null or not is_instance_valid(_container):
		_container = Node3D.new()
		_container.name = "Decals"
		add_child(_container)
	return _container


func _default_parent(collider: Object, style: DecalStyle) -> Node3D:
	# Things that move take their decals along; static things and the rest use the container.
	var body := collider as Node3D
	if body != null and is_instance_valid(body) and body.is_inside_tree():
		if body is RigidBody3D or body is CharacterBody3D or body is AnimatableBody3D:
			return body
	return _ensure_container()


func _set_world_transform(node: Node3D, xf: Transform3D) -> void:
	if node.is_inside_tree():
		node.global_transform = xf
	else:
		node.transform = xf


func _world_position(node: Node3D) -> Vector3:
	return node.global_position if node.is_inside_tree() else node.position


# --- skeletons --------------------------------------------------------------------------

func _skeleton_of(collider: Object) -> Skeleton3D:
	var node := collider as Node
	if node == null or not is_instance_valid(node):
		return null
	var up: Node = node
	for step in range(4):
		if up == null:
			break
		if up is Skeleton3D:
			return up
		up = up.get_parent()
	var inside := node.find_children("*", "Skeleton3D", true, false)
	if not inside.is_empty():
		return inside[0]
	if node.get_parent() != null:
		var siblings := node.get_parent().find_children("*", "Skeleton3D", true, false)
		if not siblings.is_empty():
			return siblings[0]
	return null


func _bone_parent(collider: Object, position: Vector3) -> Node3D:
	var skeleton := _skeleton_of(collider)
	if skeleton == null or skeleton.get_bone_count() == 0:
		return null
	var bone := nearest_bone(skeleton, position)
	if bone < 0:
		return null
	var key := Vector2i(skeleton.get_instance_id() & 0x7fffffff, bone)
	if _attachments.has(key) and is_instance_valid(_attachments[key]):
		return _attachments[key]
	var attachment := BoneAttachment3D.new()
	attachment.name = "DecalKit_" + String(skeleton.get_bone_name(bone)).validate_node_name()
	skeleton.add_child(attachment)
	attachment.bone_idx = bone
	attachment.bone_name = skeleton.get_bone_name(bone)
	_attachments[key] = attachment
	return attachment


## The bone of a skeleton that is nearest to a point in the world (distance to the bone's segment).
static func nearest_bone(skeleton: Skeleton3D, world_position: Vector3) -> int:
	var best := -1
	var best_distance := INF
	var origin := skeleton.global_transform
	for bone in range(skeleton.get_bone_count()):
		var a: Vector3 = origin * skeleton.get_bone_global_pose(bone).origin
		var children := skeleton.get_bone_children(bone)
		var distance := a.distance_squared_to(world_position)
		var ends: Array[Vector3] = []
		for child in children:
			ends.append(origin * skeleton.get_bone_global_pose(child).origin)
		var parent := skeleton.get_bone_parent(bone)
		if children.is_empty() and parent >= 0:
			# A bone at the end of a chain (head, hand, foot) reaches half as far again as its parent's bone.
			var parent_origin: Vector3 = origin * skeleton.get_bone_global_pose(parent).origin
			ends.append(a + (a - parent_origin) * 0.5)
		for b in ends:
			var segment := b - a
			var length_squared := segment.length_squared()
			var t := 0.0 if length_squared < 1e-10 else clampf((world_position - a).dot(segment) / length_squared, 0.0, 1.0)
			distance = minf(distance, (a + segment * t).distance_squared_to(world_position))
		if distance < best_distance:
			best_distance = distance
			best = bone
	return best


# --- weather ----------------------------------------------------------------------------

## DRY, WET or SNOW, from the manager's wetness and snow.
func get_weather_state() -> DecalEntry.Weather:
	return _weather_state()


## The node that holds everything the manager (and the ribbons) put into the world. It moves when the world is shifted.
func get_container() -> Node3D:
	return _ensure_container()


func _weather_state() -> DecalEntry.Weather:
	if snow >= 0.4:
		return DecalEntry.Weather.SNOW
	if wetness >= 0.4:
		return DecalEntry.Weather.WET
	return DecalEntry.Weather.DRY


func _find_origin(delta: float) -> void:
	if not ClassDB.class_exists(&"FloatingOrigin") or get_tree() == null:
		return
	if _origin_node != null and is_instance_valid(_origin_node):
		return
	_origin_node = null
	_origin_search_timer -= delta
	if _origin_search_timer > 0.0:
		return
	_origin_search_timer = 2.0
	var found := get_tree().root.find_children("*", "FloatingOrigin", true, false)
	if not found.is_empty():
		_origin_node = found[0]
		_origin_node.connect(&"origin_shifted", func(displacement: Vector3, _cells: Vector3i) -> void: shift_world(displacement))


func _follow_weather(delta: float) -> void:
	if not follow_surface_weather or not ClassDB.class_exists(&"SurfaceWeather"):
		return
	if _weather_node != null and not is_instance_valid(_weather_node):
		_weather_node = null
	if _weather_node == null:
		_weather_search_timer -= delta
		if _weather_search_timer > 0.0 or get_tree() == null:
			return
		_weather_search_timer = 2.0
		var found := get_tree().root.find_children("*", "SurfaceWeather", true, false)
		if found.is_empty():
			return
		_weather_node = found[0]
	var new_wet := clampf(float(_weather_node.get("wetness")), 0.0, 1.0)
	var new_snow := clampf(float(_weather_node.get("snow")), 0.0, 1.0)
	if not is_equal_approx(new_wet, wetness):
		wetness = new_wet
	if not is_equal_approx(new_snow, snow):
		snow = new_snow


# --- per frame --------------------------------------------------------------------------

func _update_records() -> void:
	for i in range(_records.size() - 1, -1, -1):
		var record := _records[i]
		if not is_instance_valid(record.node):
			_records.remove_at(i)
			continue
		var age := _time - record.born
		var alpha := 1.0
		if record.fade_in > 0.0 and age < record.fade_in:
			alpha = age / record.fade_in
		if record.lifetime > 0.0:
			if age >= record.lifetime:
				_remove(record)
				continue
			if record.fade_out > 0.0 and age > record.lifetime - record.fade_out:
				alpha = minf(alpha, (record.lifetime - age) / record.fade_out)
		if not is_equal_approx(alpha, record.alpha) or _look_dirty:
			record.alpha = alpha
			_apply_look(record)
	_look_dirty = false


func _apply_look(record: DecalRecord) -> void:
	var style := record.style
	var brightness := 1.0 - 0.5 * style.wet_darkening * wetness
	var alpha := record.alpha
	if style.hidden_by_snow:
		alpha *= 1.0 - smoothstep(0.5, 0.9, snow)
	var node := record.node
	if record.technique == Technique.MESH:
		# GeometryInstance3D.transparency only works in Forward+, so a fading mesh decal gets a material of
		# its own (the textures stay shared) and fades through its colour.
		var mesh_node := node as MeshInstance3D
		if alpha < 0.999 and not record.own_material:
			mesh_node.material_override = (mesh_node.material_override as StandardMaterial3D).duplicate()
			record.own_material = true
		if record.own_material:
			var material := mesh_node.material_override as StandardMaterial3D
			material.albedo_color = Color(1.0, 1.0, 1.0, clampf(alpha, 0.0, 1.0))
	else:
		var decal := node as Decal
		decal.modulate = Color(record.tint.r * brightness, record.tint.g * brightness, record.tint.b * brightness, record.tint.a * alpha)
		decal.emission_energy = record.emission * alpha


func _update_budget() -> void:
	var camera := get_viewport().get_camera_3d() if get_viewport() != null else null
	if camera == null:
		return
	var camera_position := camera.global_position
	var forward := -camera.global_transform.basis.z
	var far_squared := max_distance * max_distance
	var candidates: Array = []
	for record in _records:
		var node := record.node
		if not is_instance_valid(node):
			continue
		var offset := _world_position(node) - camera_position
		var too_far := offset.length_squared() > far_squared
		var behind := offset.dot(forward) < -record.width
		if record.technique == Technique.MESH:
			node.visible = not too_far
			continue
		if too_far:
			_set_budget_hidden(record, true)
		elif behind:
			# Behind the camera costs nothing and stays on.
			_set_budget_hidden(record, false)
		else:
			# Score: near and important first.
			candidates.append([offset.length() / record.priority, record])
	candidates.sort_custom(func(a, b): return a[0] < b[0])
	var budget := projected_budget()
	for i in range(candidates.size()):
		_set_budget_hidden(candidates[i][1], i >= budget)


func _set_budget_hidden(record: DecalRecord, hidden: bool) -> void:
	record.hidden_by_budget = hidden
	if record.node.visible == hidden:
		record.node.visible = not hidden


func _remove(record: DecalRecord) -> void:
	_records.erase(record)
	var node := record.node
	if not is_instance_valid(node):
		return
	decal_removed.emit(node)
	var parent := node.get_parent()
	if parent != null:
		parent.remove_child(node)
	if node is Decal and _pool.size() < POOL_LIMIT:
		node.visible = true
		_pool.append(node)
	else:
		node.queue_free()
