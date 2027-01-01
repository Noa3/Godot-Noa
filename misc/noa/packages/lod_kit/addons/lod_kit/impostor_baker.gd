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
## Anything else comes out gray: give the baker a [code]material_converter[/code] for such materials.
## A root's meta value "lod_through" (0..1) is the light that comes through its leaves (0 = needles, wood).
##
## All 64 pictures of one object are rendered in the same frame (one small viewport per direction), so
## a whole forest of variants bakes in a second or two.

const CAPTURE := preload("res://addons/lod_kit/impostor_capture.gdshader")

## How many frames to wait for the viewports to draw.
const WAIT_FRAMES := 4


## Bakes [param roots] into an atlas. [param host] is a node that is in the scene tree (the viewports
## are added below it and removed again). [param material_converter] is an optional
## [code]func(source: Material, mode: int) -> ShaderMaterial[/code] that makes the capture material for a
## surface (mode 0 = albedo, 1 = normal, 2 = depth; use impostor_capture.gdshader).
##
## [param options] (all optional):
## [br]- [code]sphere[/code]: bool, or an Array of bool per root. Views from all sides instead of the upper
## hemisphere only (floating islands, anything seen from below). Default false.
## [br]- [code]views[/code]: Array with one entry per root, a PackedByteArray of grid x grid (index i + j * grid,
## 1 = bake this view) or null for all views. Views that cannot be seen from where the camera can be are left
## out, which saves memory; the shader falls back to the nearest baked view. See
## [method ImpostorMath.views_from_positions].
## [br]- [code]margin[/code]: cells added around the wanted views as a safety margin. Default 1.
## [br]- [code]page_frames[/code]: frames per page side (page = page_frames * frame pixels). Default 8.
## [br]- [code]depth[/code]: bake depth (normal alpha) for the parallax step. Default true.
## [br]- [code]compress[/code]: an Image.CompressMode (for example Image.COMPRESS_BPTC) for the pages, or -1
## for none. Default -1. Compressed pages are 4 to 8 times smaller; pick a mode your target GPUs support.
## [br]- [code]alpha_mips[/code]: keep the coverage of every picture in the smaller mip levels (alpha-tested foliage
## otherwise thins out and fades at a distance). Default false.
## [br]- [code]strips[/code]: store which columns of every picture hold something, so that [LodForest] can draw
## the impostors as tight strips instead of a full quad (the same picture on far fewer pixels). Default true.
@warning_ignore("integer_division")
static func bake(host: Node, roots: Array[Node3D], grid := 8, frame := 128, supersample := 2,
		material_converter := Callable(), options := {}) -> ImpostorAtlas:
	assert(host.is_inside_tree(), "the host node must be in the scene tree")
	assert(roots.size() <= ImpostorAtlas.MAX_VARIANTS, "too many variants")
	var page_frames: int = options.get("page_frames", 8)
	var with_depth: bool = options.get("depth", true)
	var compress: int = options.get("compress", -1)
	var margin: int = options.get("margin", 1)
	var alpha_mips: bool = options.get("alpha_mips", false)
	var with_strips: bool = options.get("strips", true) and grid >= 3 and (grid - 1) * (grid - 1) * ImpostorMath.STRIP_BANDS <= ImpostorMath.STRIP_MAX_WIDTH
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
	atlas.page_frames = page_frames
	atlas.baked_by = "%s;1.2.0" % RenderingServer.get_current_rendering_method()
	var sphere_option: Variant = options.get("sphere", false)
	var views_option: Array = options.get("views", [])
	atlas.alpha_mips = alpha_mips
	atlas.strip_bands = ImpostorMath.STRIP_BANDS if with_strips else 0
	var frames_albedo: Array[Image] = []  # all baked pictures, in slot order
	var frames_normal: Array[Image] = []
	for index in roots.size():
		var root := roots[index]
		var sphere: bool = sphere_option[index] if sphere_option is Array else bool(sphere_option)
		var wanted := PackedByteArray()
		if index < views_option.size() and views_option[index] is PackedByteArray:
			wanted = ImpostorMath.widen_mask(views_option[index], grid, margin)
		else:
			wanted.resize(grid * grid)
			wanted.fill(1)
		var model := root.duplicate() as Node3D
		model.transform = Transform3D.IDENTITY
		holder.add_child(model)
		var surfaces := _collect_surfaces(model)
		var aabb := _bounds(model)
		var center := aabb.get_center()
		var radius := aabb.size.length() * 0.5
		var slots := PackedInt32Array()
		slots.resize(grid * grid)
		slots.fill(-1)
		for k in grid * grid:
			viewports[k].size = Vector2i(size, size)
		var captured: Array = []  # per mode: Dictionary k -> Image
		for mode in (3 if with_depth else 2):
			for s in surfaces:
				var material: ShaderMaterial = null
				if material_converter.is_valid():
					material = material_converter.call(s.material, mode)
				if material == null:
					material = capture_material(s.material, mode)
				if mode == 2:
					material.set_shader_parameter("depth_origin", radius)
					material.set_shader_parameter("depth_scale", 1.0 / (2.0 * radius))
				(s.node as MeshInstance3D).set_surface_override_material(s.surface, material)
			for k in grid * grid:
				if wanted[k] == 0:
					continue
				var d := ImpostorMath.frame_dir(k % grid, k / grid, grid, sphere)
				var camera := cameras[k]
				camera.size = radius * 2.0
				camera.near = 0.05
				camera.far = radius * 4.0 + 1.0
				camera.global_transform = Transform3D(ImpostorMath.capture_basis(d), center + d * (radius * 2.0))
				viewports[k].render_target_update_mode = SubViewport.UPDATE_ONCE
			for w in WAIT_FRAMES:
				await RenderingServer.frame_post_draw
			var pictures := {}
			for k in grid * grid:
				if wanted[k] == 0:
					continue
				var picture := viewports[k].get_texture().get_image()
				picture.convert(Image.FORMAT_RGBA8)
				if mode != 2:
					picture.fix_alpha_edges()
				if supersample > 1:
					picture.resize(frame, frame, Image.INTERPOLATE_LANCZOS)
				pictures[k] = picture
			captured.append(pictures)
		for k in grid * grid:
			if wanted[k] == 0:
				continue
			var albedo_frame: Image = captured[0][k]
			var normal_frame: Image = captured[1][k]
			for y in frame:
				for x in frame:
					var c := normal_frame.get_pixel(x, y)
					if with_depth:
						c.a = (captured[2][k] as Image).get_pixel(x, y).r if albedo_frame.get_pixel(x, y).a > 0.0 else 0.0
					else:
						c.a = albedo_frame.get_pixel(x, y).a
					normal_frame.set_pixel(x, y, c)
			slots[k] = frames_albedo.size()
			frames_albedo.append(albedo_frame)
			frames_normal.append(normal_frame)
		atlas.variants.append({
			"center": center,
			"radius": radius,
			"height": aabb.end.y,
			"through": float(root.get_meta("lod_through", 0.0)),
			"sphere": sphere,
			"parallax": 1.0 if with_depth else 0.0,
			"slots": slots,
		})
		if with_strips:
			atlas.strips.append_array(await _bake_silhouettes(viewports, cameras, surfaces, material_converter, center, radius, grid, frame, sphere))
		holder.remove_child(model)
		model.free()
	group.queue_free()
	await tree.process_frame

	# Pack the pictures into pages.
	var per_page := page_frames * page_frames
	var page_count := maxi((frames_albedo.size() + per_page - 1) / per_page, 1)
	var page_size := page_frames * frame
	var albedo_pages: Array[Image] = []
	var normal_pages: Array[Image] = []
	for p in page_count:
		albedo_pages.append(Image.create_empty(page_size, page_size, false, Image.FORMAT_RGBA8))
		normal_pages.append(Image.create_empty(page_size, page_size, false, Image.FORMAT_RGBA8))
	for slot in frames_albedo.size():
		var rect := ImpostorMath.slot_rect(slot, page_frames)
		var at := Vector2i(rect.y * frame, rect.z * frame)
		albedo_pages[rect.x].blit_rect(frames_albedo[slot], Rect2i(0, 0, frame, frame), at)
		normal_pages[rect.x].blit_rect(frames_normal[slot], Rect2i(0, 0, frame, frame), at)
	for p in page_count:
		albedo_pages[p].generate_mipmaps()
		normal_pages[p].generate_mipmaps()
		if alpha_mips:
			albedo_pages[p] = ImpostorMath.keep_coverage_in_mips(albedo_pages[p], frame, page_frames)
		if compress >= 0:
			albedo_pages[p].compress(compress as Image.CompressMode, Image.COMPRESS_SOURCE_SRGB)
			normal_pages[p].compress(compress as Image.CompressMode, Image.COMPRESS_SOURCE_GENERIC)
	var albedo_array := Texture2DArray.new()
	albedo_array.create_from_images(albedo_pages)
	var normal_array := Texture2DArray.new()
	normal_array.create_from_images(normal_pages)
	atlas.albedo = albedo_array
	atlas.normal = normal_array
	return atlas


## The strip records of one object: for every patch of four neighbouring views and every band, the columns
## the silhouette covers from any direction in the patch. The silhouette is rendered the way the impostor
## quad sees it (camera facing the object, up = world up) from the corners, edge middles and middle of every
## patch, at twice the picture size, and the patch takes the union.
@warning_ignore("integer_division")
static func _bake_silhouettes(viewports: Array[SubViewport], cameras: Array[Camera3D], surfaces: Array[Dictionary],
		material_converter: Callable, center: Vector3, radius: float, grid: int, frame: int, sphere: bool) -> PackedByteArray:
	for s in surfaces:
		var material: ShaderMaterial = null
		if material_converter.is_valid():
			material = material_converter.call(s.material, 0)
		if material == null:
			material = capture_material(s.material, 0)
		(s.node as MeshInstance3D).set_surface_override_material(s.surface, material)
	var lattice := 2 * (grid - 1) + 1  # half-cell steps
	var records: Array[PackedByteArray] = []
	records.resize(lattice * lattice)
	var side := maxi(frame * 2, 64)  # twice the picture size: thin parts must not fall between the pixels
	var total := lattice * lattice
	var batch := viewports.size()
	var at := 0
	while at < total:
		var count := mini(batch, total - at)
		for n in count:
			var index := at + n
			var cell := Vector2(index % lattice, index / lattice) * 0.5
			var d := ImpostorMath.cell_dir(cell, grid, sphere)
			viewports[n].size = Vector2i(side, side)
			var camera := cameras[n]
			camera.size = radius * 2.0
			camera.near = 0.05
			camera.far = radius * 4.0 + 1.0
			camera.global_transform = Transform3D(ImpostorMath.capture_basis(d), center + d * (radius * 2.0))
			viewports[n].render_target_update_mode = SubViewport.UPDATE_ONCE
		for w in WAIT_FRAMES:
			await RenderingServer.frame_post_draw
		for n in count:
			var picture := viewports[n].get_texture().get_image()
			records[at + n] = ImpostorMath.strips_of_picture(picture)
		at += count
	var bands := ImpostorMath.STRIP_BANDS
	var out := PackedByteArray()
	out.resize((grid - 1) * (grid - 1) * bands * 2)
	for pj in grid - 1:
		for pi in grid - 1:
			for m in bands:
				var lo := 255
				var hi := 0
				for b in 3:
					for a in 3:
						var record := records[(pi * 2 + a) + (pj * 2 + b) * lattice]
						if record[m * 2 + 1] >= record[m * 2]:
							lo = mini(lo, record[m * 2])
							hi = maxi(hi, record[m * 2 + 1])
				var slot := ((pi + pj * (grid - 1)) * bands + m) * 2
				out[slot] = lo
				out[slot + 1] = hi
	return out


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
		# A material override would win over the capture materials set per surface (this is a copy).
		instance.material_override = null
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
