extends Node
## Renders every example (or the names given) as a lit sphere and a lit wall and saves one picture each.
## Usage: godot --path . res://tests/preview.tscn -- <output folder> [size_log2] [name ...]
## Needs a window (xvfb-run is fine); the picture is drawn with the normal renderer.

const ExampleDir : String = "res://addons/noa_textures/examples"

func _ready() -> void:
	var args : PackedStringArray = OS.get_cmdline_user_args()
	var out : String = args[0] if args.size() > 0 else "/tmp/tg_preview"
	var log2 : int = int(args[1]) if args.size() > 1 else 9
	var only : Array = Array(args.slice(2))
	DirAccess.make_dir_recursive_absolute(out)
	var viewport : SubViewport = SubViewport.new()
	viewport.size = Vector2i(1024, 512)
	viewport.msaa_3d = Viewport.MSAA_4X
	viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	add_child(viewport)
	var scene : Node3D = _make_scene()
	viewport.add_child(scene)
	var sphere : MeshInstance3D = scene.get_node("Sphere")
	var wall : MeshInstance3D = scene.get_node("Wall")
	var dir : DirAccess = DirAccess.open(ExampleDir)
	for f in dir.get_files():
		if f.get_extension() != "ptex" or (not only.is_empty() and not (f.get_basename() in only)):
			continue
		var g : TextureGraph = TextureGraph.new()
		g.recipe_path = ExampleDir.path_join(f)
		g.size_log2 = log2
		g.use_cache = false
		var r : TextureGraphResult = await g.generate()
		if r == null:
			print("PREVIEW FAIL ", f)
			continue
		var m : StandardMaterial3D = r.create_material()
		sphere.material_override = m
		var wm : StandardMaterial3D = m.duplicate()
		wm.uv1_scale = Vector3(2, 1, 1)
		wall.material_override = wm
		for i in 6:
			await get_tree().process_frame
		await RenderingServer.frame_post_draw
		var image : Image = viewport.get_texture().get_image()
		image.save_png(out.path_join(f.get_basename() + ".png"))
		print("PREVIEW ", f.get_basename(), " channels ", ",".join(r.textures.keys()))
	get_tree().quit()

func _make_scene() -> Node3D:
	var root : Node3D = Node3D.new()
	var env : Environment = Environment.new()
	# A plain grey backdrop, but a sky for the light and the reflections (metal needs something to reflect).
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.16, 0.17, 0.19)
	var sky : Sky = Sky.new()
	var sky_material : ProceduralSkyMaterial = ProceduralSkyMaterial.new()
	sky_material.sky_top_color = Color(0.45, 0.6, 0.85)
	sky_material.sky_horizon_color = Color(0.8, 0.82, 0.85)
	sky_material.ground_bottom_color = Color(0.25, 0.23, 0.2)
	sky_material.ground_horizon_color = Color(0.6, 0.58, 0.55)
	sky.sky_material = sky_material
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.ambient_light_energy = 0.6
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var we : WorldEnvironment = WorldEnvironment.new()
	we.environment = env
	root.add_child(we)
	var sun : DirectionalLight3D = DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-38, -35, 0)
	sun.light_energy = 1.5
	root.add_child(sun)
	var fill : OmniLight3D = OmniLight3D.new()
	fill.position = Vector3(-3, 1.5, 3)
	fill.light_energy = 0.8
	fill.omni_range = 12
	root.add_child(fill)
	var sphere : MeshInstance3D = MeshInstance3D.new()
	sphere.name = "Sphere"
	var sm : SphereMesh = SphereMesh.new()
	sm.radius = 1.0
	sm.height = 2.0
	sm.radial_segments = 96
	sm.rings = 48
	sphere.mesh = sm
	sphere.position = Vector3(-1.25, 0, 0)
	root.add_child(sphere)
	var wall : MeshInstance3D = MeshInstance3D.new()
	wall.name = "Wall"
	var q : QuadMesh = QuadMesh.new()
	q.size = Vector2(2.4, 2.4)
	wall.mesh = q
	wall.position = Vector3(1.6, 0, 0)
	wall.rotation_degrees = Vector3(0, -12, 0)
	root.add_child(wall)
	var cam : Camera3D = Camera3D.new()
	cam.position = Vector3(0, 0, 4.4)
	cam.fov = 38
	root.add_child(cam)
	return root
