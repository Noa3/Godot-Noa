extends Node3D
## Draws every worm: body segments in one MultiMesh, plus a head, a rider and a
## name tag per worm.

const Models = preload("res://models.gd")
const Worm = preload("res://worm.gd")
const Fx = preload("res://fx.gd")

const MAX_INST := 1800
const FLOATS := 20
const DRAW_DISTANCE := 330.0

var mm: MultiMesh
var mmi: MultiMeshInstance3D
var buf := PackedFloat32Array()
var head_mesh: ArrayMesh
var head_shader: Shader
var views := {}
var show_names := true
var bursts: Array[GPUParticles3D] = []
var burst_i := 0
var wind: GPUParticles3D
var cloak_mesh: ArrayMesh
var cloak_shader: Shader
var rope_mat: StandardMaterial3D
var detail := 2   # 0 low, 1 medium, 2 high

const ROPE_N := 8
const ROPE_RANGE := 110.0
const NAME_RANGE := 190.0


var seg_meshes: Array = []


static func _sphere(radial: int, rings: int) -> SphereMesh:
	var s := SphereMesh.new()
	s.radius = 1.0
	s.height = 2.0
	s.radial_segments = radial
	s.rings = rings
	return s


func setup() -> void:
	buf.resize(MAX_INST * FLOATS)
	seg_meshes = [_sphere(12, 6), _sphere(14, 7), _sphere(20, 10)]
	var seg: Mesh = seg_meshes[1]
	mm = MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.use_colors = true
	mm.use_custom_data = true
	mm.mesh = seg
	mm.instance_count = MAX_INST
	mm.visible_instance_count = 0
	mmi = MultiMeshInstance3D.new()
	mmi.multimesh = mm
	var mat := ShaderMaterial.new()
	mat.shader = load("res://shaders/worm_body.gdshader")
	mmi.material_override = mat
	mmi.custom_aabb = AABB(Vector3(-800, -60, -800), Vector3(1600, 300, 1600))
	add_child(mmi)
	head_mesh = Models.build_head()
	head_shader = load("res://shaders/worm_head.gdshader")
	cloak_mesh = Models.build_cloak()
	cloak_shader = load("res://shaders/cloak.gdshader")
	rope_mat = StandardMaterial3D.new()
	rope_mat.albedo_color = Color(0.62, 0.44, 0.24)
	rope_mat.roughness = 0.9
	rope_mat.cull_mode = BaseMaterial3D.CULL_DISABLED
	for i in 6:
		var b := Fx.make_burst()
		add_child(b)
		bursts.append(b)
	wind = Fx.make_wind(380)
	add_child(wind)


func burst(at: Vector3, strength: float) -> void:
	var b: GPUParticles3D = bursts[burst_i]
	burst_i = (burst_i + 1) % bursts.size()
	b.global_position = at
	b.amount_ratio = clampf(strength, 0.3, 1.0)
	b.emitting = false
	b.restart()
	b.emitting = true


func set_detail(d: int) -> void:
	detail = d
	wind.amount_ratio = [0.35, 0.65, 1.0][d]
	mm.mesh = seg_meshes[clampi(d, 0, 2)]


func _make_view(w: Worm) -> Dictionary:
	var root := Node3D.new()
	add_child(root)
	var head := MeshInstance3D.new()
	head.mesh = head_mesh
	var hm := ShaderMaterial.new()
	hm.shader = head_shader
	hm.set_shader_parameter("tint", Vector3(w.color.r, w.color.g, w.color.b))
	head.material_override = hm
	root.add_child(head)
	var rider := MeshInstance3D.new()
	rider.mesh = Models.build_rider(w.accent)
	var rm := StandardMaterial3D.new()
	rm.vertex_color_use_as_albedo = true
	rm.roughness = 0.85
	rider.material_override = rm
	root.add_child(rider)
	var cloak := MeshInstance3D.new()
	cloak.mesh = cloak_mesh
	var cm := ShaderMaterial.new()
	cm.shader = cloak_shader
	cm.set_shader_parameter("cloth", Vector3(w.accent.r, w.accent.g, w.accent.b))
	cm.set_shader_parameter("seed", float(w.id) * 1.7)
	cloak.material_override = cm
	cloak.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	root.add_child(cloak)
	var rope_mi := MeshInstance3D.new()
	rope_mi.mesh = ImmediateMesh.new()
	rope_mi.material_override = rope_mat
	rope_mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	rope_mi.custom_aabb = AABB(Vector3(-900, -100, -900), Vector3(1800, 400, 1800))
	add_child(rope_mi)
	var ropes := []
	for r in 2:
		var pts := PackedVector3Array()
		pts.resize(ROPE_N)
		var prv := PackedVector3Array()
		prv.resize(ROPE_N)
		ropes.append({"p": pts, "q": prv, "init": true})
	var dust := Fx.make_dust(56 if w.is_player else 26)
	add_child(dust)
	var wake := Fx.make_wake(90 if w.is_player else 30)
	add_child(wake)
	var label := Label3D.new()
	label.text = w.wname
	label.billboard = BaseMaterial3D.BILLBOARD_ENABLED
	label.fixed_size = true
	label.pixel_size = 0.0011
	label.font_size = 36
	label.outline_size = 10
	label.outline_modulate = Color(0.1, 0.07, 0.05, 0.9)
	label.modulate = Color(1.0, 0.9, 0.7)
	label.no_depth_test = true
	label.render_priority = 5
	label.visible = false
	add_child(label)
	return {"root": root, "head": head, "rider": rider, "label": label, "name": w.wname, "dust": dust, "wake": wake,
		"cloak": cloak, "cloak_mat": cm, "rope_mi": rope_mi, "ropes": ropes}


func forget(w: Worm) -> void:
	if views.has(w.id):
		var v: Dictionary = views[w.id]
		v.root.queue_free()
		v.label.queue_free()
		v.dust.queue_free()
		v.wake.queue_free()
		v.rope_mi.queue_free()
		views.erase(w.id)


func update(worms: Array, cam: Camera3D, time: float, dt: float) -> void:
	var cam_pos := cam.global_position
	wind.global_position = Vector3(cam_pos.x, cam_pos.y - 3.0, cam_pos.z)
	var idx := 0
	var tag_boxes: Array[Vector2] = []
	dt = minf(dt, 0.04)
	for w: Worm in worms:
		var v: Dictionary
		if views.has(w.id):
			v = views[w.id]
		else:
			v = _make_view(w)
			views[w.id] = v
		var visible_w: bool = w.alive and Vector2(w.pos.x - cam_pos.x, w.pos.z - cam_pos.z).length() < DRAW_DISTANCE
		v.root.visible = visible_w
		var label: Label3D = v.label
		var dust: GPUParticles3D = v.dust
		var wake: GPUParticles3D = v.wake
		var rope_mi: MeshInstance3D = v.rope_mi
		if not visible_w or w.seg_n < 2:
			label.visible = false
			dust.emitting = false
			wake.emitting = false
			rope_mi.visible = false
			continue
		if v.name != w.wname:
			v.name = w.wname
			label.text = w.wname
		# body
		var n: int = mini(w.seg_n, MAX_INST - idx)
		var col: Color = w.color
		for k in range(n - 1, 0, -1):
			var p: Vector3 = w.seg_pos[k]
			var rad: float = w.seg_rad[k]
			var f: Vector3 = w.seg_fwd[k]
			var right := f.cross(Vector3.UP).normalized()
			var up := right.cross(f)
			var rx := rad
			var ry := rad * 0.96
			var rz := rad * 0.95 + w.spacing() * 0.35
			var o := idx * FLOATS
			buf[o] = right.x * rx
			buf[o + 1] = up.x * ry
			buf[o + 2] = -f.x * rz
			buf[o + 3] = p.x
			buf[o + 4] = right.y * rx
			buf[o + 5] = up.y * ry
			buf[o + 6] = -f.y * rz
			buf[o + 7] = p.y
			buf[o + 8] = right.z * rx
			buf[o + 9] = up.z * ry
			buf[o + 10] = -f.z * rz
			buf[o + 11] = p.z
			var t := float(k) / float(n)
			var shade := 1.0 - 0.18 * t
			buf[o + 12] = col.r * shade
			buf[o + 13] = col.g * shade
			buf[o + 14] = col.b * shade
			buf[o + 15] = 1.0
			buf[o + 16] = float(k)
			buf[o + 17] = float(w.id)
			buf[o + 18] = 0.0
			buf[o + 19] = 0.0
			idx += 1
		# head
		var hp: Vector3 = w.seg_pos[0]
		var hf: Vector3 = w.seg_fwd[0]
		var hs: float = w.seg_rad[0] * 1.15
		var hr := hf.cross(Vector3.UP).normalized()
		var hu := hr.cross(hf)
		var head: MeshInstance3D = v.head
		head.global_transform = Transform3D(Basis(hr * hs, hu * hs, -hf * hs), hp + hf * hs * 0.35)
		# sand spray
		var intensity := clampf((w.speed - 9.0) / 12.0, 0.0, 1.0) * (1.0 - w.dive_amt * 0.4)
		if w.is_diving():
			intensity = 1.0
		if w.airborne:
			intensity *= 0.15
		dust.emitting = intensity > 0.05 and (detail > 0 or w.is_player)
		dust.amount_ratio = clampf(intensity, 0.05, 1.0)
		dust.global_transform = Transform3D(Basis(hr, hu, -hf), hp - hf * hs * 0.2 + Vector3(0, -hs * 0.2, 0))
		# dust wake along the body
		var wk: int = clampi(int(float(w.seg_n) * 0.3), 1, w.seg_n - 1)
		var wf: Vector3 = w.seg_fwd[wk]
		var wr := wf.cross(Vector3.UP).normalized()
		var wu := wr.cross(wf)
		wake.global_transform = Transform3D(Basis(wr, wu, -wf), w.seg_pos[wk] - wu * w.seg_rad[wk] * 0.5)
		wake.emitting = (not w.airborne) and w.speed > 7.0 and (detail > 0 or w.is_player) and not w.is_hidden_underground()
		wake.amount_ratio = clampf((w.speed - 6.0) / 24.0, 0.2, 1.0)
		# rider
		var rk: int = mini(3, w.seg_n - 1)
		var rp: Vector3 = w.seg_pos[rk]
		var rf: Vector3 = w.seg_fwd[rk]
		var rr := rf.cross(Vector3.UP).normalized()
		var ru := rr.cross(rf)
		var rs := clampf(w.seg_rad[rk] / 1.9, 0.9, 1.8) * 1.6
		var lean := -w.tilt * 0.28
		var rb := Basis(rr, ru, -rf)
		rb = rb * Basis(Vector3(0, 0, 1), lean)
		# lean into the speed, back when rising, forward when falling
		var pitch := -clampf((w.speed - 14.0) / 20.0, 0.0, 1.0) * 0.3
		if w.airborne:
			pitch += clampf(w.vy * 0.022, -0.35, 0.35)
		rb = rb * Basis(Vector3(1, 0, 0), pitch)
		rb = rb.scaled_local(Vector3(rs, rs, rs))
		var rider: MeshInstance3D = v.rider
		var rxf := Transform3D(rb, rp + ru * (w.seg_rad[rk] * 0.92 + sin(time * 5.0 + float(w.id)) * 0.03 * rs))
		rider.global_transform = rxf
		var cloak: MeshInstance3D = v.cloak
		cloak.global_transform = rxf
		var wind_k := clampf((w.speed - 5.0) / 22.0, 0.0, 1.4)
		(v.cloak_mat as ShaderMaterial).set_shader_parameter("wind", wind_k)
		# reins: two simulated ropes from the rider's hands to the worm's skin
		var dcam := Vector2(w.pos.x - cam_pos.x, w.pos.z - cam_pos.z).length()
		rope_mi.visible = dcam < ROPE_RANGE
		if rope_mi.visible:
			_update_ropes(v, w, rxf, rs, dt)
		# name tag: only for worms in range, and never two on top of each other
		var show: bool = show_names and not w.is_player and dcam < NAME_RANGE
		if show:
			var tp: Vector3 = hp + Vector3(0, hs * 2.2 + 3.0, 0)
			if cam.is_position_behind(tp):
				show = false
			else:
				var sp := cam.unproject_position(tp)
				for q in tag_boxes:
					if absf(q.x - sp.x) < 110.0 and absf(q.y - sp.y) < 26.0:
						show = false
						break
				if show:
					tag_boxes.append(sp)
					label.global_position = tp
					label.modulate = Color(1.0, 0.9, 0.7, clampf(1.6 - dcam / 120.0, 0.35, 1.0))
		label.visible = show
	mm.visible_instance_count = idx
	mm.buffer = buf


func _update_ropes(v: Dictionary, w: Worm, rxf: Transform3D, rs: float, dt: float) -> void:
	var k: int = mini(1, w.seg_n - 1)
	var base: Vector3 = w.seg_pos[k]
	var f: Vector3 = w.seg_fwd[k]
	var right := f.cross(Vector3.UP).normalized()
	var up := right.cross(f)
	var rad: float = w.seg_rad[k]
	var mi: MeshInstance3D = v.rope_mi
	var im: ImmediateMesh = mi.mesh
	im.clear_surfaces()
	var half := 0.03 * rs
	var sides := [-1.0, 1.0]
	var strips: Array = []
	for r in 2:
		var side: float = sides[r]
		var hand: Vector3 = rxf * Vector3(side * 0.58, 1.12, -0.92)
		var anchor: Vector3 = base + right * side * rad * 0.8 + up * rad * 0.5
		var rope: Dictionary = v.ropes[r]
		var pts: PackedVector3Array = rope.p
		var prv: PackedVector3Array = rope.q
		var seglen: float = (hand.distance_to(anchor) * 1.1 + 0.4) / float(ROPE_N - 1)
		if rope.init:
			for i in ROPE_N:
				pts[i] = hand.lerp(anchor, float(i) / float(ROPE_N - 1))
				prv[i] = pts[i]
			rope.init = false
		pts[0] = hand
		pts[ROPE_N - 1] = anchor
		for i in range(1, ROPE_N - 1):
			var vel := (pts[i] - prv[i]) * 0.965
			prv[i] = pts[i]
			pts[i] = pts[i] + vel + Vector3(0, -18.0, 0) * dt * dt
		for it in 4:
			pts[0] = hand
			pts[ROPE_N - 1] = anchor
			for i in ROPE_N - 1:
				var d := pts[i + 1] - pts[i]
				var l := d.length()
				if l < 0.0001:
					continue
				var diff := (l - seglen) / l
				var wa := 0.0 if i == 0 else 1.0
				var wb := 0.0 if i + 1 == ROPE_N - 1 else 1.0
				var tot := wa + wb
				if tot == 0.0:
					continue
				pts[i] += d * diff * (wa / tot)
				pts[i + 1] -= d * diff * (wb / tot)
		strips.append(pts)
	for pts: PackedVector3Array in strips:
		for pass_i in 2:
			im.surface_begin(Mesh.PRIMITIVE_TRIANGLE_STRIP)
			for i in ROPE_N:
				var t: Vector3
				if i == 0:
					t = pts[1] - pts[0]
				elif i == ROPE_N - 1:
					t = pts[i] - pts[i - 1]
				else:
					t = pts[i + 1] - pts[i - 1]
				t = t.normalized()
				var p1 := t.cross(Vector3.UP)
				if p1.length() < 0.05:
					p1 = t.cross(Vector3.RIGHT)
				p1 = p1.normalized()
				var p2 := t.cross(p1).normalized()
				var off: Vector3 = (p1 if pass_i == 0 else p2) * half
				im.surface_add_vertex(pts[i] - off)
				im.surface_add_vertex(pts[i] + off)
			im.surface_end()
