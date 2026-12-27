class_name ZoomStrands
extends MultiMeshInstance3D
## Real geometry for the loose fibres that stand out of a ZoomSurface (fabric): thin tapered tubes along the edges of the
## top yarns, only around the point you are looking at.
##
## The shader can fray an edge and show single fibres, but a silhouette needs a mesh. This node places a few hundred
## fibres where the shader's own fray noise says there are some (the same hash, so shader and geometry agree on where
## the fuzzy parts are) and leaves the rest to the shader. It is off by default, only does anything while the pixel
## size is below [member max_pixel_size] (a fibre is thinner than a pixel before that), and never makes more than
## [member max_strands] fibres: the nearest ones to the focus win.
##
## Use: add it as a child of a ZoomSurface of kind FABRIC and set [member enabled]. Skin (hairs) is not done yet.

const P0 := 0.001      # yarn pitch of the fabric shader
const T0 := 0.002      # its band 0 cell
const WRAP := 524288   # ZOOM_WRAP of the shader
const MASK := 0xFFFFFFFF
const SALT_PRESENT := 51
const SALT_PRESENT_FINE := 53
const SALT_SITE := 81

## Switch the strands on. Off: no instances, no cost.
@export var enabled := false:
	set(value):
		enabled = value
		_dirty = true
## Most fibres drawn at once. The nearest to the focus are kept.
@export_range(0, 20000) var max_strands := 1500:
	set(value):
		max_strands = value
		_dirty = true
## Strands appear below this pixel size (meters per pixel), fully at 0.4 of it.
@export var max_pixel_size := 6.0e-6
## Share of the fray sites that get a fibre.
@export_range(0.0, 1.0) var density := 0.7:
	set(value):
		density = value
		_dirty = true
## Scales the length of the fibres (1 = 40 to 210 micrometers).
@export var length_scale := 1.0:
	set(value):
		length_scale = value
		_dirty = true
## Never build strands farther than this from the focus (meters).
@export var max_radius_m := 0.003

var _surface: ZoomSurface
var _material: ShaderMaterial
var _dirty := true
var _anchor_s := 0.0
var _anchor_t := 0.0
var _gen_radius := 0.0
var _count := 0
var _frame_pu := Vector3.RIGHT
var _frame_pv := Vector3.BACK
var _frame_n := Vector3.UP
var _frame_k := 1.0


func _ready() -> void:
	_surface = get_parent() as ZoomSurface
	multimesh = MultiMesh.new()
	multimesh.transform_format = MultiMesh.TRANSFORM_3D
	multimesh.use_custom_data = true
	multimesh.mesh = make_strand_mesh()
	_material = ShaderMaterial.new()
	_material.shader = load("res://addons/zoom_detail/shaders/zoom_strand.gdshader")
	material_override = _material
	cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	visible = false


## Number of fibres currently built.
func get_strand_count() -> int:
	return _count


func _process(_delta: float) -> void:
	if _surface == null:
		return
	if not enabled or _surface.kind != ZoomSurface.Kind.FABRIC or not _surface.has_focus:
		_clear()
		return
	var camera := get_viewport().get_camera_3d()
	if camera == null:
		return
	var height_px := float(get_viewport().get_visible_rect().size.y)
	var width_px := float(get_viewport().get_visible_rect().size.x)
	var f := 2.0 * _surface.focus_distance * tan(deg_to_rad(camera.fov * 0.5)) / height_px
	var fade := smoothstep(max_pixel_size, max_pixel_size * 0.4, f)
	if fade < 0.01:
		_clear()
		return
	var need := minf(0.8 * f * maxf(width_px, height_px), max_radius_m)
	var s := _surface.focus_uv_x * _surface.uv_scale_m
	var t := _surface.focus_uv_y * _surface.uv_scale_m
	var moved := Vector2(s - _anchor_s, t - _anchor_t).length()
	if _dirty or _count == 0 and _gen_radius == 0.0 or moved + need > _gen_radius or need < 0.35 * _gen_radius:
		_build(s, t, need * 1.5)
	visible = _count > 0
	_material.set_shader_parameter("fade", fade)
	_material.set_shader_parameter("pixel_m", f)


func _clear() -> void:
	visible = false
	if _count > 0 or _gen_radius != 0.0:
		multimesh.instance_count = 0
		_count = 0
		_gen_radius = 0.0
		_dirty = true


func _build(s: float, t: float, radius: float) -> void:
	_dirty = false
	_anchor_s = s
	_anchor_t = t
	_gen_radius = radius
	var mat := _surface.get_zoom_material()
	var settings := {
		"yarn_height": _param(mat, "yarn_height_m", 0.00011),
		"yarn_radius": _param(mat, "yarn_radius_m", 0.00018),
		"yarn_width": _param(mat, "yarn_width", 0.86),
		"weave": int(_param(mat, "weave", 1)),
		"density": density,
		"length_scale": length_scale,
	}
	var list := plan_fabric(s, t, radius, max_strands, settings)
	var warp_color: Color = _param(mat, "warp_color", Color(0.50, 0.11, 0.10))
	var weft_color: Color = _param(mat, "weft_color", Color(0.42, 0.09, 0.10))
	_material.set_shader_parameter("warp_color", warp_color)
	_material.set_shader_parameter("weft_color", weft_color)
	# Frame of the surface at the focus (object space); strands are laid out relative to this point.
	_frame_pu = _surface.focus_pu.normalized()
	_frame_pv = _surface.focus_pv.normalized()
	_frame_n = _surface.focus_normal
	_frame_k = _surface.focus_pu.length() / _surface.uv_scale_m
	transform = Transform3D(Basis.IDENTITY, _surface.focus_point)
	multimesh.instance_count = 0
	multimesh.instance_count = list.size()
	var r := radius * _frame_k * 1.2 + 0.0005
	multimesh.custom_aabb = AABB(Vector3(-r, -r, -r), Vector3(r, r, r) * 2.0)
	for i in list.size():
		var d: Dictionary = list[i]
		var ds: float = d["s"] - s
		var dt: float = d["t"] - t
		var dir: Vector2 = d["dir"]
		var along := (_frame_pu * dir.x + _frame_pv * dir.y).normalized()
		var length: float = d["length"] * _frame_k
		var x_axis := along * length
		var y_axis := _frame_n * length
		var z_axis := along.cross(_frame_n) * length
		var origin := (_frame_pu * ds + _frame_pv * dt) * _frame_k + _frame_n * (float(d["height"]) * _frame_k)
		multimesh.set_instance_transform(i, Transform3D(Basis(x_axis, y_axis, z_axis), origin))
		multimesh.set_instance_custom_data(i, Color(d["up"], d["side"], float(d["radius"]) / float(d["length"]), d["shade"]))
	_count = list.size()


func _param(mat: ShaderMaterial, name: String, default: Variant) -> Variant:
	var v: Variant = mat.get_shader_parameter(name)
	return default if v == null else v


# --- placement ------------------------------------------------------------------------------------------------

## The hash of the shader (zoom_hash), on 32-bit unsigned numbers.
static func hash32(x: int, y: int, salt: int) -> int:
	var h: int = ((x & MASK) * 0x9E3779B1 + (y & MASK) * 0x85EBCA77 + (salt & MASK) * 0xC2B2AE3D + 0x27D4EB2F) & MASK
	h ^= h >> 15
	h = (h * 0x2C1B3C6D) & MASK
	h ^= h >> 12
	h = (h * 0x297A2D39) & MASK
	h ^= h >> 15
	return h


## zoom_rand of the shader: a number in 0..1 for the cell (x, y).
static func rand_cell(x: int, y: int, salt: int) -> float:
	return float(hash32(posmod(x, WRAP), posmod(y, WRAP), salt) >> 8) * (1.0 / 16777216.0)


## How strongly the fabric shader frays this spot of a yarn edge (0..1). [param along] is the position along the yarn in
## meters, [param yarn] the index of the yarn, [param side] 0 or 1 (which edge), [param warp] true for yarns along t.
static func fray_presence(along: float, yarn: int, side: int, warp: bool) -> float:
	var q := along / (T0 / 16.0)
	var c8 := floori(q)
	var l := q - c8
	var key_y := posmod(yarn, 4096) * 2 + side + (0 if warp else 8192)
	var c8m := posmod(c8, 262144)
	var w := l * l * l * (l * (l * 6.0 - 15.0) + 10.0)
	var n1 := lerpf(rand_cell(c8m, key_y, SALT_PRESENT), rand_cell(c8m + 1, key_y, SALT_PRESENT), w)
	var q2 := l * 4.0
	var f2 := floorf(q2)
	var l2 := q2 - f2
	var w2 := l2 * l2 * l2 * (l2 * (l2 * 6.0 - 15.0) + 10.0)
	var c2 := c8m * 4 + int(f2)
	var n2 := lerpf(rand_cell(c2, key_y, SALT_PRESENT_FINE), rand_cell(c2 + 1, key_y, SALT_PRESENT_FINE), w2)
	return smoothstep(0.38, 0.62, 0.65 * n1 + 0.35 * n2)


## Height of the fabric surface at (s, t) meters, whether a warp yarn (along t) is on top there (1 or 0), and by how much
## the top yarn is above the other (meters; small near a crossing, where the yarn dives). The same weave as
## the shader (without its edge wander).
static func weave_height(s: float, t: float, settings: Dictionary) -> Vector3:
	var a: float = settings["yarn_height"]
	var r: float = settings["yarn_radius"]
	var hwid: float = 0.5 * float(settings["yarn_width"])
	var ps := s / P0
	var pt := t / P0
	var yx := floorf(ps)
	var yy := floorf(pt)
	var ux := ps - yx
	var uy := pt - yy
	var period := 2.0 if int(settings["weave"]) == 0 else 4.0
	var m := fposmod(yx - yy, period)
	var cw := (period * 0.5 - 1.0) * 0.5 - 0.5
	var kw := TAU / period
	var xw := kw * ((m - uy) - cw) + 0.5 * PI
	var xf := kw * ((m + ux) - 0.25 * period) + 0.5 * PI
	var sw := tanh(1.6 * sin(xw))
	var sf := tanh(1.6 * sin(xf))
	var ttx := (ux - 0.5) / hwid
	var tty := (uy - 0.5) / hwid
	var base := sqrt(0.02)
	var px := sqrt(maxf(1.0 - ttx * ttx, 0.0) + 0.02) - base
	var py := sqrt(maxf(1.0 - tty * tty, 0.0) + 0.02) - base
	var dive_w := 0.35 + 0.65 * smoothstep(-0.8, 0.8, sw)
	var dive_f := 0.35 + 0.65 * smoothstep(-0.8, 0.8, -sf)
	var hw := r * px * dive_w + a * sw
	var hf := r * py * dive_f - a * sf
	return Vector3(maxf(hw, hf), 1.0 if hw > hf else 0.0, absf(hw - hf))


## The fibres around (s, t) meters (surface position, 64-bit), as dictionaries: s, t (root), height (above the surface
## plane), dir (unit vector in the s,t plane), length, radius, up, side (bend), shade (0 warp / 1 weft + tint 0..0.99).
## At most [param max_count], nearest first. The result depends only on the position, never on earlier calls.
static func plan_fabric(cs: float, ct: float, radius: float, max_count: int, settings: Dictionary) -> Array:
	var out: Array = []
	var spacing := 15.0e-6
	var hwid_m: float = 0.5 * float(settings["yarn_width"]) * P0
	var density: float = settings["density"]
	var length_scale: float = settings["length_scale"]
	var r_yarn: float = settings["yarn_radius"]
	for warp: bool in [true, false]:
		var center_across := cs if warp else ct
		var center_along := ct if warp else cs
		var first := floori((center_across - radius) / P0) - 1
		var last := floori((center_across + radius) / P0) + 1
		var j0 := floori((center_along - radius) / spacing)
		var j1 := floori((center_along + radius) / spacing)
		for yarn: int in range(first, last + 1):
			var c_across := (yarn + 0.5) * P0
			for side: int in [0, 1]:
				var sgn := -1.0 if side == 0 else 1.0
				var key := yarn * 4 + side * 2 + (0 if warp else 1)
				for j: int in range(j0, j1 + 1):
					var r1 := rand_cell(key, j, SALT_SITE)
					var r2 := rand_cell(key, j, SALT_SITE + 1)
					var along_pos := (j + r2) * spacing
					var across_pos := c_across + sgn * hwid_m * (0.93 + 0.07 * rand_cell(key, j, SALT_SITE + 2))
					var s_pos := across_pos if warp else along_pos
					var t_pos := along_pos if warp else across_pos
					var d2 := (s_pos - cs) * (s_pos - cs) + (t_pos - ct) * (t_pos - ct)
					if d2 > radius * radius:
						continue
					var press := fray_presence(along_pos, yarn, side, warp)
					if r1 >= density * press:
						continue
					var wh := weave_height(s_pos, t_pos, settings)
					if (wh.y > 0.5) != warp:
						continue # the other yarn is on top here: this edge is under it
					if wh.z < 1.0e-4:
						continue # right at a crossing, where the yarn dives: no fibres stand out there
					var r3 := rand_cell(key, j, SALT_SITE + 3)
					var r4 := rand_cell(key, j, SALT_SITE + 4)
					var r5 := rand_cell(key, j, SALT_SITE + 5)
					var r6 := rand_cell(key, j, SALT_SITE + 6)
					var r7 := rand_cell(key, j, SALT_SITE + 7)
					var ang := (r3 - 0.5) * 1.8
					var dir_out := Vector2(sgn, 0.0) if warp else Vector2(0.0, sgn)
					var dir_along := Vector2(0.0, 1.0) if warp else Vector2(1.0, 0.0)
					var dir := (dir_out * cos(ang) + dir_along * sin(ang)).normalized()
					out.append({
						"s": s_pos, "t": t_pos,
						"height": wh.x + 0.2 * r_yarn * press * 0.6,
						"dir": dir,
						"length": (40.0e-6 + 170.0e-6 * r4 * r4) * length_scale,
						"radius": 1.2e-6 + 1.2e-6 * r5,
						"up": -0.2 + 1.0 * r6 * r6,
						"side": (r7 - 0.5) * 2.0,
						"shade": (0.0 if warp else 1.0) + 0.99 * rand_cell(key, j, SALT_SITE + 8),
						"d2": d2,
					})
	out.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a["d2"] < b["d2"])
	if max_count >= 0 and out.size() > max_count:
		out.resize(max_count)
	return out


## One fibre in unit form: x runs along the strand from 0 to 1, y and z are the unit circle (the shader makes the tube).
static func make_strand_mesh(segments := 7, sides := 5) -> ArrayMesh:
	var verts := PackedVector3Array()
	var indices := PackedInt32Array()
	for i in segments + 1:
		var t := float(i) / segments
		for k in sides:
			var a := TAU * k / sides
			verts.append(Vector3(t, cos(a), sin(a)))
	for i in segments:
		for k in sides:
			var a0 := i * sides + k
			var a1 := i * sides + (k + 1) % sides
			var b0 := (i + 1) * sides + k
			var b1 := (i + 1) * sides + (k + 1) % sides
			indices.append_array([a0, a1, b0, a1, b1, b0])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = verts
	arrays[Mesh.ARRAY_INDEX] = indices
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return mesh
