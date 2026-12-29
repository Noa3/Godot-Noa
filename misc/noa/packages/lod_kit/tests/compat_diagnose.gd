extends SceneTree
## Tells the possible reasons apart when impostors draw nothing in one renderer (seen on NVIDIA's OpenGL in the
## Compatibility renderer). It draws the same scene with variants of impostor.gdshader that each switch off one
## suspect and prints how many pixels are covered, then names the cause. Run it on the machine that fails:
##   godot --rendering-method gl_compatibility --path misc/noa/packages/lod_kit -s tests/compat_diagnose.gd
## Exit code 1 when the unmodified shader draws nothing. Needs a window (not --headless).

const AREA := 1536.0
const MIN_PIXELS := 30

# name, [old text, new text] pairs applied to the shader code, description of what it removes
var variants := [
	["base", [], "unmodified shader"],
	["solid quad", [["void fragment() {", "void fragment() {\n\tALBEDO = vec3(0.0);\n\tEMISSION = vec3(1.0);\n\tif (false) {"], ["__END__", "}"]], "every pixel of the quad is white: does the quad reach the screen at all (vertex stage, MultiMesh data, hidden band)"],
	["no fade discard", [["if (!lod_keep(band_scaled, cam_dist, lod_dither(FRAGCOORD.xy))) {", "if (false) {"]], "screen-door fade discards nothing (distance band, dither)"],
	["mip 0", [["float lod = slots.x >= 0.0 ? min(page_lod(c0.xy), 3.5) : 0.0;", "float lod = 0.0;"]], "always the finest mip (the mip chosen from derivatives is too coarse)"],
	["mip 2", [["float lod = slots.x >= 0.0 ? min(page_lod(c0.xy), 3.5) : 0.0;", "float lod = 2.0;"]], "fixed mip 2"],
	["no alpha cut", [["if (cov < 0.5) {", "if (false) {"]], "keep pixels whose blended coverage is low (alpha, view_table slots, page uv)"],
	["page uv", [["void fragment() {", "void fragment() {\n\tvec3 pc = slot_coord(max(slots.x, 0.0), frame_uv(dv0, q_obj, radius));\n\tALBEDO = vec3(0.0);\n\tEMISSION = vec3(pc.xy, 0.05);\n\tif (false) {"], ["__END__", "}"]], "page coordinates as colour (zero or constant = slots/view_table or frame_uv broken)"],
	["slot only", [["void fragment() {", "void fragment() {\n\tALBEDO = vec3(0.0);\n\tEMISSION = vec3(slots.x >= 0.0 ? 1.0 : 0.0, wts.x, 0.05);\n\tif (false) {"], ["__END__", "}"]], "red where view 0 has a baked slot, green = its weight (view_table texelFetch in the vertex stage)"],
	["weights", [["void fragment() {", "void fragment() {\n\tALBEDO = vec3(0.0);\n\tEMISSION = wts.xyz + vec3(0.02);\n\tif (false) {"], ["__END__", "}"]], "the four view weights as colour (black = all weights zero)"],
	["view 0 only", [["vec4 w = wts * vec4(a0.a, a1.a, a2.a, a3.a);", "vec4 w = vec4(a0.a, 0.0, 0.0, 0.0);"]], "only the first view, unweighted"],
	["tap mip 0", [["void fragment() {", "void fragment() {\n\tfloat a = tap(albedo_tex, slots.x, frame_uv(dv0, q_obj, radius), 0.0).a;\n\tALBEDO = vec3(0.0);\n\tEMISSION = vec3(a);\n\tif (a < 0.5) {\n\t\tdiscard;\n\t}\n\tif (false) {"], ["__END__", "}"]], "view 0 through tap(), no parallax, mip 0"],
	["corner_uv mip 0", [["void fragment() {", "void fragment() {\n\tfloat a = tap(albedo_tex, slots.x, corner_uv(slots.x, dv0, 0.0), 0.0).a;\n\tALBEDO = vec3(0.0);\n\tEMISSION = vec3(a);\n\tif (a < 0.5) {\n\t\tdiscard;\n\t}\n\tif (false) {"], ["__END__", "}"]], "view 0 through corner_uv() (parallax steps), mip 0"],
	["parallax", [["void fragment() {", "void fragment() {\n\tALBEDO = vec3(0.0);\n\tEMISSION = vec3(parallax * 0.5 + 0.02, 0.0, 0.0);\n\tif (false) {"], ["__END__", "}"]], "parallax strength as red (should be black or dim without a depth channel)"],
	["sum of weights", [["void fragment() {", "void fragment() {\n\tALBEDO = vec3(0.0);\n\tEMISSION = vec3((wts.x + wts.y + wts.z + wts.w) * 0.5);\n\tif (false) {"], ["__END__", "}"]], "expect 0.50 mean: weights add up to 1"],
	["coverage", [["if (cov < 0.5) {", "EMISSION = vec3(cov * 0.5 + 0.01);\n\tif (false) {"]], "blended coverage cov / 2 as colour (mean on the baked tree shape expected around 0.1-0.3)"],
	["alphas", [["if (cov < 0.5) {", "EMISSION = vec3(a0.a, a1.a, a2.a) * 0.5 + vec3(0.01);\n\tif (false) {"]], "alpha of views 0, 1, 2 as red, green, blue"],
	["colour unlit", [["ALBEDO = mix(col, debug_tint.rgb, debug_tint.a);", "ALBEDO = vec3(0.0);\n\tEMISSION = col;"]], "baked colour as emission (dark = the colour read is wrong, bright = lighting is wrong)"],
	["normal unlit", [["ALBEDO = mix(col, debug_tint.rgb, debug_tint.a);", "ALBEDO = vec3(0.0);\n\tEMISSION = n * 0.5 + 0.5;"]], "decoded normal as emission (NaN or black = the normal read or normalize fails)"],
	["white lit", [["ALBEDO = mix(col, debug_tint.rgb, debug_tint.a);", "ALBEDO = vec3(1.0);"]], "white albedo, normal as is (black = the normal is NaN or points away from the light)"],
	["white lit, flat normal", [["NORMAL = normalize((VIEW_MATRIX * vec4(nw, 0.0)).xyz);", ""], ["ALBEDO = mix(col, debug_tint.rgb, debug_tint.a);", "ALBEDO = vec3(1.0);"]], "white albedo and the default normal"],
	["white, view normal z", [["NORMAL = normalize((VIEW_MATRIX * vec4(nw, 0.0)).xyz);", "NORMAL = vec3(0.0, 0.0, 1.0);"], ["ALBEDO = mix(col, debug_tint.rgb, debug_tint.a);", "ALBEDO = vec3(1.0);"]], "white albedo, NORMAL = (0,0,1): lit = assigning NORMAL works"],
	["white, normal = n", [["NORMAL = normalize((VIEW_MATRIX * vec4(nw, 0.0)).xyz);", "NORMAL = n;"], ["ALBEDO = mix(col, debug_tint.rgb, debug_tint.a);", "ALBEDO = vec3(1.0);"]], "white albedo, NORMAL = decoded object-space normal, no matrices"],
	["white, no VIEW_MATRIX", [["NORMAL = normalize((VIEW_MATRIX * vec4(nw, 0.0)).xyz);", "NORMAL = normalize(nw);"], ["ALBEDO = mix(col, debug_tint.rgb, debug_tint.a);", "ALBEDO = vec3(1.0);"]], "white albedo, world normal without VIEW_MATRIX"],
	["white, view matrix as colour", [["ALBEDO = mix(col, debug_tint.rgb, debug_tint.a);", "ALBEDO = vec3(0.0);\n\tEMISSION = abs(VIEW_MATRIX[0].xyz) * 0.5 + abs(VIEW_MATRIX[1].xyz) * 0.25 + 0.01;"]], "VIEW_MATRIX in the fragment stage (black = it is zero there)"],
	["normal page rgb mip 0", [["void fragment() {", "void fragment() {\n\tvec3 pc = slot_coord(max(slots.x, 0.0), frame_uv(dv0, q_obj, radius));\n\tvec4 t = textureLod(normal_tex, pc, 0.0);\n\tALBEDO = vec3(0.0);\n\tEMISSION = t.rgb;\n\tif (textureLod(albedo_tex, pc, 0.0).a < 0.5) {\n\t\tdiscard;\n\t}\n\tif (false) {"], ["__END__", "}"]], "raw baked normal rgb of view 0 where the tree is (compare the mean colour between renderers)"],
	["normal page alpha mip 0", [["void fragment() {", "void fragment() {\n\tvec3 pc = slot_coord(max(slots.x, 0.0), frame_uv(dv0, q_obj, radius));\n\tvec4 t = textureLod(normal_tex, pc, 0.0);\n\tALBEDO = vec3(0.0);\n\tEMISSION = vec3(t.a);\n\tif (textureLod(albedo_tex, pc, 0.0).a < 0.5) {\n\t\tdiscard;\n\t}\n\tif (false) {"], ["__END__", "}"]], "raw baked normal alpha (depth) of view 0 where the tree is"],
	["page alpha mip 0", [["void fragment() {", "void fragment() {\n\tvec3 pc = slot_coord(max(slots.x, 0.0), frame_uv(dv0, q_obj, radius));\n\tfloat a = textureLod(albedo_tex, pc, 0.0).a;\n\tALBEDO = vec3(0.0);\n\tEMISSION = vec3(a, a, a);\n\tif (a < 0.5) {\n\t\tdiscard;\n\t}\n\tif (false) {"], ["__END__", "}"]], "alpha of the first view read at mip 0 (texture upload/array layers)"],
]
var failures := 0


func _initialize() -> void:
	if DisplayServer.get_name() == "headless":
		print("SKIP: needs a renderer")
		quit(0)
		return
	await process_frame
	LodGlobals.declare()
	var holder_nodes: Array[Node3D] = []
	for i in 2:
		var n := Node3D.new()
		var m := MeshInstance3D.new()
		var c := CylinderMesh.new()
		c.top_radius = 0.0
		c.bottom_radius = 3.0
		c.height = 10.0
		m.mesh = c
		var mat := StandardMaterial3D.new()
		mat.albedo_color = Color(0.1, 0.5, 0.15)
		c.material = mat
		m.position.y = 5.0
		n.add_child(m)
		root.add_child(n)
		holder_nodes.append(n)
	var atlas: ImpostorAtlas = await ImpostorBaker.bake(root, holder_nodes, 4, 32, 1, Callable(), {"depth": false, "page_frames": 8})
	var base_material: ShaderMaterial = atlas.make_material(Vector4(0, 0, 0, 0))
	var code := base_material.shader.code
	# a Shader made from a string cannot resolve a relative #include: paste the file in
	var include_path := "res://addons/lod_kit/lod_fade.gdshaderinc"
	code = code.replace('#include "lod_fade.gdshaderinc"', FileAccess.get_file_as_string(include_path))
	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	var quad := QuadMesh.new()
	quad.size = Vector2.ONE
	var multi := MultiMesh.new()
	multi.transform_format = MultiMesh.TRANSFORM_3D
	multi.use_custom_data = true
	multi.mesh = quad
	multi.instance_count = 1500
	for i in multi.instance_count:
		multi.set_instance_transform(i, Transform3D(Basis.IDENTITY, Vector3(rng.randf() * AREA, 0.0, 150.0 + rng.randf() * 1200.0)))
		multi.set_instance_custom_data(i, Color(float(i % 2), 0, 0, 0))
	var instance := MultiMeshInstance3D.new()
	instance.multimesh = multi
	instance.custom_aabb = AABB(Vector3(-20, -20, 100), Vector3(AREA + 40, 60, 1400))
	root.add_child(instance)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	root.add_child(sun)
	var viewport := SubViewport.new()
	viewport.size = Vector2i(640, 360)
	viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	var camera := Camera3D.new()
	camera.environment = env
	camera.far = 6000.0
	viewport.add_child(camera)
	root.add_child(viewport)
	camera.look_at_from_position(Vector3(AREA * 0.5, 40.0, 0.0), Vector3(AREA * 0.5, 0.0, 700.0))
	LodGlobals.set_camera(camera.global_position)
	print("renderer: %s, driver: %s, adapter: %s" % [RenderingServer.get_current_rendering_method(), RenderingServer.get_current_rendering_driver_name(), RenderingServer.get_video_adapter_name()])
	var covered := {}
	for v in variants:
		var shader_code := code
		for pair: Array in v[1]:
			if pair[0] == "__END__":
				shader_code += "\n" + pair[1] + "\n"
				continue
			if not shader_code.contains(pair[0]):
				print("FAIL: the shader no longer contains the text for variant '%s': %s" % [v[0], pair[0]])
				quit(2)
				return
			shader_code = shader_code.replace(pair[0], pair[1])
		var shader := Shader.new()
		shader.code = shader_code
		var material: ShaderMaterial = base_material.duplicate()
		material.shader = shader
		instance.material_override = material
		for i in 4:
			await RenderingServer.frame_post_draw
		var image := viewport.get_texture().get_image()
		var n := 0
		var sum := Vector3.ZERO
		for y in image.get_height():
			for x in image.get_width():
				var px := image.get_pixel(x, y)
				if px.r + px.g + px.b > 0.03:
					n += 1
					sum += Vector3(px.r, px.g, px.b)
		covered[v[0]] = n
		var mean := sum / maxf(n, 1.0)
		print("%-17s %6d pixels, mean colour %.2f %.2f %.2f   (%s)" % [v[0], n, mean.x, mean.y, mean.z, v[2]])
	print("--- reading")
	if covered["base"] >= MIN_PIXELS:
		print("OK: the unmodified shader draws %d pixels, nothing to explain" % covered["base"])
		quit(0)
		return
	if covered["solid quad"] < MIN_PIXELS:
		print("CAUSE: even a solid white quad is not drawn. The vertex stage, the MultiMesh instance data (INSTANCE_CUSTOM), the view_table lookup (texelFetch in the vertex shader) or the distance band hides it.")
	elif covered["no fade discard"] >= MIN_PIXELS:
		print("CAUSE: the screen-door fade discards every pixel (cam_dist, band_scaled or lod_dither differ on this driver).")
	elif covered["view 0 only"] >= MIN_PIXELS and covered["view 0 only"] > 4 * covered["mip 0"]:
		print("CAUSE: the view weights (varying flat wts) or the other three views are wrong; one view alone draws %d pixels, the blend %d. 'weights' shows them as colour." % [covered["view 0 only"], covered["base"]])
	elif covered["mip 0"] >= MIN_PIXELS or covered["mip 2"] >= MIN_PIXELS:
		print("CAUSE: the mip level from the derivatives is too coarse here (mip 0 draws %d, mip 2 draws %d). Replace the derivative estimate by a smaller one." % [covered["mip 0"], covered["mip 2"]])
	elif covered["no alpha cut"] >= MIN_PIXELS:
		print("CAUSE: the blended coverage stays below 0.5 (view weights or the texture read return too little alpha); see 'slot only' and 'page alpha mip 0'.")
	else:
		print("CAUSE: the quad is drawn but every texture read returns alpha 0: the page texture array (layers/mips upload) on this driver. 'page alpha mip 0' = %d, 'page uv' = %d." % [covered["page alpha mip 0"], covered["page uv"]])
	quit(1)
