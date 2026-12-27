extends Node3D
## Old-man benchmark scene. Arguments after `--`:
##   --assets=<dir>        folder with old_man.glb and tex/ (default res://assets)
##   --light=studio|window|lamp|portrait
##   --mode=raster|pt      raster = Forward+, pt = path tracing (needs a ray tracing GPU)
##   --view=front|three|eyes|macro|portrait|cheek|nose|temple
##   --t=<seconds>         time in the 15 s sequence (stills; default 0)
##   --skin=std|noa  --eye=std|noa  --hair=std|noa   materials (std = StandardMaterial3D everywhere)
##   --out=<png>           still mode: wait --settle frames, save the viewport, print frame times, quit
##   --trans=0|1 (skin transmittance)  --sss=F  --rim=F  --oil=F --veins=F --caps=F --micro=F --detail=F (SkinMaterial v2 layers)  --clearcoat=0|1 (std eyes)
##   --tonemap=linear|filmic|aces|agx  (Cycles reference = linear/"Standard")  --noshadow  --hair=strand [--hair_color=0.64 --min_width_pixels=1.0]
##   --eyelids (EyeMaterial lid shading etc., needs PR 634)  --hair_fill=0.3 (more side hair)  --video (15 s clip camera, see make_video.sh)  --sweat_run (sweat keeps running in real time)
##   --size=WxH  --settle=N  --exposure=F  --compress  --spp=N  --bounces=N  --no-hair
## For video: use the recorder package (see docs/godot-noa/OLD_MAN_BENCHMARK.md).

var args := {}
var rig: FaceRig
var sweat_node: Node   # SkinSweat (loaded by name so that the project still parses on engine builds without it); --sweat_clip: keeps running while the head tilts
var mats: OldManMaterials
var cam: Camera3D
var env: Environment
var head_root: Node3D
var t := 0.0
var still := false
var frames := 0
var settle := 60
var out_path := ""
var gpu_times: Array[float] = []
var cpu_times: Array[float] = []
var ready_done := false
var ready_streak := 0
var ready_start_ms := 0
var frames_waited := 0

func _parse_args() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--"):
			var kv := a.substr(2).split("=", true, 1)
			args[kv[0]] = kv[1] if kv.size() > 1 else "1"

func _arg(k: String, d: String) -> String:
	return String(args.get(k, d))

func _ready() -> void:
	_parse_args()
	if args.has("out"):
		_exit_guard(float(_arg("watchdog", "900")), 2, true)   # a run that never finishes (hung worker thread) is killed instead of blocking the PC test
	var assets := _arg("assets", "res://assets")
	if assets.begins_with("res://"):
		assets = ProjectSettings.globalize_path(assets)
	if not _check_assets(assets):
		return   # quit(4) is on its way; do not load anything
	mats = OldManMaterials.new(assets)
	mats.eyelids = args.has("eyelids")
	mats.compress = args.has("compress")
	if args.has("size"):
		var s := _arg("size", "1920x1080").split("x")
		get_window().size = Vector2i(int(s[0]), int(s[1]))
	_load_character(assets.path_join(_arg("glb", "old_man.glb")))
	_build_environment()
	_build_camera()
	OldManLighting.apply(_arg("light", "studio"), self, env, float(_arg("exposure", "1.0")))
	if args.has("tonemap"):   # view transform: linear = Blender "Standard" (what the Cycles reference uses), filmic, aces, agx
		var tm := {"linear": Environment.TONE_MAPPER_LINEAR, "filmic": Environment.TONE_MAPPER_FILMIC, "aces": Environment.TONE_MAPPER_ACES, "agx": Environment.TONE_MAPPER_AGX}
		env.tonemap_mode = tm.get(_arg("tonemap", "filmic"), Environment.TONE_MAPPER_FILMIC)
	if args.has("noshadow"):   # diagnosis: does the shirt come out darker on the PC because of shadows?
		for ch in get_children():
			if ch is Light3D:
				(ch as Light3D).shadow_enabled = false
	# calibration: scales every area light. PC v18 (Build 53): face 0.26 (raster) / 0.30 (PT) against 0.458 in Cycles at 0.7, so about 1.15 for both
	var lscale := float(_arg("lightscale", "1.15" if _arg("light", "studio").begins_with("portrait") else "1.0"))
	for ch in get_children():
		if ch is Light3D:
			(ch as Light3D).light_energy *= lscale
	rig.setup(_find("Head") as MeshInstance3D, _find("Eye_L"), _find("Eye_R"), head_root)
	for bn_ in ["Head", "Lashes", "LidRim_L", "LidRim_R", "TearLine_L", "TearLine_R", "WetLine_L", "WetLine_R", "LidPatch_L", "LidPatch_R"]:
		var bm_ := _find(bn_) as MeshInstance3D
		if bm_ and bm_.mesh and bm_.find_blend_shape_by_name("Blink1") >= 0:
			rig.blink_meshes.append(bm_)
	if args.has("blink"):
		rig.blink_override = float(_arg("blink", "1"))   # --blink=1 holds the lids closed (test of assets_v21_blink); without it the blink times of FaceRig drive the shape
	print("OLDMAN blink morph on %d meshes" % rig.blink_meshes.size())
	if args.has("sweat"):
		_add_sweat(assets)
	t = float(_arg("t", "0"))
	still = args.has("out")
	out_path = _arg("out", "")
	settle = int(_arg("settle", "120" if _arg("mode", "raster") == "pt" else "60"))
	rig.apply(t)
	if args.has("video"):
		_video_apply(t)
	if args.has("sweat_clip"):
		_tilt_head(t)   # stills at --t= get the same head roll as the clip frame
	_set_mode(_arg("mode", "raster"))
	var vp := get_viewport().get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(vp, true)
	print("OLDMAN ready light=%s mode=%s view=%s t=%.2f skin=%s" % [_arg("light", "studio"), _arg("mode", "raster"), _arg("view", "front"), t, _arg("skin", "std")])

## --sweat=0.6 (amount) --sweat_t=10 (seconds simulated before the still) --sweat_size=2048|4096 --sweat_density=1 --sweat_seed=3
func _add_sweat(assets: String) -> void:
	var head := _find("Head") as MeshInstance3D
	if not ClassDB.class_exists("SkinSweat"):
		push_error("OLDMAN --sweat needs an engine build with SkinSweat (PR 638/646)")
		return
	var sw = ClassDB.instantiate("SkinSweat")
	sw.rate_texture = ImageTexture.create_from_image(Image.load_from_file(assets.path_join("sweat_rate.png")))
	if not args.has("sweat_field"):
		# Noa (2026-12-27): only one or two single beads, no field of drops. SkinSweat cannot place beads by count or position, only by a rate map in the
		# UV2 layout, so the map is zero except small discs at the wanted places (glands only grow where the rate is > 0): --sweat_spots="x,y,rate,radius_mm;..."
		# (head-space x, y of the skin surface point, front side). Default: a bead that forms on the lit forehead and runs down the wrinkles, plus a slow one
		# on the cheekbone that stays put. --sweat_field brings back the old field of drops.
		sw.rate_texture = _spot_rate_texture(int(_arg("sweat_size", "4096")), String(_arg("sweat_spots", "-0.020,0.855,1.0,1.2;-0.041,0.761,0.14,1.0")))
	sw.friction_texture = ImageTexture.create_from_image(Image.load_from_file(assets.path_join("sweat_friction.png")))
	sw.map_size = ClassDB.class_get_integer_constant("SkinSweat", "MAP_SIZE_4096" if int(_arg("sweat_size", "4096")) == 4096 else "MAP_SIZE_2048")
	sw.amount = float(_arg("sweat", "0.6"))
	sw.density = float(_arg("sweat_density", "1.0"))
	sw.random_seed = int(_arg("sweat_seed", "3"))
	sw.running = false
	sweat_node = sw
	add_child(sw)
	sw.target = sw.get_path_to(head)
	var t0 := Time.get_ticks_msec()
	sw.simulate(float(_arg("sweat_t", "10")))
	print("OLDMAN sweat %s in %d ms" % [str(sw.get_statistics()), Time.get_ticks_msec() - t0])
	sw.running = args.has("sweat_clip") or args.has("sweat_run")   # clip: the simulation goes on in real time, drops follow gravity as the head tilts

## Rate map for single beads: size x size, black except discs (rate in 0..1, radius in mm; the UV2 scale is taken from the mean size of the Head UV2 islands: 1 texel = mm_per_texel).
func _spot_rate_texture(size: int, spec: String) -> Texture2D:
	var head := _find("Head") as MeshInstance3D
	var arrs := (head.mesh as ArrayMesh).surface_get_arrays(0)
	var v: PackedVector3Array = arrs[Mesh.ARRAY_VERTEX]
	var uv2: PackedVector2Array = arrs[Mesh.ARRAY_TEX_UV2]
	var idx: PackedInt32Array = arrs[Mesh.ARRAY_INDEX]
	# mm per UV2 texel: median over triangles of sqrt(world area / uv area)
	var ratios: Array = []
	for t in range(0, idx.size() / 3, 97):
		var a := idx[t * 3]
		var b := idx[t * 3 + 1]
		var c := idx[t * 3 + 2]
		var wa := 0.5 * (v[b] - v[a]).cross(v[c] - v[a]).length() * 1.0e6   # mm^2
		var ua := 0.5 * absf((uv2[b] - uv2[a]).cross(uv2[c] - uv2[a])) * float(size) * float(size)
		if ua > 1.0e-6 and wa > 1.0e-6:
			ratios.append(sqrt(wa / ua))
	ratios.sort()
	var mm_px: float = ratios[ratios.size() / 2] if ratios.size() > 0 else 0.1
	var img := Image.create(size, size, false, Image.FORMAT_L8)
	img.fill(Color(0, 0, 0))
	for sp in spec.split(";", false):
		var f := sp.split(",")
		if f.size() < 4:
			continue
		var px := float(f[0])
		var py := float(f[1])
		var best := -1
		var bz := -1.0e9
		for i in v.size():
			if absf(v[i].x - px) < 0.0015 and absf(v[i].y - py) < 0.0015 and v[i].z > bz:
				bz = v[i].z
				best = i
		if best < 0:
			push_error("OLDMAN sweat spot %s: no skin vertex found" % sp)
			continue
		var c2 := uv2[best] * float(size)
		var rp := maxf(float(f[3]) / mm_px, 1.5)
		var val := clampf(float(f[2]), 0.0, 1.0)
		for y in range(maxi(int(c2.y - rp) - 1, 0), mini(int(c2.y + rp) + 2, size)):
			for x in range(maxi(int(c2.x - rp) - 1, 0), mini(int(c2.x + rp) + 2, size)):
				var d := Vector2(x + 0.5, y + 0.5).distance_to(c2) / rp
				if d <= 1.0:
					img.set_pixel(x, y, Color(val, val, val))
		print("OLDMAN sweat spot at %s uv2 %s radius %.1f px (%.3f mm/px) rate %.2f" % [str(v[best]), str(uv2[best]), rp, mm_px, val])
	return ImageTexture.create_from_image(img)

## --sweat_clip --sweat_tilt=35: the head rolls about the view axis (ear towards the shoulder) between 1 s and 3 s, holds, then rolls the other way
## between 4.5 s and 6 s, so that running drops change direction. Pivot = middle of the neck/head.
## --video: the 15 s clip. Slow push-in and a small orbit from the lit side of the face to the middle (85 mm-like lens, 16:9), the shirt breathes,
## head and eyes come from FaceRig. Everything is a pure function of the time (works with --fixed-fps and --write-movie, and for stills with --t=).
func _video_apply(tm: float) -> void:
	var k := clampf(tm / FaceRig.SEQ_LENGTH, 0.0, 1.0)
	var e := k * k * (3.0 - 2.0 * k)
	var dist := lerpf(1.55, 0.92, e)
	var yaw := deg_to_rad(lerpf(-15.0, 6.0, e) + 0.35 * sin(tm * 0.9) + 0.2 * sin(tm * 2.3 + 1.0))   # slow orbit plus a little hand-held drift
	var look := Vector3(0.0, lerpf(0.700, 0.772, e), 0.05)
	cam.fov = lerpf(21.0, 15.5, e)
	var pos := look + Vector3(sin(yaw), 0.015 * sin(tm * 0.5), cos(yaw)) * dist
	cam.look_at_from_position(pos, look + Vector3(0.002 * sin(tm * 1.3), 0.002 * sin(tm * 1.9), 0.0), Vector3.UP)
	var shirt := _find("Shirt") as Node3D
	if shirt != null:   # breathing: the chest and shoulders lift and widen a little (about 4 breaths per 15 s)
		var b := 0.5 + 0.5 * sin(tm * TAU * 0.24)
		var pv := Vector3(0.0, 0.55, 0.0)
		var bs := Basis().scaled(Vector3(1.0 + 0.0035 * b, 1.0 + 0.006 * b, 1.0 + 0.0035 * b))
		shirt.transform = Transform3D(bs, pv - bs * pv + Vector3(0.0, 0.0012 * b, 0.0))

func _tilt_head(tm: float) -> void:
	var peak := deg_to_rad(float(_arg("sweat_tilt", "35")))
	var a := peak * smoothstep(1.0, 3.0, tm) - peak * 1.5 * smoothstep(4.5, 6.0, tm)
	var pivot := Vector3(0, 0.775, 0.05)
	var b := Basis(Vector3(0, 0, 1), a)
	head_root.transform = Transform3D(b, pivot - b * pivot)

func _skin_opts() -> Dictionary:
	# Defaults = what the good 3.5 s frame of the PC clip used (the bare flags --oil --veins --caps --micro --detail meant 1.0 each):
	var o := {"trans": _arg("trans", "1") != "0", "oil": 1.0, "veins": 1.0, "caps": 1.0, "micro": 1.0, "detail": 1.0}
	if args.has("sss"):
		o["sss"] = float(_arg("sss", "0.6"))
	for k_ in ["spec", "nscale", "rscale", "oil", "veins", "caps", "micro", "detail", "skinscale", "fuzz"]:
		if args.has(k_):
			o[k_] = float(_arg(k_, "0"))
	if args.has("skintint"):
		var tp := _arg("skintint", "1,1,1").split(",")
		o["skintint"] = Color(float(tp[0]), float(tp[1]), float(tp[2]))
	o["noao"] = args.has("noao")
	o["norough"] = args.has("norough")
	if args.has("rim"):
		o["rim"] = float(_arg("rim", "0.25"))
	return o

## Fails loudly when the assets folder is incomplete (v18 on the PC silently fell back to a dark shirt colour because cloth_albedo.png was missing).
## Checks the files of manifest.json (name -> size in bytes, made by make_manifest.py) or, without a manifest, a built-in list of required files.
## --allow_fallbacks continues anyway (the materials then use their plain fallback colours).
const REQUIRED := ["old_man.glb", "tex/skin_albedo.png", "tex/skin_normal.png", "tex/skin_roughness.png", "tex/skin_ao.png", "tex/skin_sss.png", "tex/skin_veins.png",
	"tex/skin_detail_normal.png", "tex/skin_detail_normal_nose.png", "tex/skin_detail_normal_fore.png", "tex/skin_region.png", "tex/skin_info.json", "tex/eye_albedo.png",
	"tex/eye_iris.png", "tex/eye_iris_pupil.png", "tex/eye_sclera.png", "tex/cloth_albedo.png", "tex/cloth_normal.png"]

func _check_assets(assets: String) -> bool:
	var missing: Array[String] = []
	var wrong: Array[String] = []
	var mpath := assets.path_join("manifest.json")
	var files: Dictionary = {}
	if FileAccess.file_exists(mpath):
		var parsed = JSON.parse_string(FileAccess.get_file_as_string(mpath))
		if parsed is Dictionary:
			files = parsed
	if files.is_empty():
		print("OLDMAN no manifest.json in %s, checking the built-in list of required files" % assets)
		for f in REQUIRED:
			files[f] = -1
	for f in files:
		var p := assets.path_join(f)
		if not FileAccess.file_exists(p):
			missing.append(f)
			continue
		var want := int(files[f])
		if want >= 0:
			var fh := FileAccess.open(p, FileAccess.READ)
			var got := fh.get_length() if fh else -1
			if got != want:
				wrong.append("%s (%d bytes, manifest says %d)" % [f, got, want])
	if missing.is_empty() and wrong.is_empty():
		print("OLDMAN assets ok: %d files checked" % files.size())
		return true
	for f in missing:
		push_error("OLDMAN assets: missing file %s in %s" % [f, assets])
	for f in wrong:
		push_error("OLDMAN assets: wrong size %s" % f)
	if args.has("allow_fallbacks"):
		push_warning("OLDMAN assets incomplete, continuing because of --allow_fallbacks (plain fallback materials will be used)")
		return true
	push_error("OLDMAN assets incomplete (%d missing, %d wrong size): stopping. Copy the whole assets folder, or use --allow_fallbacks." % [missing.size(), wrong.size()])
	get_tree().quit(4)
	return false

func _find(n: String) -> Node:
	return head_root.find_child(n, true, false)

func _load_character(path: String) -> void:
	var doc := GLTFDocument.new()
	var state := GLTFState.new()
	var err := doc.append_from_file(path, state)
	if err != OK:
		push_error("cannot load " + path)
		get_tree().quit(1)
		return
	var scene := doc.generate_scene(state)
	head_root = Node3D.new()
	head_root.name = "HeadRoot"
	add_child(head_root)
	for c in scene.get_children():
		scene.remove_child(c)
		c.owner = null
		head_root.add_child(c)
	scene.free()
	rig = FaceRig.new()
	add_child(rig)
	var skin := _arg("skin", "std")
	var skin_mat: Material = mats.skin_noa(_skin_opts()) if skin == "noa" else mats.skin_std(_skin_opts())
	if skin.begins_with("diag_"):   # texture diagnosis: diag_grey (lit grey, no textures), diag_normal (lit grey + normal map), diag_albedo / diag_ao / diag_rough (that texture unshaded)
		var dm := StandardMaterial3D.new()
		dm.albedo_color = Color(0.7, 0.7, 0.7)
		dm.roughness = 0.6
		match skin:
			"diag_normal":
				dm.normal_enabled = true
				dm.normal_texture = mats.tex("skin_normal.png", true, true)
			"diag_albedo", "diag_ao", "diag_rough":
				dm.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
				dm.albedo_color = Color.WHITE
				dm.albedo_texture = mats.tex({"diag_albedo": "skin_albedo.png", "diag_ao": "skin_ao.png", "diag_rough": "skin_roughness.png"}[skin])
		skin_mat = dm
	(_find("Head") as MeshInstance3D).set_surface_override_material(0, skin_mat)
	for pn_ in ["LidPatch_L", "LidPatch_R"]:   # the closing upper lid (assets_v21_blink): same skin material
		var pm_ := _find(pn_) as MeshInstance3D
		if pm_:
			pm_.set_surface_override_material(0, skin_mat)
	mats.eye_cornea_roughness = float(_arg("cornea_rough", "0.04"))
	var eye_mat: Material = mats.eye_noa() if _arg("eye", "std") == "noa" else mats.eye_std(_arg("clearcoat", "1") != "0")
	(_find("Eye_L") as MeshInstance3D).set_surface_override_material(0, eye_mat)
	(_find("Eye_R") as MeshInstance3D).set_surface_override_material(0, eye_mat)
	# the mouth parts only exist in the older MakeHuman-based assets
	for n in ["Teeth_Upper", "Teeth_Lower"]:
		var tm := _find(n) as MeshInstance3D
		if tm:
			tm.set_surface_override_material(0, mats.teeth())
	for n in ["Tongue", "MouthInterior"]:
		var mm := _find(n) as MeshInstance3D
		if mm:
			mm.set_surface_override_material(0, mats.mucosa())
	for n in ["Caruncle_L", "Caruncle_R"]:
		var cm := _find(n) as MeshInstance3D
		if cm:
			cm.set_surface_override_material(0, mats.caruncle())
	for n in ["TearLine_L", "TearLine_R", "WetLine_L", "WetLine_R"]:
		var tl := _find(n) as MeshInstance3D
		if tl:
			tl.set_surface_override_material(0, mats.wet_rim())
			tl.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	for n in ["LidRim_L", "LidRim_R"]:
		var lr := _find(n) as MeshInstance3D
		if lr:
			lr.set_surface_override_material(0, mats.plain(Color(0.50, 0.30, 0.27), 0.6, 0.3))
	var shirt := _find("Shirt") as MeshInstance3D
	if shirt:
		mats.cloth_normal = _arg("shirtnormal", "1") != "0"
		var cm_ = mats.cloth()
		shirt.set_surface_override_material(0, cm_)
	var hair_off := args.has("no-hair")
	for hn_ in String(_arg("hide", "")).split(",", false):   # --hide=Hair,Beard,Head,... hides meshes by name (diagnosis)
		var hm_ := _find(hn_) as Node3D
		if hm_:
			hm_.visible = false
	if float(_arg("hair_lift", "-0.007")) != 0.0:   # hair.py keeps every strand 1.6 mm above the scalp (push_out); seen edge-on that shell is the dark band along the crown silhouette. Scaling the Hair mesh about the head centre by -0.7 % pulls it about 0.8 mm in (cloud: band gone; --hair_lift=0 switches it off, a v22 hair asset should use a smaller margin instead)
		var hl_ := _find("Hair") as Node3D
		if hl_:
			var sc_ := 1.0 + float(_arg("hair_lift", "-0.007"))
			var pv_ := Vector3(0.0, 0.78, 0.03)
			hl_.transform = Transform3D(Basis().scaled(Vector3.ONE * sc_), pv_ - pv_ * sc_)
	if args.has("hair_fill") and not hair_off:
		_hair_fill(_find("Hair") as MeshInstance3D, float(_arg("hair_fill", "0.3")))
	for n in ["Brows", "Lashes", "Hair", "HairFill", "Beard"]:
		var mi := _find(n) as MeshInstance3D
		if mi == null:
			continue
		if hair_off:
			mi.visible = false
			continue
		var hs := float(_arg("hairscale", "0.65"))   # calibrated against the Cycles reference on the PC (0.5 was too dark there, 1.0 about 2.4x too bright in the cloud)
		var col := Color(0.82, 0.82, 0.82) * hs
		if n == "Lashes":
			col = Color(0.20, 0.18, 0.16)
		if n == "Hair" and args.has("hair_group"):
			_hair_group(mi, _arg("hair_group", "all"))
		if args.has("strand_data_test") and n != "Lashes":   # cloud check of the tangent / UV2 data without the material class
			_add_strand_data(mi)
		if _arg("hair", "std") == "strand" and n != "Lashes" and ClassDB.class_exists("StrandHairMaterial"):
			# StrandHairMaterial (PR 624): strand lighting + minimum width in pixels. Needs TANGENT (root to tip) and UV2.x = +-1 on the ribbon sides.
			_add_strand_data(mi)
			var sm = ClassDB.instantiate("StrandHairMaterial")
			var sh_ = sm.get("shader")   # engines with PR 672/675 (strand lobes under area lights, multiple_scattering): hair_color 1.0 = vertex colour as Cycles uses it; older engines keep the cloud-calibrated 0.8
			var ms_ok: bool = sh_ is Shader and (sh_ as Shader).code.contains("multiple_scattering")
			if _arg("hair_engine", "auto") != "auto":
				ms_ok = _arg("hair_engine", "auto") == "new"   # --hair_engine=new|old forces the choice when the shader cannot be inspected
			if n == "Hair":
				print("OLDMAN strand hair: shader inspectable=%s, multiple_scattering parameter=%s" % [str(sh_ is Shader), str(ms_ok)])
			var hc := float(_arg("hair_color", "1.0" if ms_ok else "0.8"))
			if ms_ok:
				sm.set_shader_parameter("multiple_scattering", float(_arg("hp_multiple_scattering", "0.8")))
			# hair_color is a grey value (sRGB). Cloud sweep (old engine) on v21 (beard box mean, Cycles 0.374): 0.55 -> 0.168, 0.8 -> 0.383, 1.0 -> 0.630; root_darkening, scatter, primary_strength and min_width_pixels changed nothing visible. The shader default (brown) was 2.6x too dark
			sm.set_shader_parameter("hair_color", Color(hc, hc, hc))   # set() would be ignored: shader parameters are only reachable through set_shader_parameter (the default hair_color is brown)
			sm.set_shader_parameter("min_width_pixels", float(_arg("min_width_pixels", "1.0")))
			sm.set_shader_parameter("strand_width", {"Beard": 0.00027, "Brows": 0.00010}.get(n, 0.00016))   # widths of the ribbons in hair.py (v20)
			sm.set_shader_parameter("tip_width_scale", {"Brows": 0.06, "Hair": 0.05}.get(n, 0.08))
			sm.set_shader_parameter("strand_variation", float(_arg("strand_variation", "0.6")))        # PR 635 (ignored by builds without it)
			sm.set_shader_parameter("occlusion_strength", float(_arg("occlusion_strength", "1.0")))   # needs COLOR.a from build_new_head.py --hair-occlusion
			sm.set_shader_parameter("occlusion_power", float(_arg("occlusion_power", "1.5")))
			for k_ in args:   # --hp_<parameter>=<float> sets any shader parameter of the strand materials (single-parameter experiments)
				if String(k_).begins_with("hp_"):
					sm.set_shader_parameter(String(k_).substr(3), float(args[k_]))
			mi.set_surface_override_material(0, sm)
			mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_ON
			continue
		var hm := mats.hair_std(col)
		if n == "Hair" or n == "Beard" or n == "Brows":
			hm.vertex_color_use_as_albedo = true
		mi.set_surface_override_material(0, hm)
		mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_ON

## --hair_group=main|loose|crown|notcrown|short|long|tall (diagnosis): keeps only the strands of one group of the Hair mesh (loose = the last 320 strands of hair.py,
## crown = root above y 0.855 and |x| < 0.07, short = arc length < 2 cm, tall = root-to-tip rise above 1 cm). Prints the strand counts of every group.
func _hair_group(mi: MeshInstance3D, mode: String) -> void:
	var am := mi.mesh as ArrayMesh
	var arr := am.surface_get_arrays(0)
	var v: PackedVector3Array = arr[Mesh.ARRAY_VERTEX]
	var uv: PackedVector2Array = arr[Mesh.ARRAY_TEX_UV]
	var idx: PackedInt32Array = arr[Mesh.ARRAY_INDEX]
	var sections := v.size() / 2
	var strand_of := PackedInt32Array()
	strand_of.resize(sections)
	var first: Array[int] = []
	for p in sections:
		if uv[2 * p].y < 1e-6:
			first.append(p)
		strand_of[p] = first.size() - 1
	var ns := first.size()
	var keep := PackedByteArray()
	keep.resize(ns)
	var cnt := {"main": 0, "loose": 0, "crown": 0, "short": 0, "tall": 0}
	for si in ns:
		var p0 := first[si]
		var p1 := first[si + 1] if si + 1 < ns else sections
		var root := (v[2 * p0] + v[2 * p0 + 1]) * 0.5
		var tip := (v[2 * (p1 - 1)] + v[2 * (p1 - 1) + 1]) * 0.5
		var arc := 0.0
		for p in range(p0 + 1, p1):
			arc += ((v[2 * p] + v[2 * p + 1]) * 0.5 - (v[2 * (p - 1)] + v[2 * (p - 1) + 1]) * 0.5).length()
		var loose := si >= ns - 320
		var crown := root.y > 0.855 and absf(root.x) < 0.07
		var sh := arc < 0.02
		var tall := tip.y - root.y > 0.01
		cnt["loose" if loose else "main"] += 1
		cnt["crown"] += 1 if crown else 0
		cnt["short"] += 1 if sh else 0
		cnt["tall"] += 1 if tall else 0
		var k := true
		match mode:
			"main": k = not loose
			"loose": k = loose
			"crown": k = crown and not loose
			"notcrown": k = not crown and not loose
			"short": k = sh and not loose
			"long": k = not sh and not loose
			"tall": k = tall and not loose
		keep[si] = 1 if k else 0
	var ni := PackedInt32Array()
	for i in range(0, idx.size(), 3):
		if keep[strand_of[idx[i] >> 1]] == 1:
			ni.append(idx[i]); ni.append(idx[i + 1]); ni.append(idx[i + 2])
	arr[Mesh.ARRAY_INDEX] = ni
	am.clear_surfaces()
	am.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr)
	print("OLDMAN hair_group %s: %d strands total, groups %s, kept triangles %d" % [mode, ns, str(cnt), ni.size() / 3])

## --hair_fill=0.3: more hair at the sides without a new asset. A copy of a fraction (0..1 of the side strands, |root x| > 4.5 cm) of the Hair strands,
## every copy shifted by up to 1.4 mm in a fixed random direction, as its own mesh "HairFill" (same material handling as Hair).
func _hair_fill(hair: MeshInstance3D, frac: float) -> void:
	if hair == null or frac <= 0.0:
		return
	var am := hair.mesh as ArrayMesh
	var arr := am.surface_get_arrays(0)
	var v: PackedVector3Array = arr[Mesh.ARRAY_VERTEX]
	var uv: PackedVector2Array = arr[Mesh.ARRAY_TEX_UV]
	var idx: PackedInt32Array = arr[Mesh.ARRAY_INDEX]
	var sections := v.size() / 2
	var strand_of := PackedInt32Array()
	strand_of.resize(sections)
	var sel := PackedByteArray()
	var cur := -1
	var rng := RandomNumberGenerator.new()
	rng.seed = 77
	var off := PackedVector3Array()
	for p in sections:
		if uv[2 * p].y < 1e-6:   # V = 0: first cross-section of a strand
			cur += 1
			var root := (v[2 * p] + v[2 * p + 1]) * 0.5
			var ok := absf(root.x) > 0.045 and rng.randf() < frac
			sel.append(1 if ok else 0)
			off.append(Vector3(rng.randf_range(-1, 1), rng.randf_range(-1, 1), rng.randf_range(-1, 1)).normalized() * rng.randf_range(0.0004, 0.0014))
		strand_of[p] = cur
	var nv := v.duplicate()
	for p in sections:
		var si := strand_of[p]
		if sel[si] == 1:
			nv[2 * p] += off[si]
			nv[2 * p + 1] += off[si]
	var ni := PackedInt32Array()
	for i in range(0, idx.size(), 3):
		if sel[strand_of[idx[i] >> 1]] == 1:
			ni.append(idx[i])
			ni.append(idx[i + 1])
			ni.append(idx[i + 2])
	arr[Mesh.ARRAY_VERTEX] = nv
	arr[Mesh.ARRAY_INDEX] = ni
	var fm := ArrayMesh.new()
	fm.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr)
	var mi := MeshInstance3D.new()
	mi.name = "HairFill"
	mi.mesh = fm
	hair.get_parent().add_child(mi)
	mi.transform = hair.transform
	var nsel := 0
	for b in sel:
		nsel += b
	print("OLDMAN hair_fill: %d of %d strands copied" % [nsel, sel.size()])

## Adds ARRAY_TANGENT (strand direction, root to tip) and ARRAY_TEX_UV2 (x = +1 on the ribbon side in direction cross(tangent, normal), -1 on the other)
## to a hair mesh made of ribbons: vertex 2p and 2p+1 are the two sides of cross-section p, V (UV.y) grows from root to tip within a strand.
func _add_strand_data(mi: MeshInstance3D) -> void:
	var am := mi.mesh as ArrayMesh
	if am == null:
		return
	var arr := am.surface_get_arrays(0)
	var v: PackedVector3Array = arr[Mesh.ARRAY_VERTEX]
	var uv: PackedVector2Array = arr[Mesh.ARRAY_TEX_UV]
	var nrm: PackedVector3Array = arr[Mesh.ARRAY_NORMAL]
	var n := v.size() / 2
	for i in range(0, min(n, 2000)):   # check the pair layout
		if absf(uv[2 * i].y - uv[2 * i + 1].y) > 1e-6:
			push_error("OLDMAN strand data: vertex pairs are not ribbon cross-sections (%s)" % mi.name)
			return
	var tan := PackedFloat32Array()
	tan.resize(v.size() * 4)
	var uv2 := PackedVector2Array()
	uv2.resize(v.size())
	var mism := 0
	for p in n:
		var mid := (v[2 * p] + v[2 * p + 1]) * 0.5
		var t: Vector3
		if p + 1 < n and uv[2 * (p + 1)].y > uv[2 * p].y:
			t = ((v[2 * (p + 1)] + v[2 * (p + 1) + 1]) * 0.5 - mid)
		elif p > 0:
			t = mid - (v[2 * (p - 1)] + v[2 * (p - 1) + 1]) * 0.5
		else:
			t = Vector3.UP
		t = t.normalized()
		var side := (v[2 * p + 1] - v[2 * p])
		var dirn := t.cross(nrm[2 * p])
		var sgn := 1.0 if side.dot(dirn) >= 0.0 else -1.0   # +1 goes to the second vertex when it lies in direction cross(t, n)
		if sgn < 0.0:
			mism += 1
		for k in 2:
			var i := 2 * p + k
			tan[4 * i] = t.x; tan[4 * i + 1] = t.y; tan[4 * i + 2] = t.z; tan[4 * i + 3] = 1.0
			uv2[i] = Vector2((sgn if k == 1 else -sgn), 0.0)
	arr[Mesh.ARRAY_TANGENT] = tan
	arr[Mesh.ARRAY_TEX_UV2] = uv2
	var mat := am.surface_get_material(0)
	var bsh := am.surface_get_blend_shape_arrays(0)   # a mesh with morph targets (Brows in assets_v21_blink) must get them back, or the new surface is dropped (blend shape count mismatch) and the hair vanishes
	am.clear_surfaces()
	am.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr, bsh)
	print("OLDMAN strand data ", mi.name, ": ", n, " cross-sections, ", mism, " with the second vertex on the -cross(t,n) side")
	if mat:
		am.surface_set_material(0, mat)

func _build_environment() -> void:
	env = Environment.new()
	env.ssao_enabled = not args.has("nossao")
	env.ssao_radius = 0.05
	env.ssao_intensity = 1.5
	env.glow_enabled = true
	env.glow_intensity = 0.15
	env.glow_strength = 0.8
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

func _build_camera() -> void:
	cam = Camera3D.new()
	cam.name = "MainCamera"
	add_child(cam)
	cam.current = true
	var view := _arg("view", "front")
	var look := Vector3(0, 0.785, 0.05)
	var pos := Vector3(0, 0.785, 1.05)
	cam.fov = 17.0
	match view:
		"three":
			pos = look + Vector3(sin(deg_to_rad(28.0)), 0.0, cos(deg_to_rad(28.0))) * 1.0
			cam.fov = 17.0
		"v36front", "v36three":
			# same framing as render_blend.py --cam front|three (85 mm lens on a 36 mm sensor along the long side, 1.1 m away, centre 0.115 m under the top of the head)
			cam.fov = rad_to_deg(2.0 * atan(18.0 / 85.0))
			look = Vector3(0, 0.8949 - 0.115, 0)
			var yaw := 30.0 if view == "v36three" else 0.0
			pos = look + Vector3(sin(deg_to_rad(yaw)), 0.0, cos(deg_to_rad(yaw))) * 1.1
		"eyes3":   # both eyes from the side (three-quarter), for the blink
			look = Vector3(0.02, 0.79, 0.12)
			pos = look + Vector3(sin(deg_to_rad(38.0)), 0.0, cos(deg_to_rad(38.0))) * 0.55
			cam.fov = 9.0
		"scalp":   # top of the head seen like the clip camera at 3.5 s (yaw -9, slightly above), for the ring / speckle repro
			look = Vector3(0.0, 0.86, 0.02)
			pos = look + Vector3(sin(deg_to_rad(-9.0)), 0.12, cos(deg_to_rad(-9.0))).normalized() * 0.7
			cam.fov = 13.0
		"eyes":
			look = Vector3(0, 0.79, 0.12)
			pos = Vector3(0.0, 0.79, 0.62)
			cam.fov = 8.0
		"portrait":
			look = Vector3(0, 0.775, 0.05)
			pos = Vector3(0, 0.775, 1.05)
			cam.fov = 14.0
		"cheek", "nose", "temple":
			# close-ups of skin, framed like the Cycles reference (100 mm lens, 0.5 m away)
			cam.fov = 11.6
			if view == "cheek":
				look = Vector3(0.045, 0.735, 0.10)
				pos = look + Vector3(0, 0, 0.5)
			elif view == "nose":
				look = Vector3(0.0, 0.75, 0.14)
				pos = look + Vector3(0, 0, 0.5)
			else:
				look = Vector3(-0.065, 0.80, 0.075)
				pos = look + Vector3(sin(deg_to_rad(-40.0)), 0.0, cos(deg_to_rad(-40.0))) * 0.5
		"mouth":
			cam.fov = 11.6
			look = Vector3(0.0, 0.705, 0.14)
			pos = look + Vector3(0, 0, 0.5)
		"neck":
			cam.fov = 14.0
			look = Vector3(0.0, 0.60, 0.05)
			pos = look + Vector3(0, 0, 0.8)
		"macro":
			look = Vector3(0.03, 0.74, 0.14)
			pos = Vector3(0.03, 0.74, 0.5)
			cam.fov = 11.0
	cam.look_at_from_position(pos, look, Vector3.UP)
	var attrs := CameraAttributesPractical.new()
	attrs.dof_blur_far_enabled = args.has("dof")
	attrs.dof_blur_near_enabled = false
	attrs.dof_blur_far_distance = 1.2
	attrs.dof_blur_amount = 0.04
	cam.attributes = attrs

func _set_mode(mode: String) -> void:
	if mode == "pt":
		env.pathtracing_enabled = true
		env.pathtracing_samples_per_pixel = int(_arg("spp", "4"))
		env.pathtracing_max_bounces = int(_arg("bounces", "6"))
		env.pathtracing_denoiser = int(_arg("denoiser", "2"))   # 0 = off, 2 = the denoiser that was hard-coded so far
		RenderingServer.set_raytracing_mode(RenderingServer.RAYTRACING_MODE_PATHTRACED)
		print("OLDMAN path tracing requested, available=", RenderingServer.is_raytracing_available())
	else:
		RenderingServer.set_raytracing_mode(RenderingServer.RAYTRACING_MODE_OFF)

func _wait_ready() -> bool:
	# Shaders (and, in path tracing, the acceleration structures) compile asynchronously: a still taken before that shows
	# white eyes and unfinished hair. Wait until the renderer reports no reason to be not ready for 10 frames in a row
	# (cap 120 s), only then start counting the settle frames.
	if ready_done or not still or not RenderingServer.has_method("get_rendering_not_ready_reasons"):
		return true
	var r := int(RenderingServer.call("get_rendering_not_ready_reasons"))
	ready_streak = ready_streak + 1 if r == 0 else 0
	if ready_start_ms == 0:
		ready_start_ms = Time.get_ticks_msec()
	var waited := (Time.get_ticks_msec() - ready_start_ms) / 1000.0
	if ready_streak >= 10 or waited > 120.0:
		ready_done = true
		frames = 0
		print("OLDMAN WAIT_READY done after %.2f s, %d frames (capped=%s, last reasons=%d)" % [waited, frames_waited, str(waited > 120.0), r])
		return true
	frames_waited += 1
	return false

func _process(delta: float) -> void:
	if not _wait_ready():
		return
	frames += 1
	if not still:
		t += delta
		rig.apply(fposmod(t, FaceRig.SEQ_LENGTH) if args.has("loop") else minf(t, FaceRig.SEQ_LENGTH))
		if args.has("video"):
			_video_apply(minf(t, FaceRig.SEQ_LENGTH))
		if args.has("sweat_clip"):
			_tilt_head(t)
		return
	var vp := get_viewport().get_viewport_rid()
	if frames > settle - 30:
		gpu_times.append(RenderingServer.viewport_get_measured_render_time_gpu(vp))
		cpu_times.append(RenderingServer.viewport_get_measured_render_time_cpu(vp))
	if frames >= settle:
		_finish()

## Kills the process after `seconds` if it is still alive: a small detached shell process does it (no Thread object in this script, so nothing can be
## destroyed unjoined at exit; v21 aborted at exit with "Thread object is being destroyed without its completion"). Linux and macOS only.
var _guard_pids: Array[int] = []

func _exit_guard(seconds: float, _code: int, cancel_on_exit := false) -> void:
	if OS.get_name() != "Linux" and OS.get_name() != "macOS":
		return
	var pid := OS.get_process_id()
	var cmd := "exec </dev/null >/dev/null 2>&1; sleep %d; kill -0 %d 2>/dev/null && kill -9 %d" % [int(seconds), pid, pid]   # no inherited pipes: a script that waits for the output of this run must not wait for the guard
	var gp := OS.create_process("/bin/sh", ["-c", cmd])
	if cancel_on_exit and gp > 0:
		_guard_pids.append(gp)

func _exit_tree() -> void:
	for gp in _guard_pids:   # the long watchdog is not needed any more; the short guard after saving stays (it protects the shutdown itself)
		OS.kill(gp)

## Mean linear luma and standard deviation of a pixel box (picture is the sRGB-encoded viewport image).
func _box_stats(img: Image, r: Rect2i) -> Vector2:
	var s := 0.0
	var s2 := 0.0
	var k := 0
	for y in range(r.position.y, r.end.y, 2):
		for x in range(r.position.x, r.end.x, 2):
			var c := img.get_pixel(x, y).srgb_to_linear()
			var l := 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b
			s += l
			s2 += l * l
			k += 1
	var m := s / maxf(k, 1)
	return Vector2(m, sqrt(maxf(s2 / maxf(k, 1) - m * m, 0.0)))

var _blink_series: Array = []
var _blink_series_started := false

func _finish() -> void:
	if args.has("blink_series"):   # --blink_series=0,0.25,0.5,0.75,1: one picture per blink value in one run (out_path gets _b0.25 etc.)
		if not _blink_series_started:
			_blink_series_started = true
			for v_ in String(_arg("blink_series", "0,1")).split(",", false):
				_blink_series.append(float(v_))
			rig.blink_override = _blink_series[0]
			rig.apply(t)
			frames = settle - 6
			return
		var cur := rig.blink_override
		get_viewport().get_texture().get_image().save_png(out_path.get_basename() + "_b%.2f.png" % cur)
		_blink_series.pop_front()
		if _blink_series.size() > 0:
			rig.blink_override = _blink_series[0]
			rig.apply(t)
			frames = settle - 6
			return
	var img := get_viewport().get_texture().get_image()
	var err := img.save_png(out_path)
	if img.get_size() == Vector2i(1050, 1320):   # the boxes of the PC comparison (FACE, SHIRT, HAIR TOP, BEARD)
		var f := _box_stats(img, Rect2i(380, 480, 320, 280))
		var sh := _box_stats(img, Rect2i(100, 1180, 300, 120))
		var ht := _box_stats(img, Rect2i(330, 330, 370, 140))
		var bd := _box_stats(img, Rect2i(430, 980, 210, 80))
		print("OLDMAN BOX face=%.4f shirt=%.4f hairtop=%.4f beard_mean=%.4f beard_std=%.4f" % [f.x, sh.x, ht.x, bd.x, bd.y])
	_exit_guard(10.0, 3)
	var g := 0.0
	var c := 0.0
	for v in gpu_times:
		g += v
	for v in cpu_times:
		c += v
	var n := maxf(gpu_times.size(), 1)
	print("OLDMAN saved %s err=%d size=%s" % [out_path, err, img.get_size()])
	var vram := RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_VIDEO_MEM_USED) / 1048576.0
	print("OLDMAN FRAMETIME gpu_ms=%.2f cpu_ms=%.2f (mean of last %d frames) vram_mb=%.0f" % [g / n, c / n, gpu_times.size(), vram])
	get_tree().quit()
