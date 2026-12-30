@tool
class_name SoftBodyRig3D
extends Node
## Makes parts of a skinned character soft. Point [member mesh_instance] at the character's
## MeshInstance3D and add one [SoftRegion3D] per soft part as a child. When the game starts, the rig
## builds a small lattice for every region, simulates it on worker threads, and lets the mesh follow:
## the mesh gets two extra vertex attributes and its material gets a vertex displacement, so the
## skinning (and the blend shapes) of the character stay as they are.
##
## The rig never changes the mesh resource on disk: it swaps in a copy while the game runs and puts the
## original back when it leaves the tree. Skinned and unskinned meshes work.
##
## Costs are bounded: the quality level sets the fineness, the [SoftBodyManager] lets rigs that are far
## away or over the budget sleep (the mesh then shows the plain skinned pose), and a region at rest costs
## nothing.

signal rebuilt

enum QualityChoice { INHERIT, LOW, MEDIUM, HIGH, ULTRA }
## What the surfaces get as material: the original material with the displacement added (CONVERT), the
## kit's plain skin material (SOFT_SKIN), or nothing (KEEP: the material's shader already calls
## soft_displace(), see soft_displace.gdshaderinc).
enum MaterialMode { CONVERT, SOFT_SKIN, KEEP }

## The character's MeshInstance3D.
@export var mesh_instance: NodePath
## The skeleton, when it cannot be found from the mesh instance.
@export var skeleton: NodePath
@export var enabled := true:
	set(value):
		enabled = value
		if is_inside_tree() and not Engine.is_editor_hint():
			_request_rebuild()
@export var material_mode := MaterialMode.CONVERT
## Height of the character in metres. The lattice cells scale with it.
@export_range(0.05, 50.0, 0.05, "or_greater", "suffix:m") var character_height := 1.75
@export var quality := QualityChoice.INHERIT:
	set(value):
		quality = value
		if is_inside_tree() and not Engine.is_editor_hint():
			_request_rebuild()
## Wind or another steady push on all regions of the rig, in metres per second squared.
@export var external_acceleration := Vector3.ZERO
## Shapes of the world that the regions bump into (SoftCollider3D nodes anywhere in the scene).
@export var use_scene_colliders := true
@export_group("Budget")
## Rigs with a higher priority keep simulating when there is a shortage (the player: 10).
@export var priority := 0
## Never sleeps because of distance or view (still counts for the budget).
@export var always_active := false
@export_range(0.1, 10.0, 0.1, "or_greater") var sleep_distance_scale := 1.0

var _mi: MeshInstance3D
var _skel: Skeleton3D
var _data: SoftMeshData
var _regions: Array[SoftRegion3D] = []
var _original_mesh: Mesh
var _original_overrides: Array[Material] = []
var _original_material_override: Material
var _blend_values := PackedFloat32Array()
var _materials: Array[ShaderMaterial] = []
var _atlas: ImageTexture3D
var _atlas_size := Vector3i.ONE
var _atlas_buffer := PackedFloat32Array()
var _binds_bone := PackedInt32Array()
var _binds_pose: Array[Transform3D] = []
## Skeleton-space skin matrices (pose * bind) per skin bind index, refreshed after every skeleton update
## (modifiers such as IK and spring bones are applied by then).
var _skin_mats: Array[Transform3D] = []
var _used_binds := PackedInt32Array()
var _tasks: Array[int] = []
var _built := false
var _rebuild_queued := false
var _wanted_awake := true
var _amount := 1.0
var _shown_amount := -1.0
var _frames := 0
var _quality_in_use := SoftSettings.Quality.HIGH
var _center := Vector3.ZERO
var _radius := 1.0
var _offscreen_time := 0.0
var _threads := true
var _sim_usec := 0


func _enter_tree() -> void:
	add_to_group(&"noa_soft_rigs")


func _ready() -> void:
	if Engine.is_editor_hint():
		return
	set_process(true)
	_rebuild()
	SoftBodyManager.ensure(get_tree()).register(self)


func _exit_tree() -> void:
	if Engine.is_editor_hint():
		return
	var manager := SoftBodyManager.instance
	if manager != null:
		manager.unregister(self)
	_teardown()


func _get_configuration_warnings() -> PackedStringArray:
	var warnings := PackedStringArray()
	if get_node_or_null(mesh_instance) as MeshInstance3D == null:
		warnings.append(tr("Mesh Instance must point to the character's MeshInstance3D."))
	var regions := 0
	for child in get_children():
		if child is SoftRegion3D:
			regions += 1
	if regions == 0:
		warnings.append(tr("Add a SoftRegion3D as a child for every soft part and paint its weights."))
	return warnings


## The quality level that this rig is built with now.
func get_effective_quality() -> SoftSettings.Quality:
	if quality == QualityChoice.INHERIT:
		return SoftSettings.get_quality()
	return (quality - 1) as SoftSettings.Quality


## Builds the rig again (after changing regions, masks or the mesh). The soft parts start from rest.
func rebuild() -> void:
	_rebuild_queued = false
	_rebuild()


func get_regions() -> Array[SoftRegion3D]:
	return _regions


func is_built() -> bool:
	return _built


func is_awake() -> bool:
	return _wanted_awake


## What the [SoftBodyManager] asks for. A sleeping rig fades its displacement out and costs nothing.
## How much detail the simulation gets: 0 = full, 1 = half the small steps, 2 = a quarter of them and
## only every second frame. The [SoftBodyManager] sets it from the distance to the camera.
var detail_level := 0
var _pending_dt := 0.0


func set_detail_level(level: int) -> void:
	detail_level = clampi(level, 0, 2)


func set_wanted_awake(wanted: bool) -> void:
	if wanted and not _wanted_awake:
		for region in _regions:
			region.job_first = true
	_wanted_awake = wanted


## The middle and the radius of the rig in the world (for the manager).
func get_world_center() -> Vector3:
	return _center


func get_bounding_radius() -> float:
	return _radius


## Number of active regions that simulate now.
func get_active_region_count() -> int:
	return _regions.size() if _wanted_awake else 0


## Microseconds that the last frame's region jobs took together (measured on the worker threads).
func get_simulation_usec() -> int:
	return _sim_usec


func _request_rebuild() -> void:
	if _rebuild_queued:
		return
	_rebuild_queued = true
	rebuild.call_deferred()


func _on_quality_changed() -> void:
	if quality == QualityChoice.INHERIT:
		_request_rebuild()


# --- Building -----------------------------------------------------------------------------------

func _rebuild() -> void:
	_teardown()
	if Engine.is_editor_hint() or not enabled or not is_inside_tree():
		return
	_mi = get_node_or_null(mesh_instance) as MeshInstance3D
	if _mi == null or _mi.mesh == null:
		push_warning("SoftBodyRig3D: Mesh Instance does not point to a MeshInstance3D with a mesh.")
		return
	var mesh := _mi.mesh
	_data = SoftMeshData.from_mesh(mesh)
	if not _resolve_skin():
		return
	_quality_in_use = get_effective_quality()
	var scale := character_height / 1.75
	var cell := SoftSettings.cell_size_for(_quality_in_use) * scale
	var gravity_rest := _mi.global_transform.basis.inverse() * Vector3.DOWN
	for child in get_children():
		if child is SoftRegion3D and (child as SoftRegion3D).enabled:
			var region := child as SoftRegion3D
			if region.build(_data, cell, SoftSettings.max_particles_for(_quality_in_use), gravity_rest):
				_regions.append(region)
			else:
				push_warning("SoftBodyRig3D: region '%s' has no painted weights for this mesh (paint it again)." % region.name)
	if _regions.is_empty():
		return
	for region in _regions:
		region.bone_names = _bone_names_of(region)
	_layout_atlas()
	_make_mesh_and_materials()
	_threads = SoftSettings.use_worker_threads()
	_used_binds = PackedInt32Array()
	for region in _regions:
		for bind in region.slot_binds:
			if not _used_binds.has(bind):
				_used_binds.append(bind)
	_skin_mats.resize(_binds_bone.size())
	_refresh_skin_mats()
	if _skel != null:
		_skel.skeleton_updated.connect(_refresh_skin_mats)
	_built = true
	_amount = 1.0
	_frames = 0
	_update_bounds()
	# One synchronous job so that the first frame shows the rest pose.
	_launch(1.0 / 60.0)
	_join_tasks()
	_write_atlas()
	rebuilt.emit()


func _resolve_skin() -> bool:
	_binds_bone = PackedInt32Array()
	_binds_pose = []
	_skel = null
	if not _data.is_skinned():
		return true
	_skel = get_node_or_null(skeleton) as Skeleton3D
	if _skel == null:
		_skel = _mi.get_node_or_null(_mi.skeleton) as Skeleton3D
	if _skel == null:
		push_warning("SoftBodyRig3D: the mesh is skinned but no Skeleton3D was found (set Skeleton).")
		return false
	var skin: Skin = _mi.skin
	if skin == null and _mi.get_skin_reference() != null:
		skin = _mi.get_skin_reference().get_skin()
	if skin == null:
		skin = _skel.create_skin_from_rest_transforms()
	for i in skin.get_bind_count():
		var bone := skin.get_bind_bone(i)
		if bone < 0:
			bone = _skel.find_bone(skin.get_bind_name(i))
		_binds_bone.append(bone)
		_binds_pose.append(skin.get_bind_pose(i))
	return true


func _bone_names_of(region: SoftRegion3D) -> PackedStringArray:
	var names := PackedStringArray()
	if _skel == null:
		return names
	for bind in region.slot_binds:
		if bind >= 0 and bind < _binds_bone.size() and _binds_bone[bind] >= 0:
			names.append(_skel.get_bone_name(_binds_bone[bind]))
	return names


func _layout_atlas() -> void:
	var width := 0
	var height := 1
	var depth := 1
	for region in _regions:
		region.atlas_offset = width
		width += region.lattice.dims.x + 1
		height = maxi(height, region.lattice.dims.y)
		depth = maxi(depth, region.lattice.dims.z)
	_atlas_size = Vector3i(width, height, depth)
	_atlas_buffer = PackedFloat32Array()
	_atlas_buffer.resize(width * height * depth * 4)
	# Alpha = cell size of the region (the shader needs it for the slope of the displacement).
	for region in _regions:
		var dims := region.lattice.dims
		for z in dims.z:
			for y in dims.y:
				for x in dims.x + 1:
					_atlas_buffer[(((z * height) + y) * width + region.atlas_offset + x) * 4 + 3] = region.lattice.cell
	_atlas = ImageTexture3D.new()
	_atlas.create(Image.FORMAT_RGBAH, width, height, depth, false, _atlas_images())


func _atlas_images() -> Array[Image]:
	var images: Array[Image] = []
	var layer := _atlas_size.x * _atlas_size.y * 4
	for z in _atlas_size.z:
		var slice := _atlas_buffer.slice(z * layer, (z + 1) * layer)
		var image := Image.create_from_data(_atlas_size.x, _atlas_size.y, false, Image.FORMAT_RGBAF, slice.to_byte_array())
		image.convert(Image.FORMAT_RGBAH)
		images.append(image)
	return images


func _make_mesh_and_materials() -> void:
	var mesh := _mi.mesh
	_original_mesh = mesh
	var surface_count := mesh.get_surface_count()
	var custom_flags: int = (Mesh.ARRAY_CUSTOM_RGBA_FLOAT << Mesh.ARRAY_FORMAT_CUSTOM0_SHIFT) \
			| (Mesh.ARRAY_CUSTOM_RGBA_FLOAT << Mesh.ARRAY_FORMAT_CUSTOM1_SHIFT)
	var new_mesh := ArrayMesh.new()
	if mesh is ArrayMesh:
		for b in (mesh as ArrayMesh).get_blend_shape_count():
			new_mesh.add_blend_shape((mesh as ArrayMesh).get_blend_shape_name(b))
		new_mesh.blend_shape_mode = (mesh as ArrayMesh).blend_shape_mode
	# The weights of every region per surface.
	var weights: Array = []
	for region in _regions:
		var per_surface: Array[PackedFloat32Array] = []
		for s in surface_count:
			per_surface.append(region.mask.get_weights(s))
		weights.append(per_surface)
	for s in surface_count:
		var arrays: Array = (_data.surface_arrays[s] as Array).duplicate()
		var positions: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
		var count := positions.size()
		var custom0 := PackedFloat32Array()
		custom0.resize(count * 4)
		var custom1 := PackedFloat32Array()
		custom1.resize(count * 4)
		for v in count:
			var first := -1
			var second := -1
			var first_weight := 0.0
			var second_weight := 0.0
			for r in _regions.size():
				var w: float = (weights[r][s] as PackedFloat32Array)[v] * _regions[r].strength
				if w <= 0.004:
					continue
				if w > first_weight:
					second = first
					second_weight = first_weight
					first = r
					first_weight = w
				elif w > second_weight:
					second = r
					second_weight = w
			_write_custom(custom0, v, first, first_weight, positions[v])
			_write_custom(custom1, v, second, second_weight, positions[v])
		arrays[Mesh.ARRAY_CUSTOM0] = custom0
		arrays[Mesh.ARRAY_CUSTOM1] = custom1
		var flags := custom_flags
		if (mesh.surface_get_format(s) & Mesh.ARRAY_FLAG_USE_8_BONE_WEIGHTS) != 0:
			flags |= Mesh.ARRAY_FLAG_USE_8_BONE_WEIGHTS
		var blends: Array = []
		if mesh is ArrayMesh and (mesh as ArrayMesh).get_blend_shape_count() > 0:
			blends = (mesh as ArrayMesh).surface_get_blend_shape_arrays(s)
		new_mesh.add_surface_from_arrays(mesh.surface_get_primitive_type(s), arrays, blends, {}, flags)
		new_mesh.surface_set_name(s, mesh.surface_get_name(s) if mesh is ArrayMesh else "")
	new_mesh.custom_aabb = mesh.get_aabb().grow(0.2 * character_height / 1.75)
	# Materials.
	_original_overrides.clear()
	_materials.clear()
	_original_material_override = _mi.material_override
	for s in surface_count:
		_original_overrides.append(_mi.get_surface_override_material(s))
	if mesh is ArrayMesh:
		_blend_values.resize(_mi.get_blend_shape_count())
		for b in _blend_values.size():
			_blend_values[b] = _mi.get_blend_shape_value(b)
	_mi.mesh = new_mesh
	for b in _blend_values.size():
		_mi.set_blend_shape_value(b, _blend_values[b])
	if material_mode != MaterialMode.KEEP:
		for s in surface_count:
			var source: Material = _original_overrides[s]
			if source == null:
				source = mesh.surface_get_material(s)
			var material := SoftMaterials.make(source, material_mode == MaterialMode.CONVERT)
			SoftMaterials.connect_atlas(material, _atlas, _atlas_size)
			_materials.append(material)
			_mi.set_surface_override_material(s, material)
		if _original_material_override != null:
			var override := SoftMaterials.make(_original_material_override, material_mode == MaterialMode.CONVERT)
			SoftMaterials.connect_atlas(override, _atlas, _atlas_size)
			_materials.append(override)
			_mi.material_override = override
	else:
		# The user's own shaders: give them the atlas through shader parameters.
		for s in surface_count:
			var existing := _mi.get_active_material(s) as ShaderMaterial
			if existing != null:
				SoftMaterials.connect_atlas(existing, _atlas, _atlas_size)
				_materials.append(existing)


func _write_custom(target: PackedFloat32Array, vertex: int, region_index: int, weight: float, position: Vector3) -> void:
	if region_index < 0:
		return
	var region := _regions[region_index]
	var g := region.lattice.to_grid(position)
	var dims := region.lattice.dims
	if g.x < 0.0 or g.y < 0.0 or g.z < 0.0 or g.x > dims.x - 1 or g.y > dims.y - 1 or g.z > dims.z - 1:
		return
	target[vertex * 4] = region.atlas_offset + g.x
	target[vertex * 4 + 1] = g.y
	target[vertex * 4 + 2] = g.z
	target[vertex * 4 + 3] = weight


## Reads the skeleton's pose after its update (so that IK and spring bones count).
func _refresh_skin_mats() -> void:
	if _skel == null:
		return
	for bind in _used_binds:
		var bone := _binds_bone[bind]
		if bone >= 0:
			_skin_mats[bind] = _skel.get_bone_global_pose(bone) * _binds_pose[bind]


func _teardown() -> void:
	_join_tasks()
	if _skel != null and is_instance_valid(_skel) and _skel.skeleton_updated.is_connected(_refresh_skin_mats):
		_skel.skeleton_updated.disconnect(_refresh_skin_mats)
	if _built and is_instance_valid(_mi):
		_mi.mesh = _original_mesh
		for s in _original_overrides.size():
			_mi.set_surface_override_material(s, _original_overrides[s])
		_mi.material_override = _original_material_override
		for b in _blend_values.size():
			_mi.set_blend_shape_value(b, _blend_values[b])
	_built = false
	_regions.clear()
	_materials.clear()
	_original_overrides.clear()
	_mi = null
	_data = null
	_atlas = null


# --- Running ------------------------------------------------------------------------------------

func _process(delta: float) -> void:
	if not _built:
		return
	var target := 1.0 if _wanted_awake else 0.0
	_amount = move_toward(_amount, target, delta * 3.0)
	if not is_equal_approx(_amount, _shown_amount):
		_shown_amount = _amount
		for material in _materials:
			material.set_shader_parameter("soft_amount", _amount)
	if not _wanted_awake and _amount <= 0.0:
		return
	_join_tasks()
	_write_atlas()
	_frames += 1
	if _frames % 10 == 0:
		_update_bounds()
	_pending_dt += delta
	if detail_level >= 2 and _frames % 2 == 1:
		return
	var step_dt := _pending_dt
	_pending_dt = 0.0
	_launch(clampf(step_dt, 0.004, 0.05))


## Waits for the jobs of the last frame.
func _join_tasks() -> void:
	for id in _tasks:
		WorkerThreadPool.wait_for_task_completion(id)
	_tasks.clear()
	var total := 0
	for region in _regions:
		total += region.last_job_usec
	_sim_usec = total


## Takes a snapshot of the skeleton and the colliders and starts one job per region.
func _launch(delta: float) -> void:
	if _regions.is_empty() or not is_instance_valid(_mi):
		return
	var to_world := _mi.global_transform
	var to_out := to_world.basis.inverse()
	var colliders := _collect_colliders()
	var substeps := mini(SoftSettings.substeps_for(_quality_in_use) + int(delta > 0.03), 8)
	if detail_level > 0:
		substeps = maxi(1, int(ceil(float(substeps) / float(1 << detail_level))))
	var threaded := _threads and _regions.size() > 0
	for region in _regions:
		var mats: Array[Transform3D] = []
		for bind in region.slot_binds:
			var bone := _binds_bone[bind] if bind < _binds_bone.size() else -1
			if _skel != null and bone >= 0:
				mats.append(to_world * _skin_mats[bind])
			else:
				mats.append(to_world)
		if mats.is_empty():
			mats.append(to_world)
		region.job_mats = mats
		region.job_to_out = to_out
		region.job_dt = delta
		region.job_substeps = substeps
		region.job_gravity = Vector3(0.0, -9.8, 0.0) if not ProjectSettings.has_setting("physics/3d/default_gravity") else ProjectSettings.get_setting("physics/3d/default_gravity_vector", Vector3.DOWN) * float(ProjectSettings.get_setting("physics/3d/default_gravity", 9.8))
		region.job_external = external_acceleration
		_assign_colliders(region, colliders)
		if threaded:
			_tasks.append(WorkerThreadPool.add_task(region.run_timed))
		else:
			region.run_timed()


func _collect_colliders() -> Array:
	var list: Array = []
	if not use_scene_colliders or not is_inside_tree():
		return list
	for node in get_tree().get_nodes_in_group(SoftCollider3D.GROUP):
		var collider := node as SoftCollider3D
		if collider == null or not collider.enabled or not collider.is_inside_tree():
			continue
		list.append([collider.get_world_data(), collider.bone_name])
	return list


func _assign_colliders(region: SoftRegion3D, colliders: Array) -> void:
	var kinds := PackedInt32Array()
	var a := PackedVector3Array()
	var b := PackedVector3Array()
	var r := PackedFloat32Array()
	var center := region.get_particle_position(region.get_particle_count() / 2)
	var reach := region.lattice.cell * float(maxi(region.lattice.dims.x, maxi(region.lattice.dims.y, region.lattice.dims.z))) + 0.3
	for entry: Array in colliders:
		var data: Array = entry[0]
		if region.bone_names.has(entry[1]):
			continue
		var kind: int = data[0]
		if kind != SoftSolver.COLLIDER_PLANE:
			var closest: Vector3 = data[1]
			if kind == SoftSolver.COLLIDER_CAPSULE:
				var ab: Vector3 = data[2] - data[1]
				var l2 := ab.length_squared()
				closest = (data[1] as Vector3) + ab * clampf((center - data[1]).dot(ab) / l2, 0.0, 1.0) if l2 > 1e-12 else data[1]
			if center.distance_to(closest) > reach + float(data[3]):
				continue
		kinds.append(kind)
		a.append(data[1])
		b.append(data[2])
		r.append(data[3])
	region.job_colliders = [kinds, a, b, r]


## Copies the displacement of the regions that changed into the atlas and uploads it.
func _write_atlas() -> void:
	var any := false
	var w := _atlas_size.x
	var h := _atlas_size.y
	for region in _regions:
		if not region.changed:
			continue
		region.changed = false
		any = true
		var offset := region.atlas_offset
		var texel := region.particle_texel
		var disp := region.displacement
		for k in disp.size():
			var index := (((texel[k * 3 + 2] * h) + texel[k * 3 + 1]) * w + offset + texel[k * 3]) * 4
			var d := disp[k]
			_atlas_buffer[index] = d.x
			_atlas_buffer[index + 1] = d.y
			_atlas_buffer[index + 2] = d.z
	if any and _atlas != null:
		_atlas.update(_atlas_images())


func _update_bounds() -> void:
	if _regions.is_empty():
		return
	var lo := Vector3(INF, INF, INF)
	var hi := Vector3(-INF, -INF, -INF)
	for region in _regions:
		if region.get_particle_count() == 0:
			continue
		var p := region.get_particle_position(0)
		var q := region.get_particle_position(region.get_particle_count() - 1)
		lo = lo.min(p).min(q)
		hi = hi.max(p).max(q)
	_center = (lo + hi) * 0.5
	_radius = maxf((hi - lo).length() * 0.5 + 0.5, 0.5)
