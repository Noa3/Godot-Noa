@tool
extends EditorPlugin
## Decal Kit in the editor: the "Decal Kit" panel on the right and the painting in the 3D view.
## The runtime part (DecalManager and the rest) needs no plugin; this only adds the editor tool.

var _panel: DecalPanel
var _layer: DecalLayer3D
var _ghost: Decal
var _stroke_last := Vector3.INF
var _stroking := false
var _triangle_meshes := {}


func _enter_tree() -> void:
	_panel = DecalPanel.new()
	_panel.name = "Decal Kit"
	_panel.examples_requested.connect(_make_example_library)
	add_control_to_dock(DOCK_SLOT_RIGHT_BL, _panel)


func _exit_tree() -> void:
	_remove_ghost()
	if _panel != null:
		remove_control_from_docks(_panel)
		_panel.queue_free()
		_panel = null


func _handles(object: Object) -> bool:
	return object is DecalLayer3D


func _edit(object: Object) -> void:
	_layer = object as DecalLayer3D
	_remove_ghost()
	if _panel != null:
		_panel.set_layer(_layer)


func _make_visible(visible: bool) -> void:
	if not visible:
		_remove_ghost()


func _forward_3d_gui_input(camera: Camera3D, event: InputEvent) -> int:
	if _layer == null or _panel == null or not _panel.painting:
		return EditorPlugin.AFTER_GUI_INPUT_PASS
	if event is InputEventMouseMotion:
		var hit := _pick(camera, event.position)
		_update_ghost(hit)
		if _stroking and not hit.is_empty() and _panel.erase == false:
			_stroke_to(hit)
		return EditorPlugin.AFTER_GUI_INPUT_STOP if _stroking else EditorPlugin.AFTER_GUI_INPUT_PASS
	if event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT:
		if event.pressed:
			var hit := _pick(camera, event.position)
			if hit.is_empty():
				return EditorPlugin.AFTER_GUI_INPUT_PASS
			_stroking = true
			_stroke_last = Vector3.INF
			if _panel.erase:
				erase_at(hit["position"])
			else:
				_stroke_to(hit)
			return EditorPlugin.AFTER_GUI_INPUT_STOP
		if _stroking:
			_stroking = false
			return EditorPlugin.AFTER_GUI_INPUT_STOP
	return EditorPlugin.AFTER_GUI_INPUT_PASS


func _stroke_to(hit: Dictionary) -> void:
	var at: Vector3 = hit["position"]
	if _stroke_last != Vector3.INF and _stroke_last.distance_to(at) < _panel.spacing:
		return
	_stroke_last = at
	place(hit)


## Place one decal at a pick result ({position, normal, mesh}) with the panel's settings.
func place(hit: Dictionary) -> Node3D:
	var style := _panel.get_style()
	if style == null or not style.is_usable() or _layer == null:
		return null
	var root := EditorInterface.get_edited_scene_root()
	var variant := style.pick_variant(randf())
	_externalize(variant)
	var width := _panel.decal_size * variant.size_scale * randf_range(1.0 - _panel.size_jitter, 1.0 + _panel.size_jitter)
	var length := width * style.aspect
	var size := DecalPainter.box_size(style, width, length)
	var angle := randf() * TAU if _panel.random_rotation else deg_to_rad(_panel.decal_rotation)
	var xf := DecalPainter.surface_transform(hit["position"], hit["normal"], Vector3.ZERO, angle)
	var node: Node3D = null
	if _panel.as_mesh:
		var meshes: Array = []
		for mesh_instance in _edited_meshes():
			if mesh_instance.global_transform * mesh_instance.mesh.get_aabb() != AABB() and (mesh_instance.global_transform * mesh_instance.mesh.get_aabb()).grow(size.length() * 0.5).has_point(xf.origin):
				meshes.append(mesh_instance)
		var tint := style.tint_a.lerp(style.tint_b, randf())
		node = DecalPainter.make_mesh_decal(meshes, xf, size, style, variant, tint)
		if node != null:
			node.set_meta(DecalLayer3D.META_STYLE, style.resource_path)
	if node == null:
		var decal := Decal.new()
		DecalPainter.configure(decal, style, variant, size)
		decal.modulate = style.tint_a.lerp(style.tint_b, randf())
		node = decal
	node.name = "Decal"
	var undo := get_undo_redo()
	undo.create_action("Place decal")
	undo.add_do_method(_layer, &"add_child", node, true)
	undo.add_do_property(node, &"owner", root)
	undo.add_do_property(node, &"global_transform", xf)
	undo.add_do_reference(node)
	undo.add_undo_method(_layer, &"remove_child", node)
	undo.commit_action()
	return node


## Removes the decal nearest to [param position] (within its own size).
func erase_at(position: Vector3) -> bool:
	if _layer == null:
		return false
	var best: Node3D = null
	var best_distance := INF
	for decal in _layer.get_decals():
		var reach := 0.3
		if decal is Decal:
			reach = maxf((decal as Decal).size.x, (decal as Decal).size.z) * 0.5
		var distance := decal.global_position.distance_to(position)
		if distance <= reach and distance < best_distance:
			best_distance = distance
			best = decal
	if best == null:
		return false
	var undo := get_undo_redo()
	undo.create_action("Erase decal")
	undo.add_do_method(_layer, &"remove_child", best)
	undo.add_undo_method(_layer, &"add_child", best, true)
	undo.add_undo_property(best, &"owner", EditorInterface.get_edited_scene_root())
	undo.add_undo_reference(best)
	undo.commit_action()
	return true


## Saves the example library (see DecalExamples) as one file and hands it to the selected layer, so that scenes refer
## to the file instead of carrying the textures.
func _make_example_library() -> void:
	var path := "res://decal_kit_examples.tres"
	var library := DecalExamples.library()
	for entry in library.entries:
		for variant in entry.style.variants:
			_externalize(variant)
	if ResourceSaver.save(library, path) != OK:
		push_error("Decal Kit: could not save %s" % path)
		return
	var saved := ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_REPLACE) as DecalLibrary
	if _layer != null and saved != null:
		_layer.library = saved
		EditorInterface.mark_scene_as_unsaved()
		_panel.set_layer(_layer)
	print("Decal Kit: example library saved as %s" % path)


## Textures that were drawn by code (the examples) have no file. Saved into the scene they would be
## copied into every scene file, so they are saved once as resources below res://decal_kit_textures/
## and the scene refers to those files.
func _externalize(variant: DecalVariant) -> void:
	variant.albedo = _external_texture(variant.albedo)
	variant.normal = _external_texture(variant.normal)
	variant.orm = _external_texture(variant.orm)
	variant.emission = _external_texture(variant.emission)


func _external_texture(texture: Texture2D) -> Texture2D:
	if texture == null or not (texture is ImageTexture):
		return texture
	# A texture with a file of its own can be referred to by any scene. One that is part of another
	# resource or scene file (its path contains "::") would be copied into every scene, so it gets a file.
	if texture.resource_path != "" and not texture.resource_path.contains("::"):
		return texture
	var image := texture.get_image()
	var path := "res://decal_kit_textures/tex_%x.res" % hash(image.get_data())
	if FileAccess.file_exists(path):
		return load(path)
	DirAccess.make_dir_recursive_absolute("res://decal_kit_textures")
	if ResourceSaver.save(texture, path) == OK:
		texture.take_over_path(path)
	return texture


# --- picking ----------------------------------------------------------------------------

func _edited_meshes() -> Array[MeshInstance3D]:
	var result: Array[MeshInstance3D] = []
	var root := EditorInterface.get_edited_scene_root()
	if root == null:
		return result
	for node in root.find_children("*", "MeshInstance3D", true, false):
		var instance := node as MeshInstance3D
		if instance.mesh == null or (_layer != null and _layer.is_ancestor_of(instance)):
			continue
		result.append(instance)
	return result


func _pick(camera: Camera3D, screen: Vector2) -> Dictionary:
	var from := camera.project_ray_origin(screen)
	var direction := camera.project_ray_normal(screen)
	var best := {}
	var best_distance := INF
	for instance in _edited_meshes():
		if not instance.is_visible_in_tree():
			continue
		var tm := _triangles_of(instance.mesh)
		if tm == null:
			continue
		var to_local := instance.global_transform.affine_inverse()
		var local_from := to_local * from
		var local_dir := (to_local.basis * direction).normalized()
		var result := tm.intersect_ray(local_from, local_dir)
		if result.is_empty():
			continue
		var world_position: Vector3 = instance.global_transform * (result["position"] as Vector3)
		var distance := from.distance_to(world_position)
		if distance < best_distance:
			best_distance = distance
			var normal_world: Vector3 = (instance.global_transform.basis.inverse().transposed() * (result["normal"] as Vector3)).normalized()
			if normal_world.dot(direction) > 0.0:
				normal_world = -normal_world
			best = {"position": world_position, "normal": normal_world, "mesh": instance}
	return best


func _triangles_of(mesh: Mesh) -> TriangleMesh:
	var key := mesh.get_instance_id()
	if not _triangle_meshes.has(key):
		_triangle_meshes[key] = mesh.generate_triangle_mesh()
	return _triangle_meshes[key]


# --- preview ----------------------------------------------------------------------------

func _update_ghost(hit: Dictionary) -> void:
	if hit.is_empty() or _panel == null or _layer == null or _panel.erase:
		_remove_ghost()
		return
	var style := _panel.get_style()
	if style == null or not style.is_usable():
		_remove_ghost()
		return
	if _ghost == null or not is_instance_valid(_ghost):
		_ghost = Decal.new()
		_ghost.name = "DecalKitGhost"
		_layer.add_child(_ghost)  # no owner: never saved
	var variant := style.variant_at(0)
	var width := _panel.decal_size * variant.size_scale
	DecalPainter.configure(_ghost, style, variant, DecalPainter.box_size(style, width, width * style.aspect))
	_ghost.modulate = Color(1.0, 1.0, 1.0, 0.65)
	_ghost.global_transform = DecalPainter.surface_transform(hit["position"], hit["normal"], Vector3.ZERO, deg_to_rad(_panel.decal_rotation))


func _remove_ghost() -> void:
	if _ghost != null and is_instance_valid(_ghost):
		if _ghost.get_parent() != null:
			_ghost.get_parent().remove_child(_ghost)
		_ghost.queue_free()
	_ghost = null
