class_name ImpostorBaker
extends RefCounted
## Bakes octahedral impostors: renders each object from grid x grid directions on the upper hemisphere
## into an albedo and a normal atlas (an [ImpostorAtlas]). Needs a real renderer (not --headless) and
## takes a few frames, so call it with await:
##
## [codeblock]
## var atlas := await ImpostorBaker.bake(self, [tree_a, tree_b])
## atlas.save_to("res://trees/impostors.res")
## [/codeblock]
##
## Every root is a Node3D whose MeshInstance3D descendants make up one object, standing on y = 0 as in
## the game. StandardMaterial3D surfaces are captured with their albedo texture, colour, alpha cut and
## normal map; a ShaderMaterial is captured when it has the parameters albedo_texture and albedo_color.
## Anything else comes out grey: give the baker a [code]material_converter[/code] for such materials.
## A root's meta value "lod_through" (0..1) is the light that comes through its leaves (0 = needles, wood).
##
## All 64 pictures of one object are rendered in the same frame (one small viewport per direction), so
## a whole forest of variants bakes in a second or two.

const CAPTURE := preload("res://addons/lod_kit/impostor_capture.gdshader")

## How many frames to wait for the viewports to draw.
const WAIT_FRAMES := 2


## Bakes [param roots] into an atlas. [param host] is a node that is in the scene tree (the viewports
## are added below it and removed again). [param material_converter] is an optional
## [code]func(source: Material, mode: int) -> ShaderMaterial[/code] that makes the capture material for a
## surface (mode 0 = albedo, 1 = normal; use impostor_capture.gdshader).
@warning_ignore("integer_division")
static func bake(host: Node, roots: Array[Node3D], grid := 8, frame := 128, supersample := 2,
		material_converter := Callable()) -> ImpostorAtlas:
	assert(host.is_inside_tree(), "the host node must be in the scene tree")
	assert(roots.size() <= ImpostorAtlas.MAX_VARIANTS, "too many variants")
	var tree := host.get_tree()
	var size := frame * supersample
	var world := World3D.new()
	var group := Node.new()
	group.name = "ImpostorBakeViewports"
	host.add_child(group)
	var viewports: Array[SubViewport] = []
	var cameras: Array[Camera3D] = []
	for k in grid * grid:
		var viewport := SubViewport.new()
		viewport.size = Vector2i(size, size)
		viewport.transparent_bg = true
		viewport.world_3d = world
		viewport.msaa_3d = Viewport.MSAA_DISABLED
		viewport.screen_space_aa = Viewport.SCREEN_SPACE_AA_DISABLED
		viewport.positional_shadow_atlas_size = 0
		viewport.render_target_update_mode = SubViewport.UPDATE_DISABLED
		var camera := Camera3D.new()
		camera.projection = Camera3D.PROJECTION_ORTHOGONAL
		viewport.add_child(camera)
		group.add_child(viewport)
		viewports.append(viewport)
		cameras.append(camera)
	var holder := Node3D.new()
	viewports[0].add_child(holder)

	var atlas := ImpostorAtlas.new()
	atlas.grid = grid
	atlas.frame = frame
	var albedo_images: Array[Image] = []
	var normal_images: Array[Image] = []
	for root in roots:
		var model := root.duplicate() as Node3D
		model.transform = Transform3D.IDENTITY
		holder.add_child(model)
		var surfaces := _collect_surfaces(model)
		var aabb := _bounds(model)
		var centre := aabb.get_center()
		var radius := aabb.size.length() * 0.5
		atlas.variants.append({
			"center": centre,
			"radius": radius,
			"height": aabb.end.y,
			"through": float(root.get_meta("lod_through", 0.0)),
		})
		var captured: Array[Image] = []
		for mode in 2:
			for s in surfaces:
				var material: ShaderMaterial = null
				if material_converter.is_valid():
					material = material_converter.call(s.material, mode)
				if material == null:
					material = capture_material(s.material, mode)
				(s.node as MeshInstance3D).set_surface_override_material(s.surface, material)
			for k in grid * grid:
				var d := ImpostorMath.frame_dir(k % grid, k / grid, grid)
				var camera := cameras[k]
				camera.size = radius * 2.0
				camera.near = 0.05
				camera.far = radius * 4.0 + 1.0
				camera.global_transform = Transform3D(ImpostorMath.capture_basis(d), centre + d * (radius * 2.0))
				viewports[k].render_target_update_mode = SubViewport.UPDATE_ONCE
			for w in WAIT_FRAMES:
				await RenderingServer.frame_post_draw
			var image := Image.create_empty(grid * frame, grid * frame, false, Image.FORMAT_RGBA8)
			for k in grid * grid:
				var picture := viewports[k].get_texture().get_image()
				picture.convert(Image.FORMAT_RGBA8)
				picture.fix_alpha_edges()
				if supersample > 1:
					picture.resize(frame, frame, Image.INTERPOLATE_LANCZOS)
				image.blit_rect(picture, Rect2i(0, 0, frame, frame), Vector2i((k % grid) * frame, (k / grid) * frame))
			captured.append(image)
		# The normal atlas carries the coverage of the albedo atlas.
		var albedo := captured[0]
		var normal := captured[1]
		for y in albedo.get_height():
			for x in albedo.get_width():
				var c := normal.get_pixel(x, y)
				c.a = albedo.get_pixel(x, y).a
				normal.set_pixel(x, y, c)
		albedo.generate_mipmaps()
		normal.generate_mipmaps()
		albedo_images.append(albedo)
		normal_images.append(normal)
		holder.remove_child(model)
		model.free()
	group.queue_free()
	await tree.process_frame
	var albedo_array := Texture2DArray.new()
	albedo_array.create_from_images(albedo_images)
	var normal_array := Texture2DArray.new()
	normal_array.create_from_images(normal_images)
	atlas.albedo = albedo_array
	atlas.normal = normal_array
	return atlas


## The capture material of a surface: [param mode] 0 draws the albedo, 1 the object-space normal.
static func capture_material(source: Material, mode: int) -> ShaderMaterial:
	var material := ShaderMaterial.new()
	material.shader = CAPTURE
	material.set_shader_parameter("capture_mode", mode)
	if source is StandardMaterial3D:
		var m := source as StandardMaterial3D
		material.set_shader_parameter("albedo_map", m.albedo_texture)
		material.set_shader_parameter("albedo_color", m.albedo_color)
		material.set_shader_parameter("vertex_color_as_albedo", m.vertex_color_use_as_albedo)
		material.set_shader_parameter("uv_scale", m.uv1_scale)
		if m.transparency == BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR:
			material.set_shader_parameter("alpha_cut", m.alpha_scissor_threshold)
		elif m.transparency != BaseMaterial3D.TRANSPARENCY_DISABLED:
			material.set_shader_parameter("alpha_cut", 0.5)
		if m.normal_enabled and m.normal_texture != null:
			material.set_shader_parameter("use_normal_map", true)
			material.set_shader_parameter("normal_map", m.normal_texture)
	elif source is ShaderMaterial:
		var m := source as ShaderMaterial
		var texture: Variant = m.get_shader_parameter("albedo_texture")
		if texture is Texture2D:
			material.set_shader_parameter("albedo_map", texture)
		var color: Variant = m.get_shader_parameter("albedo_color")
		if color is Color:
			material.set_shader_parameter("albedo_color", color)
		var cut: Variant = m.get_shader_parameter("alpha_cut")
		if cut is float:
			material.set_shader_parameter("alpha_cut", cut)
	else:
		material.set_shader_parameter("albedo_color", Color(0.5, 0.5, 0.5))
	return material


static func _collect_surfaces(model: Node3D) -> Array[Dictionary]:
	var surfaces: Array[Dictionary] = []
	for node in model.find_children("*", "MeshInstance3D", true, false):
		var instance := node as MeshInstance3D
		if instance.mesh == null:
			continue
		for s in instance.mesh.get_surface_count():
			surfaces.append({"node": instance, "surface": s, "material": instance.get_active_material(s)})
	return surfaces


static func _bounds(model: Node3D) -> AABB:
	var aabb := AABB()
	var first := true
	for node in model.find_children("*", "MeshInstance3D", true, false):
		var instance := node as MeshInstance3D
		if instance.mesh == null:
			continue
		var box: AABB = model.global_transform.affine_inverse() * instance.global_transform * instance.mesh.get_aabb()
		aabb = box if first else aabb.merge(box)
		first = false
	return aabb
