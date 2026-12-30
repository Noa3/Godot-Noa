extends Node3D

# Test scene for BBLight (probe visibility for SDFGI): a closed room with 0.3 m thick walls on a sunlit ground.
# The inside of the room only sees its own dark walls, so every bit of light in it is light that leaked in from the
# bright outside probes. Prints the mean brightness of the image, so runs can be compared.
#
# User arguments (after "--"):
#   --bb=<0|1>        BBLight off or on (default 1)
#   --quality=<0..3>  BBLight quality (default 1)
#   --rtshade=<0|1>   RT probes: 0 hit reads the light cache, 1 hit is shaded directly (with --rt, default 1)
#   --bouncefb=<f>    SDFGI bounce feedback (default 0.5)
#   --rt=<0..2>       BBLight RT probes: 0 off (SDF rays), 1 auto, 2 on (needs a build with raytracing)
#   --strength=<f>    BBLight strength (default 1)
#   --cam=<in|out|door|obj>  camera inside the room (default), outside looking at the room, inside looking at the door, inside looking at the sunlit patch at the door
#   --door            cut a door into the front wall
#   --thin=<m>        wall thickness (default 0.3)
#   --out=<file.png>  screenshot file (default user://shot.png)
#   --frames=<n>      frames to wait (default 40). Counted in frames, not in time; run the test with the engine option --fixed-fps 60 so that frame time does not depend on the GPU
#   --converge        keep waiting (at most --maxframes, default 600) until the picture has settled, then go on; without it exactly --frames are waited
#   --maxframes=<n>   upper limit of --converge
#   Every run prints TEST_CONDITIONS (fixed fps, pending ray tracing shaders, whether the GI had settled and after how many frames): compare two runs only when these match.
#   --level=<0..4>    RenderQuality level (0 = custom, 1 = low ... 4 = ultra); levels switch BBLight on themselves
#   --ladder=<0..4>   project setting rendering/quality/gi_ladder_from_level (default with --level: 1, so every level uses the ladder; 0 = off)
#   --budget=<ms>     BBLight time budget; prints the tier changes
#   --back            at the end switch back to level 0 and print the BBLight settings (must be the project's again)
#   --seconds=<s>     with --budget: how long to run (default 20)
#   --dyn=<0|1|2>     0 no object, 1 moving box with an SDFShadowProxy3D and BBLight dynamic objects on (stage 3), 2 same box, dynamic objects off
#   --objpos=<x,y,z>  where the box stands (default: in the door, 0,1.1,3.15)
#   --objsize=<x,y,z> size of the box (default 1.6,2.2,0.5)
#   --auto=<0|1|2>   1: no hand-placed proxy, the box is a MeshInstance3D with GI mode Dynamic (automatic proxy); 2: same, with meta bblight_no_proxy
#   --skel=1|2        with --auto=1 (2: the same figure as a plain box, to compare): the box is a 0.8 x 1.8 x 0.3 m figure on a Skeleton3D (hips, legs, chest, head): capsules instead of a box
#   --lshape=1        the box is an L-shaped prism (1.6 m wide, 2.2 m tall, 0.5 m thick, arm 0.5 m): its gap stays open in the door
#   --ref=1           with --lshape: the L as static geometry (the reference that SDFGI voxelizes)
#   --lflip           the L mesh itself is mirrored (the column on the right), for comparing with --objscale=-1,1,1
#   --objcol=r,g,b    color of the object (default 0.2,0.35,0.8)
#   --sun=<f>         energy of the sun (default 1.5)
#   --bounce=<0|1>    moving objects throw light back (default 1)
#   --ref=2           the box as static geometry (the reference that SDFGI lights itself); needs --objsize, --objpos
#   --many=<n>        n more moving L meshes, each a different mesh (own field), along the back wall of the room
#   --nosun           sky light only (no direct sun, so a static reference only differs by what it blocks)
#   --bake=<0|1>      allow baking fields while running (default 1). 0 = like an exported game: only fields that already exist as files are used
#   --objscale=x,y,z  scale of the object (also of the --ref L), a negative value mirrors it
#   --fields=<0|1>    BBLight mesh fields on (default 1) or off (the box)
#   --sky=<f>         scale of the sky's light (default 1; 0 = a black sky): with --nosun the image then only holds what BBLight and the ambient light add
#   --debugdraw=<sdfgi|probes|gi>  debug view of the viewport (SDFGI voxels, SDFGI probes, or the GI buffer): to see whether two machines voxelize the walls the same way
#   --dumpenv         writes everything that sets the brightness (Environment, camera attributes, viewport and rendering settings, engine version) to user://env_dump.txt
#                     and prints it: to compare two builds with diff
#   --sky=<f>         scale of the sky's light (default 1; 0 = a black sky): with --nosun the image then only holds what BBLight and the ambient light add
#   --dumpenv         writes everything that sets the brightness (Environment, camera attributes, viewport and rendering settings, engine version) to
#                     user://env_dump.txt and prints it, to compare two builds with diff
#   --wallcol=r,g,b   wall colour (default 0.7,0.7,0.7)
#   --room=<w>,<h>    room width and height in metres (default 6,3); the camera inside scales with it
#   --lamp=<energy>   an omni lamp with shadows inside the room (use with --nosun for a lamp-lit room)
#   --area=<energy>   a 1.5 x 1.5 m area light on the ceiling of the room (use with --nosun)
#   --areasize=<m>    side of the --area light (default 1.5)
#   --areadrop=<m>    distance of the --area light below the ceiling (default 0.05; the SDF shadow test of the light cache needs more than a cell)
#   --spot=<energy>   a spot light in the room (default: tilted 30 degrees, 45 degree cone); --spotpos=x,y,z --spotcone=<deg> --spottilt=<deg, 0 = down> --spotrange=<m> --spotshadow=0|1
#   --noambient       no ambient and reflected light from the sky (the sun disc in the sky still lights a dark room from all sides)
#   --sunlightonly    the sun does not draw its disc into the sky (the disc counts as a second light for SDFGI, a path tracer does not see it twice)
#   --nogi            SDFGI off: only the direct light of the raster renderer and the ambient light (the part of a picture that GI does not touch)
#   --pt=<bounces>    render with the path tracer (ground truth for the GI pictures; needs a raytracing build and a GPU with ray tracing pipelines), <bounces> = 1..8,
#                     16 samples per pixel; --samples=<n> changes that. SDFGI and BBLight are then not used
#   --react=<lamp|move>  reaction test: lamp = an omni lamp is switched on, move = a red box jumps next to a wall; prints the image value every 4 frames and the
#                     frames until it has settled (90 % of the final value). Use with --nosun for lamp. Compare --rt=2 --rtshade=0 with --rtshade=1
#   --sweep=<s>       move the box from x=-6 to x=+6 over <s> seconds, one picture per second (--out is then a prefix)

var thick := 0.3
var door := false
var obj_pos := Vector3(0, 1.1, 3.15)
var obj_size := Vector3(1.6, 2.2, 0.5)
var dyn_obj: MeshInstance3D = null
var lflip := false
var sun_energy := 1.5
var obj_col := Color(0.2, 0.35, 0.8)
var wall_col := Color(0.7, 0.7, 0.7)
var room_w := 6.0
var room_h := 3.0
var lamp_energy := 0.0
var area_energy := 0.0
var area_size := 1.5
var area_drop := 0.05
var nogi := false
var noambient := false
var spot_energy := 0.0
var spot_pos := Vector3.INF
var spot_cone := 45.0
var spot_tilt := 30.0
var spot_range := 0.0
var spot_shadow := true
var sunlightonly := false

func _box(pos: Vector3, size: Vector3, col: Color) -> void:
	var mi := MeshInstance3D.new()
	var bm := BoxMesh.new()
	bm.size = size
	mi.mesh = bm
	var mat := StandardMaterial3D.new()
	mat.albedo_color = col
	mat.roughness = 1.0
	mi.material_override = mat
	mi.position = pos
	add_child(mi)

# L-shaped prism: a column on the left, a foot along the bottom, centered on its bounds.
func _l_mesh(foot := 1.6) -> ArrayMesh:
	var outline := PackedVector2Array([Vector2(0, 0), Vector2(foot, 0), Vector2(foot, 0.5), Vector2(0.5, 0.5), Vector2(0.5, 2.2), Vector2(0, 2.2)])
	var half := 0.25
	if lflip:
		for i in outline.size():
			outline[i].x = foot - outline[i].x
		outline.reverse()
	var tri := Geometry2D.triangulate_polygon(outline)
	var off := Vector3(-foot * 0.5, -1.1, 0)
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	for i in range(0, tri.size(), 3):
		for k in [0, 1, 2]:
			var p := outline[tri[i + k]]
			st.add_vertex(Vector3(p.x, p.y, half) + off)
		for k in [0, 2, 1]:
			var p := outline[tri[i + k]]
			st.add_vertex(Vector3(p.x, p.y, -half) + off)
	for i in outline.size():
		var a := outline[i]
		var b := outline[(i + 1) % outline.size()]
		var a0 := Vector3(a.x, a.y, half) + off
		var a1 := Vector3(a.x, a.y, -half) + off
		var b0 := Vector3(b.x, b.y, half) + off
		var b1 := Vector3(b.x, b.y, -half) + off
		for v in [a0, b0, b1, a0, b1, a1]:
			st.add_vertex(v)
	st.generate_normals()
	return st.commit()

# Mean linear luma of the current picture (a 32 x 18 reduction), used to see whether the picture still changes.
func _picture_value() -> float:
	var img := get_viewport().get_texture().get_image()
	img.resize(32, 18, Image.INTERPOLATE_BILINEAR)
	var total := 0.0
	for y in 18:
		for x in 32:
			var lin := img.get_pixel(x, y).srgb_to_linear()
			total += lin.r * 0.2126 + lin.g * 0.7152 + lin.b * 0.0722
	return total / (32.0 * 18.0)

func _ready() -> void:
	var bb := 1
	var quality := 1
	var strength := 1.0
	var cam := "in"
	var out := "user://shot.png"
	var frames := 40
	var converge := false
	var max_frames := 600
	var level := -1
	var budget := 0.0
	var ladder := 1
	var seconds := 20.0
	var dyn := 0
	var sweep := 0.0
	var react := ""
	var pt := -1
	var pt_samples := 16
	var sky_scale := 1.0
	var mincell := 0.2
	var casc := 3
	var dumpenv := false
	var debugdraw := ""
	var auto := 0
	var skel := 0
	var lshape := 0
	var ref := 0
	var fields := 1
	var nosun := false
	var many := 0
	var bake := 1
	var objscale := Vector3.ONE
	var bounce := 1
	var rt := 0
	var rtshade := 1
	var bouncefb := 0.5
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--bb="):
			bb = int(a.substr(5))
		elif a.begins_with("--rt="):
			rt = int(a.substr(5))
		elif a.begins_with("--rtshade="):
			rtshade = int(a.substr(10))
		elif a.begins_with("--bouncefb="):
			bouncefb = float(a.substr(11))
		elif a.begins_with("--quality="):
			quality = int(a.substr(10))
		elif a.begins_with("--strength="):
			strength = float(a.substr(11))
		elif a.begins_with("--cam="):
			cam = a.substr(6)
		elif a == "--door":
			door = true
		elif a.begins_with("--thin="):
			thick = float(a.substr(7))
		elif a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))
		elif a == "--converge":
			converge = true
		elif a.begins_with("--maxframes="):
			max_frames = int(a.substr(12))
		elif a.begins_with("--level="):
			level = int(a.substr(8))
		elif a.begins_with("--ladder="):
			ladder = int(a.substr(9))
		elif a.begins_with("--budget="):
			budget = float(a.substr(9))
		elif a.begins_with("--seconds="):
			seconds = float(a.substr(10))
		elif a.begins_with("--dyn="):
			dyn = int(a.substr(6))
		elif a.begins_with("--objpos="):
			var v := a.substr(9).split(",")
			obj_pos = Vector3(float(v[0]), float(v[1]), float(v[2]))
		elif a.begins_with("--objsize="):
			var v := a.substr(10).split(",")
			obj_size = Vector3(float(v[0]), float(v[1]), float(v[2]))
		elif a.begins_with("--lshape="):
			lshape = int(a.substr(9))
		elif a.begins_with("--many="):
			many = int(a.substr(7))
		elif a.begins_with("--bake="):
			bake = int(a.substr(7))
		elif a.begins_with("--objscale="):
			var v := a.substr(11).split(",")
			objscale = Vector3(float(v[0]), float(v[1]), float(v[2]))
		elif a.begins_with("--objcol="):
			var v := a.substr(9).split(",")
			obj_col = Color(float(v[0]), float(v[1]), float(v[2]))
		elif a.begins_with("--sun="):
			sun_energy = float(a.substr(6))
		elif a.begins_with("--bounce="):
			bounce = int(a.substr(9))
		elif a == "--lflip":
			lflip = true
		elif a == "--nosun":
			nosun = true
		elif a.begins_with("--ref="):
			ref = int(a.substr(6))
		elif a.begins_with("--fields="):
			fields = int(a.substr(9))
		elif a.begins_with("--skel="):
			skel = int(a.substr(7))
		elif a.begins_with("--auto="):
			auto = int(a.substr(7))
		elif a.begins_with("--sky="):
			sky_scale = float(a.substr(6))
		elif a.begins_with("--mincell="):
			mincell = float(a.substr(10))
		elif a.begins_with("--casc="):
			casc = int(a.substr(7))
		elif a.begins_with("--debugdraw="):
			debugdraw = a.substr(12)
		elif a == "--dumpenv":
			dumpenv = true
		elif a.begins_with("--sweep="):
			sweep = float(a.substr(8))
		elif a.begins_with("--wallcol="):
			var wc := a.substr(10).split(",")
			wall_col = Color(float(wc[0]), float(wc[1]), float(wc[2]))
		elif a.begins_with("--room="):
			var rs := a.substr(7).split(",")
			room_w = float(rs[0])
			room_h = float(rs[1])
		elif a.begins_with("--areasize="):
			area_size = float(a.substr(11))
		elif a.begins_with("--areadrop="):
			area_drop = float(a.substr(11))
		elif a == "--nogi":
			nogi = true
		elif a.begins_with("--spotpos="):
			var sp := a.substr(10).split_floats(",")
			spot_pos = Vector3(sp[0], sp[1], sp[2])
		elif a.begins_with("--spotcone="):
			spot_cone = float(a.substr(11))
		elif a.begins_with("--spottilt="):
			spot_tilt = float(a.substr(11))
		elif a.begins_with("--spotrange="):
			spot_range = float(a.substr(12))
		elif a.begins_with("--spotshadow="):
			spot_shadow = int(a.substr(13)) != 0
		elif a.begins_with("--spot="):
			spot_energy = float(a.substr(7))
		elif a == "--noambient":
			noambient = true
		elif a == "--sunlightonly":
			sunlightonly = true
		elif a.begins_with("--area="):
			area_energy = float(a.substr(7))
		elif a.begins_with("--lamp="):
			lamp_energy = float(a.substr(7))
		elif a.begins_with("--pt="):
			pt = int(a.substr(5))
		elif a.begins_with("--samples="):
			pt_samples = int(a.substr(10))
		elif a.begins_with("--react="):
			react = a.substr(8)

	ProjectSettings.set_setting("rendering/global_illumination/bblight/enabled", bb == 1)
	ProjectSettings.set_setting("rendering/global_illumination/bblight/quality", quality)
	ProjectSettings.set_setting("rendering/global_illumination/bblight/rt_probes", rt)
	ProjectSettings.set_setting("rendering/global_illumination/bblight/rt_probes_shading", rtshade)
	ProjectSettings.set_setting("rendering/global_illumination/bblight/strength", strength)
	ProjectSettings.set_setting("rendering/global_illumination/bblight/dynamic_objects", dyn == 1)
	ProjectSettings.set_setting("rendering/global_illumination/bblight/mesh_fields", fields == 1)
	ProjectSettings.set_setting("rendering/global_illumination/bblight/bounce_light", bounce == 1)
	ProjectSettings.set_setting("rendering/global_illumination/bblight/bake_fields_at_runtime", bake == 1)

	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	var sky := Sky.new()
	var sky_material := ProceduralSkyMaterial.new()
	sky_material.sky_top_color *= sky_scale
	sky_material.sky_horizon_color *= sky_scale
	sky_material.ground_bottom_color *= sky_scale
	sky_material.ground_horizon_color *= sky_scale
	sky_material.sky_energy_multiplier = sky_scale
	sky.sky_material = sky_material
	env.sky = sky
	env.sdfgi_enabled = not nogi
	if noambient:
		env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
		env.reflected_light_source = Environment.REFLECTION_SOURCE_DISABLED
	env.sdfgi_cascades = casc
	env.sdfgi_min_cell_size = mincell
	env.sdfgi_use_occlusion = false
	env.sdfgi_bounce_feedback = bouncefb
	if pt >= 0:
		env.pathtracing_enabled = true
		env.pathtracing_max_bounces = pt
		env.pathtracing_samples_per_pixel = pt_samples
		env.set("pathtracing_denoiser", 2) # the built-in denoiser, any GPU
		RenderingServer.set_raytracing_mode(RenderingServer.RAYTRACING_MODE_PATHTRACED)
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-55, 35, 0)
	sun.light_energy = 0.0 if nosun else sun_energy
	sun.shadow_enabled = true
	if sunlightonly:
		sun.sky_mode = DirectionalLight3D.SKY_MODE_LIGHT_ONLY
	add_child(sun)

	# Ground and room.
	_box(Vector3(0, -0.2, 0), Vector3(60, 0.4, 60), Color(0.85, 0.75, 0.55))
	var h := room_h
	var w := room_w
	var wall := wall_col
	var t := thick
	_box(Vector3(0, h + t * 0.5, 0), Vector3(w + 2 * t, t, w + 2 * t), wall) # ceiling
	_box(Vector3(0, h * 0.5, -(w + t) * 0.5), Vector3(w + 2 * t, h, t), wall) # back
	_box(Vector3(-(w + t) * 0.5, h * 0.5, 0), Vector3(t, h, w), wall) # left
	_box(Vector3((w + t) * 0.5, h * 0.5, 0), Vector3(t, h, w), wall) # right
	var zf := (w + t) * 0.5
	if door:
		var dw := 1.4
		var dh := 2.2
		var side := (w + 2 * t - dw) * 0.5
		_box(Vector3(-(dw + side) * 0.5, h * 0.5, zf), Vector3(side, h, t), wall)
		_box(Vector3((dw + side) * 0.5, h * 0.5, zf), Vector3(side, h, t), wall)
		_box(Vector3(0, dh + (h - dh) * 0.5, zf), Vector3(dw, h - dh, t), wall)
	else:
		_box(Vector3(0, h * 0.5, zf), Vector3(w + 2 * t, h, t), wall) # front
	if lamp_energy > 0.0:
		var lamp := OmniLight3D.new()
		lamp.position = Vector3(w * 0.25, h - 0.6, -w * 0.25)
		lamp.omni_range = w * 1.5
		lamp.light_energy = lamp_energy
		lamp.shadow_enabled = true
		add_child(lamp)
	if spot_energy > 0.0:
		# A spot light: default tilted 60 degrees (the cone must follow the world direction, not the stretched one of the cascades); --spotpos, --spotcone, --spottilt (0 = straight down), --spotrange, --spotshadow.
		var spot := SpotLight3D.new()
		spot.position = spot_pos if spot_pos != Vector3.INF else Vector3(w * 0.25, h - 0.6, -w * 0.25)
		spot.rotation_degrees = Vector3(-90.0 + spot_tilt, 30 if spot_tilt > 0.0 else 0.0, 0)
		spot.spot_angle = spot_cone
		spot.spot_range = spot_range if spot_range > 0.0 else w * 1.5
		spot.light_energy = spot_energy
		spot.shadow_enabled = spot_shadow
		add_child(spot)
	if area_energy > 0.0:
		var area := AreaLight3D.new()
		area.position = Vector3(w * 0.25, h - area_drop, -w * 0.25)
		area.rotation_degrees = Vector3(-90, 0, 0) # looks down
		area.area_size = Vector2(area_size, area_size)
		area.area_range = w * 1.5
		area.light_energy = area_energy
		area.shadow_enabled = true
		add_child(area)
	# Something to look at inside.
	_box(Vector3(0, 0.5, -0.5), Vector3(1, 1, 1), Color(0.6, 0.3, 0.3))

	if ref == 2:
		_box(obj_pos, obj_size, obj_col)
	elif lshape == 1 and ref == 1:
		var rm := MeshInstance3D.new()
		rm.mesh = _l_mesh()
		var rmat := StandardMaterial3D.new()
		rmat.albedo_color = Color(0.2, 0.35, 0.8)
		rm.material_override = rmat
		rm.position = obj_pos
		rm.scale = objscale
		add_child(rm)
	elif dyn >= 1 or sweep > 0.0:
		# A moving object: SDFGI does not bake it (GI mode disabled), the proxy tells BBLight about it.
		dyn_obj = MeshInstance3D.new()
		var bm := BoxMesh.new()
		bm.size = obj_size
		dyn_obj.mesh = _l_mesh() if lshape == 1 else bm
		var mat := StandardMaterial3D.new()
		mat.albedo_color = obj_col
		dyn_obj.material_override = mat
		dyn_obj.gi_mode = GeometryInstance3D.GI_MODE_DYNAMIC if auto > 0 else GeometryInstance3D.GI_MODE_DISABLED
		dyn_obj.position = obj_pos
		dyn_obj.scale = objscale
		if skel == 2 and auto == 1:
			bm.size = Vector3(0.8, 1.8, 0.3) # Same figure without a skeleton: the box to compare with.
			dyn_obj.position = Vector3(obj_pos.x, 0.9, obj_pos.z)
		if skel == 1 and auto == 1:
			bm.size = Vector3(0.8, 1.8, 0.3)
			var sk := Skeleton3D.new()
			var defs := [["root", -1, Vector3(0, 0, 0)], ["hips", 0, Vector3(0, 0.95, 0)], ["knee_l", 1, Vector3(-0.15, 0.5, 0)], ["foot_l", 2, Vector3(-0.15, 0.05, 0)],
				["knee_r", 1, Vector3(0.15, 0.5, 0)], ["foot_r", 4, Vector3(0.15, 0.05, 0)], ["chest", 1, Vector3(0, 1.4, 0)], ["head", 6, Vector3(0, 1.75, 0)]]
			for d in defs:
				sk.add_bone(d[0])
			for i in defs.size():
				var parent: int = defs[i][1]
				sk.set_bone_parent(i, parent)
				var local: Vector3 = defs[i][2] - (defs[parent][2] if parent >= 0 else Vector3.ZERO)
				sk.set_bone_rest(i, Transform3D(Basis(), local))
			sk.reset_bone_poses()
			sk.position = Vector3(obj_pos.x, 0.0, obj_pos.z)
			add_child(sk)
			dyn_obj.position = Vector3(0, 0.9, 0)
			sk.add_child(dyn_obj)
		if auto == 2:
			dyn_obj.set_meta("bblight_no_proxy", true)
		if auto == 0:
			var proxy := SDFShadowProxy3D.new()
			proxy.shape = SDFShadowProxy3D.SHAPE_BOX
			proxy.box_size = obj_size
			dyn_obj.add_child(proxy)
		if dyn_obj.get_parent() == null:
			add_child(dyn_obj)

	for i in many:
		var mi := MeshInstance3D.new()
		mi.mesh = _l_mesh(1.0 + 0.04 * i)
		mi.gi_mode = GeometryInstance3D.GI_MODE_DYNAMIC
		mi.position = Vector3(-2.7 + 0.28 * i, 1.1, -2.8)
		add_child(mi)

	var c := Camera3D.new()
	add_child(c)
	if cam == "out":
		c.position = Vector3(9, 4, 9)
		c.look_at_from_position(c.position, Vector3(0, 1.0, 0))
	elif cam == "obj":
		# Inside, looking at the sunlit patch at the door from the side, where the object throws its light.
		c.look_at_from_position(Vector3(2.5, 1.3, -0.6), Vector3(-1.2, 0.5, 2.4))
	elif cam == "door":
		c.look_at_from_position(Vector3(0, 1.5, -room_w * 0.4), Vector3(0, 1.2, room_w * 0.58))
	else:
		c.look_at_from_position(Vector3(0, 1.5, room_w * 0.4), Vector3(0, 1.0, -room_w * 0.5))
	c.fov = 75
	c.current = true
	if dumpenv:
		_dump_env(env, c)
	if debugdraw == "sdfgi":
		get_viewport().debug_draw = Viewport.DEBUG_DRAW_SDFGI
	elif debugdraw == "probes":
		get_viewport().debug_draw = Viewport.DEBUG_DRAW_SDFGI_PROBES
	elif debugdraw == "gi":
		get_viewport().debug_draw = Viewport.DEBUG_DRAW_GI_BUFFER

	if level >= 0:
		ProjectSettings.set_setting("rendering/quality/gi_ladder_from_level", ladder)
		RenderQuality.set_level(level)
	if budget > 0.0:
		RenderQuality.gi_budget_ms = budget
		RenderQuality.gi_tier_changed.connect(func(t): print("TIER ", t, " at ", snappedf(Time.get_ticks_msec() / 1000.0, 0.1), " s, gpu ms ", snappedf(RenderingServer.viewport_get_measured_render_time_gpu(get_viewport().get_viewport_rid()), 0.1)))
		var t0 := Time.get_ticks_msec()
		while (Time.get_ticks_msec() - t0) / 1000.0 < seconds:
			await get_tree().process_frame
	var react_lamp: OmniLight3D = null
	var react_box: MeshInstance3D = null
	if react != "":
		react_lamp = OmniLight3D.new()
		react_lamp.position = Vector3(1.5, 2.4, -1.5)
		react_lamp.omni_range = 9.0
		# Almost no direct light, so the image only shows what the lamp adds through the global illumination.
		react_lamp.light_energy = 0.002 if react == "lamp" else 3.0
		react_lamp.light_indirect_energy = 40.0 if react == "lamp" else 1.0
		react_lamp.shadow_enabled = true
		react_lamp.visible = react != "lamp"
		add_child(react_lamp)
		if react == "move":
			react_box = MeshInstance3D.new()
			var rbm := BoxMesh.new()
			rbm.size = Vector3(1.6, 1.6, 1.6)
			react_box.mesh = rbm
			var rmat := StandardMaterial3D.new()
			rmat.albedo_color = Color(0.9, 0.03, 0.03)
			react_box.material_override = rmat
			react_box.gi_mode = GeometryInstance3D.GI_MODE_DYNAMIC
			react_box.position = Vector3(1.0, 0.8, 2.4) # starts in the middle of the room, far from the back wall
			add_child(react_box)
	# Shaders that compile in the background (ray tracing hit shaders) change the picture until they are done: wait for them first.
	var pending_waited := 0
	if RenderingServer.has_method("get_raytracing_pending_shader_count"):
		while RenderingServer.get_raytracing_pending_shader_count() > 0 and pending_waited < 3000:
			await get_tree().process_frame
			pending_waited += 1
	# Wait --frames frames; every 8th frame the picture value is read. The GI has settled when it changed by less than 0.5 % for three readings in a row.
	var settle_series: Array[float] = []
	var settled_at := -1
	var calm := 0
	var waited := 0
	var dt_min := 1e9
	var dt_max := 0.0
	var limit := maxi(frames, max_frames) if converge else frames
	while waited < limit:
		if waited > 0:
			var dt := get_process_delta_time()
			dt_min = minf(dt_min, dt)
			dt_max = maxf(dt_max, dt)
		if waited % 8 == 7:
			await RenderingServer.frame_post_draw
			var v := _picture_value()
			if not settle_series.is_empty():
				var prev: float = settle_series[settle_series.size() - 1]
				calm = calm + 1 if absf(v - prev) <= 0.005 * maxf(v, 1e-5) else 0
				if calm >= 3 and settled_at < 0:
					settled_at = waited + 1
			settle_series.append(v)
			waited += 1
			if converge and settled_at >= 0 and waited >= frames:
				break
		else:
			await get_tree().process_frame
			waited += 1
	var last_delta := 0.0
	if settle_series.size() >= 2:
		last_delta = absf(settle_series[settle_series.size() - 1] - settle_series[settle_series.size() - 2]) / maxf(settle_series[settle_series.size() - 1], 1e-5)
	print("TEST_CONDITIONS fixed_fps=", 1 if (waited > 1 and dt_max - dt_min < 1e-6) else 0, " frame_dt_ms=", snappedf(dt_max * 1000.0, 0.01), " frames=", waited, " pending_shader_wait=", pending_waited, " gi_settled=", 1 if settled_at >= 0 else 0, " settled_at=", settled_at, " last_rel_change=", snappedf(last_delta, 0.0001))
	if sweep > 0.0 and dyn_obj != null:
		var n := int(ceil(sweep))
		for k in n + 1:
			var f := float(k) / float(n)
			dyn_obj.position = Vector3(lerpf(-6.0, 6.0, f), obj_pos.y, obj_pos.z)
			for i in 40:
				await get_tree().process_frame
			await RenderingServer.frame_post_draw
			get_viewport().get_texture().get_image().save_png(out.replace(".png", "") + "_" + str(k) + ".png")
	if react != "":
		# The event: the lamp goes on, or the red box jumps next to the back wall. The image value is read before it and then every 4 frames.
		await RenderingServer.frame_post_draw
		var base := _react_value(react)
		if react == "lamp":
			react_lamp.visible = true
		else:
			react_box.position = Vector3(-2.0, 0.8, -1.5)
		var series: Array[float] = []
		for k in 40:
			for i in 4:
				await get_tree().process_frame
			await RenderingServer.frame_post_draw
			series.append(_react_value(react))
		var final_v: float = series[series.size() - 1]
		var settled := -1
		for k in series.size():
			if absf(series[k] - base) >= 0.9 * absf(final_v - base):
				settled = (k + 1) * 4
				break
		var line := ""
		for k in series.size():
			if k % 4 == 3:
				line += " " + str(snappedf(series[k], 0.0001))
		print("REACT ", react, " before=", snappedf(base, 0.0001), " series(every 16 frames):", line)
		print("REACT_SETTLED frames=", settled, " before=", snappedf(base, 0.0001), " final=", snappedf(final_v, 0.0001), " first=", snappedf(series[0], 0.0001))
	await RenderingServer.frame_post_draw
	# Average GPU time of the last frames (only a rough guide on software Vulkan).
	var vp := get_viewport().get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(vp, true)
	var gpu_sum := 0.0
	for i in 20:
		await RenderingServer.frame_post_draw
		gpu_sum += RenderingServer.viewport_get_measured_render_time_gpu(vp)
	print("GPU_MS_AVG ", snappedf(gpu_sum / 20.0, 0.1))
	var img := get_viewport().get_texture().get_image()
	img.save_png(out)
	var small := img.duplicate()
	small.resize(32, 18, Image.INTERPOLATE_BILINEAR)
	var sum := 0.0
	var sum_lin := 0.0
	var rgb := Vector3.ZERO
	var rgb_lin := Vector3.ZERO
	for y in 18:
		for x in 32:
			var col: Color = small.get_pixel(x, y)
			sum += col.r * 0.2126 + col.g * 0.7152 + col.b * 0.0722
			var lin := col.srgb_to_linear()
			sum_lin += lin.r * 0.2126 + lin.g * 0.7152 + lin.b * 0.0722
			rgb += Vector3(col.r, col.g, col.b)
			rgb_lin += Vector3(lin.r, lin.g, lin.b)
	rgb /= 32.0 * 18.0
	rgb_lin /= 32.0 * 18.0
	print("MEAN_RGB_LIN ", snappedf(rgb_lin.x, 0.00001), " ", snappedf(rgb_lin.y, 0.00001), " ", snappedf(rgb_lin.z, 0.00001))
	print("MEAN_RGB ", snappedf(rgb.x, 0.0001), " ", snappedf(rgb.y, 0.0001), " ", snappedf(rgb.z, 0.0001))
	# MEAN_LUMA averages the encoded (sRGB) picture values, MEAN_LUMA_LIN the linear light: use the linear one to compare how much light two renderers give.
	print("MEAN_LUMA_LIN ", snappedf(sum_lin / (32.0 * 18.0), 0.00001))
	print("MEAN_LUMA ", snappedf(sum / (32.0 * 18.0), 0.0001), " bb=", bb, " quality=", quality, " cam=", cam, " door=", door)
	if "--back" in OS.get_cmdline_user_args():
		RenderQuality.set_level(0)
		print("BACK tier ", RenderQuality.get_gi_tier(), " bblight=", ProjectSettings.get_setting("rendering/global_illumination/bblight/enabled"), "/", ProjectSettings.get_setting("rendering/global_illumination/bblight/quality"))
	if level >= 0:
		print("LEVEL ", level, " tier ", RenderQuality.get_gi_tier(), " bblight=", ProjectSettings.get_setting("rendering/global_illumination/bblight/enabled"), "/", ProjectSettings.get_setting("rendering/global_illumination/bblight/quality"), " gpu ms ", RenderingServer.viewport_get_measured_render_time_gpu(get_viewport().get_viewport_rid()))
	get_tree().quit()


# Image value of the reaction test: mean luma (lamp) or mean redness of the walls and ceiling (upper 60 % of the image, without the red box itself) (move).
func _react_value(p_kind: String) -> float:
	var ri := get_viewport().get_texture().get_image()
	ri.resize(32, 18, Image.INTERPOLATE_BILINEAR)
	var v := 0.0
	for y in 18:
		for x in 32:
			var rc := ri.get_pixel(x, y)
			if p_kind == "lamp":
				v += rc.r * 0.2126 + rc.g * 0.7152 + rc.b * 0.0722
			else:
				var red := rc.r - 0.5 * (rc.g + rc.b)
				v += red if (red < 0.1 and y < 11) else 0.0
	return v / (32.0 * 18.0)


# Everything that decides how bright the picture is, one "name = value" line each, sorted, so that two builds can be compared with diff.
func _dump_env(p_env: Environment, p_camera: Camera3D) -> void:
	var lines := PackedStringArray()
	lines.append("VERSION " + str(Engine.get_version_info()))
	lines.append("FEATURE editor=" + str(OS.has_feature("editor")) + " debug=" + str(OS.is_debug_build()) + " renderer=" + RenderingServer.get_current_rendering_method())
	for prop in p_env.get_property_list():
		if prop.usage & PROPERTY_USAGE_STORAGE:
			lines.append("ENV " + prop.name + " = " + str(p_env.get(prop.name)))
	var sky_mat := p_env.sky.sky_material
	for prop in sky_mat.get_property_list():
		if prop.usage & PROPERTY_USAGE_STORAGE:
			lines.append("SKY " + prop.name + " = " + str(sky_mat.get(prop.name)))
	var attrs: CameraAttributes = p_camera.attributes
	if attrs == null:
		attrs = get_viewport().world_3d.camera_attributes
	lines.append("CAMERA_ATTRIBUTES " + ("none" if attrs == null else attrs.get_class()))
	if attrs != null:
		for prop in attrs.get_property_list():
			if prop.usage & PROPERTY_USAGE_STORAGE:
				lines.append("ATTR " + prop.name + " = " + str(attrs.get(prop.name)))
	var vp := get_viewport()
	for name in ["msaa_3d", "screen_space_aa", "use_taa", "use_debanding", "use_occlusion_culling", "scaling_3d_mode", "scaling_3d_scale", "positional_shadow_atlas_size", "fsr_sharpness", "texture_mipmap_bias"]:
		lines.append("VIEWPORT " + name + " = " + str(vp.get(name)))
	for prop in ProjectSettings.get_property_list():
		var n: String = prop.name
		if n.begins_with("rendering/") or n.begins_with("display/"):
			lines.append("PROJECT " + n + " = " + str(ProjectSettings.get_setting(n)))
	lines.sort()
	var text := "\n".join(lines) + "\n"
	var f := FileAccess.open("user://env_dump.txt", FileAccess.WRITE)
	f.store_string(text)
	f.close()
	print("ENV_DUMP written to ", ProjectSettings.globalize_path("user://env_dump.txt"), " (", lines.size(), " lines)")
