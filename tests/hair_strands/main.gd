extends Node3D

# Strand hair shading checks (shader tests/hair_strands/strand_hair.gdshader, the same code as StrandHairMaterial).
# Scenes (--scene=<name>, default lobes):
#   lobes:  one wide ribbon, strand along the screen's vertical axis, a directional light swept in inclination; prints the rendered
#           brightness next to an independent GDScript evaluation of the same hair model ("HAIR lobes theta=.. rendered=.. model=.. ratio=..",
#           the ratio is constant when the shader does what it should) and the position of the highlight peak.
#   rotate: the same ribbon and light turned by 40 degrees about the view axis: the picture must not change (strand direction from derivatives).
#   volume: a dense block of strands (depth 4 cm) lit from the front; prints brightness statistics (mean, high-pass std, 5th/99th percentile)
#           for strand_variation 0 / 0.8 and occlusion_strength 0 / 1 (COLOR.a = 1 at the front of the block, 0 at the back).
#   area:   the lobes under an AreaLight3D of 0.04 to 2 m (the small one calibrates the units): the rendered highlight against the same model
#           averaged over many points of the light (brute force), evaluated towards the light's center only, and with the lobes widened by
#           the light's angular size (what the shader does). "ratio_*" are rendered / prediction, 1 is perfect.
#   scatter: the volume block for hair colors from black to white, occlusion on and off and multiple_scattering 0 / 0.5 / 1; prints the mean
#           brightness of the block, the share of the unoccluded brightness that is kept ("kept" is 1 for white hair at multiple_scattering 1
#           and never above 1: the term cannot add energy) and, with --save, the pictures /tmp/hair_scatter_<gray>_<ms>.png.
#   facing: the block of the volume scene lit from the front, from the side and from behind (the ribbons face the camera), for diffuse_facing
#           0 / 0.5 / 1; prints the mean brightness and its share of the front-lit value: with 0 the strands get the same diffuse light from every
#           side, with 1 the light from behind the ribbon is cut off (only the highlights are left).
#   color:  StrandHairMaterial (the class, not the test shader) set from a script the way the old-man scene does it,
#           set("hair_color", gray): a gray hair must render gray. Prints "HAIR color ..." with the mean R, G, B and the largest
#           spread between channels (a hair colour that was never applied renders orange-brown, the class default).
#   thin:   a fan of strands far thinner than a pixel; prints mean brightness and the pixel-to-pixel noise for min_width_pixels 0 and 1.2.
# Options: --module (use the engine's StrandHairMaterial class)  --frames=N  --rough=F  --tilt=F

const SHADER := preload("res://strand_hair.gdshader")

func _frames(n: int) -> void:
	for i in n:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw

func _lin(img: Image, x: int, y: int, r := 2) -> Color:
	var c := Vector3()
	var n := 0
	for dy in range(-r, r + 1):
		for dx in range(-r, r + 1):
			var p := img.get_pixel(x + dx, y + dy).srgb_to_linear()
			c += Vector3(p.r, p.g, p.b)
			n += 1
	c /= n
	return Color(c.x, c.y, c.z)

func _material(args: PackedStringArray) -> ShaderMaterial:
	# --module: the engine's StrandHairMaterial instead of the copy of its shader in this folder
	var m: ShaderMaterial = ClassDB.instantiate("StrandHairMaterial") if "--module" in args else ShaderMaterial.new()
	if not "--module" in args:
		m.shader = SHADER
	m.set_shader_parameter("use_vertex_color", false)
	m.set_shader_parameter("root_darkening", 0.0)
	m.set_shader_parameter("primary_roughness", 0.3)
	m.set_shader_parameter("cuticle_tilt_degrees", 3.0)
	m.set_shader_parameter("hair_color", Color(0.45, 0.30, 0.18))
	m.set_shader_parameter("diffuse_strength", 0.0)   # the lobes only
	m.set_shader_parameter("scatter", 0.0)
	for a in args:
		if a.begins_with("--rough="):
			m.set_shader_parameter("primary_roughness", float(a.substr(8)))
		elif a.begins_with("--tilt="):
			m.set_shader_parameter("cuticle_tilt_degrees", float(a.substr(7)))
	return m

# Independent evaluation of the model (same formulas as the shader, written out in plain floats). T, L, V are unit vectors.
func _model(T: Vector3, L: Vector3, V: Vector3, hair: Color, rough: float, tilt_deg: float, sigma := 0.0) -> Vector3:
	var sin_i := clampf(L.dot(T), -1.0, 1.0)
	var sin_o := clampf(V.dot(T), -1.0, 1.0)
	var ti := asin(sin_i)
	var to := asin(sin_o)
	var th := 0.5 * (ti + to)
	var cos_d := cos(0.5 * (ti - to))
	var lp := L - T * sin_i
	var vp := V - T * sin_o
	var cos_phi := lp.dot(vp) / maxf(lp.length() * vp.length(), 1e-6)
	var chp := sqrt(maxf(0.5 + 0.5 * cos_phi, 0.0))
	var cos_i := sqrt(maxf(1.0 - sin_i * sin_i, 0.0))
	var beta := lerpf(0.035, 0.35, rough)
	var alpha := deg_to_rad(tilt_deg)
	var g := func(w: float, x: float) -> float: return exp(-0.5 * x * x / (w * w)) / (w * 2.5066283)
	var m_r: float = g.call(sqrt(beta * beta + sigma * sigma), th + 2.0 * alpha)
	var m_tt: float = g.call(sqrt(0.25 * beta * beta + sigma * sigma), th - alpha)
	var m_trt: float = g.call(sqrt(4.0 * beta * beta + sigma * sigma), th - 4.0 * alpha)
	var n_r := 0.25 * chp
	var n_tt := exp(-3.65 * cos_phi - 3.98)
	var n_trt := exp(17.0 * cos_phi - 16.78)
	var sch := func(f0: float, c: float) -> float:
		var m := 1.0 - clampf(c, 0.0, 1.0)
		return f0 + (1.0 - f0) * pow(m, 5.0)
	var f_r: float = sch.call(0.0465, cos_d * chp)
	var f_in: float = sch.call(0.0465, cos_d * 0.5)
	var e := 0.8 / maxf(cos_d, 0.2)
	var trans := Vector3(pow(maxf(hair.r, 0.002), e), pow(maxf(hair.g, 0.002), e), pow(maxf(hair.b, 0.002), e))
	var a_tt := trans * (1.0 - f_r) * (1.0 - f_r)
	var a_trt := trans * trans * (1.0 - f_r) * (1.0 - f_r) * f_in
	var inv_cos2 := 1.0 / maxf(cos_d * cos_d, 0.05)
	var spec := Vector3.ONE * (f_r * m_r * n_r * 4.0)
	spec += a_tt * m_tt * n_tt
	spec += a_trt * m_trt * n_trt
	return spec * inv_cos2 * cos_i

func _setup(args: PackedStringArray, rot_deg := 0.0) -> Dictionary:
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 0, 4)
	cam.fov = 20
	add_child(cam)
	var light := DirectionalLight3D.new()
	light.shadow_enabled = false
	add_child(light)
	var mi := MeshInstance3D.new()
	var q := QuadMesh.new()
	q.size = Vector2(2, 2)
	mi.mesh = q
	mi.material_override = _material(args)
	mi.rotation = Vector3(0, 0, deg_to_rad(rot_deg))
	add_child(mi)
	return {"cam": cam, "light": light, "mat": mi.material_override}

func _lobes(args: PackedStringArray, frames: int, rot_deg := 0.0) -> void:
	var s := _setup(args, rot_deg)
	var light: DirectionalLight3D = s["light"]
	var mat: ShaderMaterial = s["mat"]
	var rough := float(mat.get_shader_parameter("primary_roughness"))
	var tilt := float(mat.get_shader_parameter("cuticle_tilt_degrees"))
	var hair: Color = (mat.get_shader_parameter("hair_color") as Color)
	var best := -1.0
	var best_theta := 0.0
	var rot := Basis(Vector3(0, 0, 1), deg_to_rad(rot_deg))
	for theta in [-60, -40, -25, -15, -8, 0, 8, 15, 25, 40, 60]:
		# light direction towards the light: 40 degrees azimuth from the camera side, inclined by theta along the strand (screen up = -tangent)
		var L := rot * Vector3(sin(deg_to_rad(40.0)) * cos(deg_to_rad(theta)), sin(deg_to_rad(theta)), cos(deg_to_rad(40.0)) * cos(deg_to_rad(theta))).normalized()
		light.look_at_from_position(L * 5.0, Vector3.ZERO, Vector3.UP if absf(L.y) < 0.99 else Vector3.RIGHT)
		light.light_energy = 1.0
		await _frames(frames)
		var img := get_viewport().get_texture().get_image()
		var c := _lin(img, img.get_width() / 2, img.get_height() / 2)
		var T := rot * Vector3(0, -1, 0)   # QuadMesh V runs downwards: the strand points down on the screen
		var V := Vector3(0, 0, 1)
		var spec := _model(T, L, V, hair, rough, tilt)
		print("HAIR %s theta=%d rendered=(%.4f, %.4f, %.4f) model_spec=(%.4f, %.4f, %.4f) ratio=%.3f" % ["lobes" if rot_deg == 0.0 else "rotate", theta, c.r, c.g, c.b, spec.x, spec.y, spec.z, c.r / maxf(spec.x, 1e-6)])
		if c.r > best:
			best = c.r
			best_theta = theta
	print("HAIR lobes peak_at_theta=%d" % best_theta)
	get_tree().quit()

func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	var frames := 6
	var scene := "lobes"
	for a in args:
		if a.begins_with("--frames="):
			frames = int(a.substr(9))
		elif a.begins_with("--scene="):
			scene = a.substr(8)
	match scene:
		"lobes":
			await _lobes(args, frames)
		"rotate":
			await _lobes(args, frames, 40.0)
		"thin":
			await _thin(args, frames)
		"volume":
			await _volume(args, frames)
		"area":
			await _area(args, frames)
		"scatter":
			await _scatter(args, frames)
		"facing":
			await _facing(args, frames)
		"color":
			await _color(frames)

# Scene thin: strands far thinner than a pixel. One fan of ribbons (each 0.00028 m wide, 3 m from the camera), seen with and without
# min_width_pixels. The mean brightness must stay about the same (coverage), the noise between neighboring pixels must drop.
func _thin(args: PackedStringArray, frames: int) -> void:
	var results := []
	var widths := [0.0, 1.2]
	for a in args:
		if a.begins_with("--widths="):
			widths = Array(a.substr(9).split_floats(","))
	for min_px in widths:
		var root := Node3D.new()
		add_child(root)
		var env := Environment.new()
		env.background_mode = Environment.BG_COLOR
		env.background_color = Color(0, 0, 0)
		env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
		env.ambient_light_color = Color(1, 1, 1)
		env.ambient_light_energy = 1.0
		env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
		var we := WorldEnvironment.new()
		we.environment = env
		root.add_child(we)
		var cam := Camera3D.new()
		cam.position = Vector3(0, 0, 3)
		cam.fov = 17
		root.add_child(cam)
		var st := SurfaceTool.new()
		st.begin(Mesh.PRIMITIVE_TRIANGLES)
		var rng := RandomNumberGenerator.new()
		rng.seed = 7
		var n_strands := 600
		for a in args:
			if a.begins_with("--strands="):
				n_strands = int(a.substr(10))
		var wid := 0.00028
		for s in n_strands:
			var x0 := rng.randf_range(-0.12, 0.12)
			var z0 := rng.randf_range(-0.01, 0.01)
			var lean := rng.randf_range(-0.15, 0.15)
			var pts := 12
			for i in pts - 1:
				var verts := []
				for k in 2:
					var v := float(i + k) / (pts - 1)
					var c := Vector3(x0 + lean * v * 0.2, 0.12 - 0.24 * v, z0)
					verts.append([c - Vector3(wid * 0.5, 0, 0), c + Vector3(wid * 0.5, 0, 0), v])
				var q := [verts[0][0], verts[0][1], verts[1][1], verts[1][0]]
				var uvs := [Vector2(1, verts[0][2]), Vector2(-1, verts[0][2]), Vector2(-1, verts[1][2]), Vector2(1, verts[1][2])]   # +1 on the side in direction cross(tangent, normal) = -X here
				for tri in [[0, 1, 2], [0, 2, 3]]:
					for idx in tri:
						st.set_normal(Vector3(0, 0, 1))
						st.set_tangent(Plane(Vector3(0, -1, 0), 1.0))
						st.set_uv(Vector2(0.5, uvs[idx].y))
						st.set_uv2(Vector2(uvs[idx].x, 0))
						st.add_vertex(q[idx])
		var mi := MeshInstance3D.new()
		mi.mesh = st.commit()
		var m := _material(args)
		m.set_shader_parameter("min_width_pixels", min_px)
		m.set_shader_parameter("strand_width", wid)
		m.set_shader_parameter("tip_width_scale", 1.0)
		m.set_shader_parameter("diffuse_strength", 1.0)
		m.set_shader_parameter("scatter", 1.0)
		m.set_shader_parameter("hair_color", Color(1, 1, 1))
		mi.material_override = m
		root.add_child(mi)
		for a in args:
			if a.begins_with("--msaa="):
				get_viewport().msaa_3d = {"2": Viewport.MSAA_2X, "4": Viewport.MSAA_4X, "8": Viewport.MSAA_8X}[a.substr(7)]
		await _frames(frames)
		var img := get_viewport().get_texture().get_image()
		if "--save" in args:
			img.save_png("/tmp/hair_thin_%d.png" % int(min_px * 10))
		var total := 0.0
		for y in img.get_height():
			for x in img.get_width():
				total += img.get_pixel(x, y).srgb_to_linear().r
		var sum := 0.0
		var sq := 0.0
		var n := 0
		var cx := img.get_width() / 2
		var cy := img.get_height() / 2
		for y in range(cy - 60, cy + 60):
			for x in range(cx - 60, cx + 60):
				var a := img.get_pixel(x, y).srgb_to_linear().r
				var b := img.get_pixel(x + 1, y).srgb_to_linear().r
				sum += a
				sq += (a - b) * (a - b)
				n += 1
		print("HAIR thin min_width_pixels=%.1f mean=%.4f neighbour_rms_diff=%.4f image_sum=%.1f" % [min_px, sum / n, sqrt(sq / n), total])
		root.queue_free()
		await get_tree().process_frame
	get_tree().quit()

# The block of the volume scene: 4000 vertical strands in a block 8 cm wide, 8 cm high and 4 cm deep, front open (COLOR.a = 1), back buried (0).
func _block_mesh(n_strands: int, wid: float) -> ArrayMesh:
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	var rng := RandomNumberGenerator.new()
	rng.seed = 11
	for s in n_strands:
		var x0 := rng.randf_range(-0.04, 0.04)
		var z0 := rng.randf_range(-0.04, 0.0)
		var id := rng.randf()
		var occ := smoothstep(-0.04, 0.0, z0)   # front of the block open, back buried
		var pts := 8
		for i in pts - 1:
			var q := []
			var uvy := []
			for k in 2:
				var v := float(i + k) / (pts - 1)
				var c := Vector3(x0 + 0.004 * sin(id * 40.0 + v * 3.0), 0.04 - 0.08 * v, z0)
				q.append([c + Vector3(wid * 0.5, 0, 0), c - Vector3(wid * 0.5, 0, 0)])
				uvy.append(v)
			var corners := [q[0][0], q[0][1], q[1][1], q[1][0]]
			var side := [-1.0, 1.0, 1.0, -1.0]   # UV2.x = +1 on the side in direction cross(tangent, normal): tangent is -Y, normal +Z, so -X
			var vv := [uvy[0], uvy[0], uvy[1], uvy[1]]
			for tri in [[0, 1, 2], [0, 2, 3]]:
				for idx in tri:
					st.set_normal(Vector3(0, 0, 1))
					st.set_tangent(Plane(Vector3(0, -1, 0), 1.0))
					st.set_color(Color(1, 1, 1, occ))
					st.set_uv(Vector2(id, vv[idx]))
					st.set_uv2(Vector2(side[idx], 0))
					st.add_vertex(corners[idx])
	return st.commit()

# Scene volume: 4000 vertical strands in a block 8 cm wide, 8 cm high and 4 cm deep, lit by a key light and a little ambient light.
# Without occlusion all strands of a pixel have about the same brightness; the baked occlusion (COLOR.a) darkens the buried ones.
func _volume(args: PackedStringArray, frames: int) -> void:
	var combos := [[0.0, 0.0], [0.8, 0.0], [0.0, 1.0], [0.8, 1.0]]
	var n_strands := 4000
	for a in args:
		if a.begins_with("--strands="):
			n_strands = int(a.substr(10))
	for combo in combos:
		var root := Node3D.new()
		add_child(root)
		var env := Environment.new()
		env.background_mode = Environment.BG_COLOR
		env.background_color = Color(0, 0, 0)
		env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
		env.ambient_light_color = Color(1, 1, 1)
		env.ambient_light_energy = 0.15
		env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
		var we := WorldEnvironment.new()
		we.environment = env
		root.add_child(we)
		var cam := Camera3D.new()
		cam.position = Vector3(0, 0, 1.0)
		cam.fov = 14
		root.add_child(cam)
		var light := DirectionalLight3D.new()
		light.rotation_degrees = Vector3(-35, 25, 0)
		light.light_energy = 2.0
		root.add_child(light)
		var wid := 0.00028
		var mi := MeshInstance3D.new()
		mi.mesh = _block_mesh(n_strands, wid)
		var m := _material(args)
		m.set_shader_parameter("use_vertex_color", false)
		m.set_shader_parameter("min_width_pixels", 0.7)
		m.set_shader_parameter("strand_width", wid)
		m.set_shader_parameter("tip_width_scale", 1.0)
		m.set_shader_parameter("diffuse_strength", 0.8)
		m.set_shader_parameter("scatter", 0.5)
		m.set_shader_parameter("hair_color", Color(0.64, 0.64, 0.64))
		m.set_shader_parameter("strand_variation", combo[0])
		m.set_shader_parameter("occlusion_strength", combo[1])
		mi.material_override = m
		root.add_child(mi)
		await _frames(frames)
		var img := get_viewport().get_texture().get_image()
		if "--save" in args:
			img.save_png("/tmp/hair_volume_%d%d.png" % [int(combo[0] * 10), int(combo[1] * 10)])
		var cx := img.get_width() / 2
		var cy := img.get_height() / 2
		var vals := []
		var hf := 0.0
		var n := 0
		for y in range(cy - 100, cy + 100):
			for x in range(cx - 100, cx + 100):
				var l := img.get_pixel(x, y).srgb_to_linear().r
				vals.append(l)
				var b := 0.0
				for dy in range(-4, 5):
					for dx in range(-4, 5):
						b += img.get_pixel(x + dx, y + dy).srgb_to_linear().r
				b /= 81.0
				hf += (l - b) * (l - b)
				n += 1
		vals.sort()
		var mean := 0.0
		for v in vals:
			mean += v
		mean /= vals.size()
		print("HAIR volume variation=%.1f occlusion=%.1f mean=%.4f hf_std=%.4f p5=%.4f p50=%.4f p99=%.4f" % [combo[0], combo[1], mean, sqrt(hf / n), vals[int(vals.size() * 0.05)], vals[int(vals.size() * 0.5)], vals[int(vals.size() * 0.99)]])
		root.queue_free()
		await get_tree().process_frame
	get_tree().quit()

# Scene area: see the header. The ribbon is the one of the lobes scene, the light stands 1.5 m from it, 40 degrees to the side of the camera
# and inclined by theta along the strand, looking at the ribbon.
func _area(args: PackedStringArray, frames: int) -> void:
	var s := _setup(args)
	(s["light"] as DirectionalLight3D).visible = false
	var mat: ShaderMaterial = s["mat"]
	mat.set_shader_parameter("primary_roughness", 0.3)
	var rough := float(mat.get_shader_parameter("primary_roughness"))
	var tilt := float(mat.get_shader_parameter("cuticle_tilt_degrees"))
	var hair: Color = (mat.get_shader_parameter("hair_color") as Color)
	var T := Vector3(0, -1, 0)
	var V := Vector3(0, 0, 1)
	var dist := 1.5
	var sizes := [0.04, 0.5, 1.0, 2.0]
	for theta in [0, 15, 30]:
		var L0 := Vector3(sin(deg_to_rad(40.0)) * cos(deg_to_rad(theta)), sin(deg_to_rad(theta)), cos(deg_to_rad(40.0)) * cos(deg_to_rad(theta))).normalized()
		var k := 0.0
		for size in sizes:
			var light := AreaLight3D.new()
			light.area_size = Vector2(size, size)
			light.area_normalize_energy = false
			light.area_attenuation = 2.0
			light.area_range = 50.0
			var energy := 100.0 if size < 0.05 else 1.0   # the small light is a calibration source and needs more energy to rise above 8 bit noise
			light.light_energy = energy
			light.shadow_enabled = false
			add_child(light)
			light.look_at_from_position(L0 * dist, Vector3.ZERO, Vector3.UP if absf(L0.y) < 0.99 else Vector3.RIGHT)
			await _frames(frames)
			var img := get_viewport().get_texture().get_image()
			var rendered: float = _lin(img, img.get_width() / 2, img.get_height() / 2).r / energy
			# brute force: the model summed over 40 x 40 points of the light, weighted by their solid angle
			var b := light.global_transform.basis
			var fwd := -b.z
			var n := 40
			var sum_brute := 0.0
			var sum_wide := 0.0
			var omega := 0.0
			for i in n:
				for j in n:
					var p: Vector3 = light.global_position + b.x * ((i + 0.5) / n - 0.5) * size + b.y * ((j + 0.5) / n - 0.5) * size
					var w: Vector3 = -p
					var r2: float = w.length_squared()
					var wn: Vector3 = w.normalized()
					var d_omega: float = (size * size / (n * n)) * maxf(wn.dot(fwd), 0.0) / r2
					omega += d_omega
					sum_brute += _model(T, -wn, V, hair, rough, tilt).x * d_omega
			var centre_dir := (-light.global_position).normalized()
			var sigma := 0.25 * sqrt(omega / PI)
			var centre_pred := _model(T, -centre_dir, V, hair, rough, tilt).x * omega
			var wide_pred := _model(T, -centre_dir, V, hair, rough, tilt, sigma).x * omega
			if k == 0.0:
				k = rendered / sum_brute   # the small light calibrates units and the energy convention
			print("HAIR area theta=%d size=%.2f solid_angle=%.3f rendered=%.4f brute=%.4f center=%.4f widened=%.4f ratio_brute=%.3f ratio_centre=%.3f ratio_widened=%.3f" % [theta, size, omega, rendered, k * sum_brute, k * centre_pred, k * wide_pred, rendered / (k * sum_brute), rendered / (k * centre_pred), rendered / (k * wide_pred)])
			light.queue_free()
# Scene scatter: the block of the volume scene (front open, back buried) in hair colors from black to white. The unoccluded render is the
# reference; "kept" = occluded mean / unoccluded mean. With multiple_scattering 0 it is the same for every colour, with 1 it grows with the
# colour towards 1 and never exceeds it. Diffuse light only (the highlights are not what the term changes).
func _scatter(args: PackedStringArray, frames: int) -> void:
	var grays := [0.05, 0.2, 0.4, 0.62, 0.85, 1.0]
	var amounts := [0.0, 0.5, 1.0]
	var n_strands := 4000
	for a in args:
		if a.begins_with("--strands="):
			n_strands = int(a.substr(10))
		elif a.begins_with("--greys="):
			grays = Array(a.substr(8).split_floats(","))
	var mesh := _block_mesh(n_strands, 0.00028)
	var results := {}
	for g in grays:
		for variant in [[0.0, 0.0], [1.0, 0.0], [1.0, 0.5], [1.0, 1.0]]:   # [occlusion_strength, multiple_scattering]
			var root := Node3D.new()
			add_child(root)
			var env := Environment.new()
			env.background_mode = Environment.BG_COLOR
			env.background_color = Color(0, 0, 0)
			env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
			env.ambient_light_color = Color(1, 1, 1)
			env.ambient_light_energy = 0.15
			env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
			var we := WorldEnvironment.new()
			we.environment = env
			root.add_child(we)
			var cam := Camera3D.new()
			cam.position = Vector3(0, 0, 1.0)
			cam.fov = 14
			root.add_child(cam)
			var light := DirectionalLight3D.new()
			light.rotation_degrees = Vector3(-35, 25, 0)
			light.light_energy = 2.0
			root.add_child(light)
			var mi := MeshInstance3D.new()
			mi.mesh = mesh
			var m := _material(args)
			m.set_shader_parameter("use_vertex_color", false)
			m.set_shader_parameter("min_width_pixels", 0.7)
			m.set_shader_parameter("strand_width", 0.00028)
			m.set_shader_parameter("tip_width_scale", 1.0)
			m.set_shader_parameter("diffuse_strength", 1.0)
			m.set_shader_parameter("scatter", 0.5)
			m.set_shader_parameter("primary_strength", 0.0)
			m.set_shader_parameter("transmission_strength", 0.0)
			m.set_shader_parameter("secondary_strength", 0.0)
			m.set_shader_parameter("hair_color", Color(g, g, g))
			m.set_shader_parameter("occlusion_strength", variant[0])
			m.set_shader_parameter("occlusion_power", 1.5)
			m.set_shader_parameter("multiple_scattering", variant[1])
			mi.material_override = m
			root.add_child(mi)
			await _frames(frames)
			var img := get_viewport().get_texture().get_image()
			if "--save" in args:
				img.save_png("/tmp/hair_scatter_%d_%d_%d.png" % [int(g * 100), int(variant[0]), int(variant[1] * 10)])
			var cx := img.get_width() / 2
			var cy := img.get_height() / 2
			var mean := 0.0
			var n := 0
			for y in range(cy - 100, cy + 100):
				for x in range(cx - 100, cx + 100):
					mean += img.get_pixel(x, y).srgb_to_linear().r
					n += 1
			results[[g, variant[0], variant[1]]] = mean / n
			root.queue_free()
			await get_tree().process_frame
		var open: float = results[[g, 0.0, 0.0]]
		print("HAIR scatter gray=%.2f unoccluded=%.4f | kept: ms0=%.3f ms0.5=%.3f ms1=%.3f | mean: ms0=%.4f ms0.5=%.4f ms1=%.4f" % [g, open,
			results[[g, 1.0, 0.0]] / open, results[[g, 1.0, 0.5]] / open, results[[g, 1.0, 1.0]] / open,
			results[[g, 1.0, 0.0]], results[[g, 1.0, 0.5]], results[[g, 1.0, 1.0]]])
	get_tree().quit()

# Scene facing: the block of the volume scene (no occlusion, diffuse light only, gray hair) under a directional light from the front, the side
# and behind. The ribbons' normals point to the camera. diffuse_facing 0 gives the same brightness for all three (a free cylinder), 1 the
# behavior of a flat surface: front like before, side about half, behind nothing.
func _facing(args: PackedStringArray, frames: int) -> void:
	var n_strands := 4000
	for a in args:
		if a.begins_with("--strands="):
			n_strands = int(a.substr(10))
	var mesh := _block_mesh(n_strands, 0.00028)
	var lights := {"front": 25.0, "side": 90.0, "behind": 205.0}   # rotation about Y of a light that starts out shining away from the camera
	var results := {}
	for amount in [0.0, 0.5, 1.0]:
		for name in lights:
			var root := Node3D.new()
			add_child(root)
			var env := Environment.new()
			env.background_mode = Environment.BG_COLOR
			env.background_color = Color(0, 0, 0)
			env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
			var we := WorldEnvironment.new()
			we.environment = env
			root.add_child(we)
			var cam := Camera3D.new()
			cam.position = Vector3(0, 0, 1.0)
			cam.fov = 14
			root.add_child(cam)
			var light := DirectionalLight3D.new()
			light.rotation_degrees = Vector3(-35, lights[name], 0)
			light.light_energy = 2.0
			root.add_child(light)
			var mi := MeshInstance3D.new()
			mi.mesh = mesh
			var m := _material(args)
			m.set_shader_parameter("use_vertex_color", false)
			m.set_shader_parameter("min_width_pixels", 0.7)
			m.set_shader_parameter("strand_width", 0.00028)
			m.set_shader_parameter("tip_width_scale", 1.0)
			m.set_shader_parameter("diffuse_strength", 1.0)
			m.set_shader_parameter("scatter", 0.5)
			m.set_shader_parameter("primary_strength", 0.0)
			m.set_shader_parameter("transmission_strength", 0.0)
			m.set_shader_parameter("secondary_strength", 0.0)
			m.set_shader_parameter("hair_color", Color(0.62, 0.62, 0.62))
			m.set_shader_parameter("diffuse_facing", amount)
			mi.material_override = m
			root.add_child(mi)
			await _frames(frames)
			var img := get_viewport().get_texture().get_image()
			var cx := img.get_width() / 2
			var cy := img.get_height() / 2
			var mean := 0.0
			var n := 0
			for y in range(cy - 100, cy + 100):
				for x in range(cx - 100, cx + 100):
					mean += img.get_pixel(x, y).srgb_to_linear().r
					n += 1
			results[[amount, name]] = mean / n
			root.queue_free()
			await get_tree().process_frame
		var front: float = results[[amount, "front"]]
		print("HAIR facing diffuse_facing=%.1f mean: front=%.4f side=%.4f behind=%.4f | share of front: side=%.3f behind=%.3f" % [amount, front,
			results[[amount, "side"]], results[[amount, "behind"]], results[[amount, "side"]] / front, results[[amount, "behind"]] / front])
	get_tree().quit()

# Scene color: gray in, gray out. The material is the class, its settings are written with set(name, value) (no "shader_parameter/").
func _color(frames: int) -> void:
	var s := _setup([])
	var mi: MeshInstance3D = null
	for c in get_children():
		if c is MeshInstance3D:
			mi = c
	var mat = ClassDB.instantiate("StrandHairMaterial")
	mat.set("hair_color", Color(0.62, 0.62, 0.62))
	mat.set("use_vertex_color", false)
	mat.set("root_darkening", 0.0)
	mat.set("min_width_pixels", 0.0)
	mat.set("diffuse_strength", 1.0)
	mat.set("scatter", 1.0)
	mi.material_override = mat
	var applied: Color = mat.get("hair_color")
	var light: DirectionalLight3D = s["light"]
	light.look_at_from_position(Vector3(2, 2, 5), Vector3.ZERO)
	await _frames(frames)
	var img := get_viewport().get_texture().get_image()
	var c := _lin(img, img.get_width() / 2, img.get_height() / 2, 6)
	var spread := maxf(c.r, maxf(c.g, c.b)) - minf(c.r, minf(c.g, c.b))
	print("HAIR color hair_color_read_back=(%.3f, %.3f, %.3f) rendered=(%.4f, %.4f, %.4f) spread=%.4f gray=%s" % [applied.r, applied.g, applied.b, c.r, c.g, c.b, spread, str(spread < 0.02 * maxf(c.r, 1e-4))])
	get_tree().quit()
