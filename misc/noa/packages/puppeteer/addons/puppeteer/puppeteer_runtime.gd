class_name PuppeteerRuntime
extends PuppeteerBackend
## Puppeteer's own figure player. Reads the document of a [PuppeteerFigureData] (see FORMAT.md), evaluates the
## key shapes of the parameters, moves the parts, bends the warp deformers, runs motions, expressions and the
## spring physics, and draws the meshes with one canvas item per mesh (and one clip group per set of masks).
##
## Everything runs in script plus [PackedMath] (native code) for the per-vertex work; nothing here needs the Live2D SDK.

const _BLEND_MODES := ["normal", "add", "multiply"]
const _NODE_PART := 0
const _NODE_WARP := 1
const _NODE_MESH := 2

## PackedMath.vec2_warp does the lattice bend in native code. Older builds fall back to [method warp_points].
static var _native_warp := ClassDB.class_has_method("PackedMath", "vec2_warp")

var _host: Node2D
var _error := ""
var _data: PuppeteerFigureData
var _doc: Dictionary

# Parameters
var _params: Array = [] # of PuppeteerParameter
var _param_index := {}
var _base := PackedFloat32Array() # what scripts / the Inspector / AnimationPlayer set
var _final := PackedFloat32Array() # after motion, expression and physics
var _last := PackedFloat32Array() # the value the geometry was last evaluated with
var _standard := {}

# Nodes (parts, warps, meshes), in document order. Dictionaries, so the script stays readable.
var _nodes: Array = []
var _node_index := {}
var _bindings: Array = []
var _binding_of_doc: Array = [] # document binding index -> index in _bindings (-1 = skipped)
var _meshes: Array = [] # indices of mesh nodes in _nodes
var _draw_items: Array = [] # RIDs we created
var _groups: Array = [] # mask groups
var _batches: Array = [] # runs of unmasked meshes with the same picture and blend mode, drawn with one command
var _textures: Array = [] # Texture2D
var _materials := {} # blend mode -> CanvasItemMaterial
var _order_dirty := true
var _rect := Rect2()
var _rect_dirty := true

# Motion, expressions, physics
var _motions := {}
var _motion_id := ""
var _motion_time := 0.0
var _motion_loop := false
var _motion_playing := false
var _motion_weight := 0.0
var _expressions := {}
var _expr_weight := {} # id -> current weight
var _expr_target := ""
var _physics: Array = []
var _chains: Array = [] # of {"chain": PuppeteerChain, "inputs": [...], "outputs": [...], "reach", "tilt"}
var _physics_enabled := true
var _bend_touched := {} # curve nodes (index) that a chain moved this frame
var _hit_areas: Array = []
var _eval_usec := 0
var _draw_usec := 0



func get_backend_name() -> String:
	return "Puppeteer"


func get_error_text() -> String:
	return _error


# ---------------------------------------------------------------------------------------------------------------
# Setup

func setup(host: Node2D, data: Resource) -> Error:
	teardown()
	_host = host
	_data = data as PuppeteerFigureData
	if _data == null:
		_error = "No figure data."
		return ERR_INVALID_DATA
	var problems := PuppeteerFigureData.validate(_data.document)
	if not problems.is_empty():
		_error = problems[0]
		return ERR_INVALID_DATA
	_doc = _data.document
	_textures = _data.textures.duplicate()
	_load_parameters()
	_load_nodes()
	_load_bindings()
	_load_motions()
	_load_expressions()
	_load_physics()
	_load_chains()
	_load_hit_areas()
	_standard = (_doc.get("standard", {}) as Dictionary).duplicate()
	_create_draw_items()
	_mark_all_dirty()
	advance(0.0)
	return OK


func teardown() -> void:
	for rid in _draw_items:
		if (rid as RID).is_valid():
			RenderingServer.free_rid(rid)
	for b: Dictionary in _batches:
		if (b["item"] as RID).is_valid():
			RenderingServer.free_rid(b["item"])
	_batches.clear()
	_draw_items.clear()
	_groups.clear()
	_nodes.clear()
	_meshes.clear()
	_bindings.clear()
	_binding_of_doc.clear()
	_params.clear()
	_param_index.clear()
	_materials.clear()
	_physics.clear()
	_chains.clear()
	_bend_touched.clear()
	_host = null


func _load_parameters() -> void:
	for p: Dictionary in _doc.get("parameters", []):
		var param := PuppeteerParameter.new(
				String(p["id"]), float(p.get("min", 0.0)), float(p.get("max", 1.0)), float(p.get("default", 0.0)),
				String(p.get("group", "")), String(p.get("name", "")))
		param.repeat = bool(p.get("repeat", false))
		_param_index[param.id] = _params.size()
		_params.append(param)
	_base.resize(_params.size())
	_final.resize(_params.size())
	_last.resize(_params.size())
	for i in _params.size():
		_base[i] = (_params[i] as PuppeteerParameter).default_value
		_final[i] = _base[i]
		_last[i] = NAN # forces the first evaluation


func _load_nodes() -> void:
	for d: Dictionary in _doc.get("nodes", []):
		var n := {"id": String(d["id"]), "name": String(d.get("name", "")), "parent": -1, "dirty": true, "children": []}
		match String(d["type"]):
			"part":
				n["type"] = _NODE_PART
				n["origin"] = _vec2(d.get("origin", [0, 0]))
				n["rest_translate"] = _vec2(d.get("translate", [0, 0]))
				n["rest_rotate"] = float(d.get("rotate", 0.0))
				n["rest_scale"] = _vec2(d.get("scale", [1, 1]))
				n["rest_opacity"] = float(d.get("opacity", 1.0))
				n["user_opacity"] = 1.0
				n["translate"] = n["rest_translate"]
				n["rotate"] = n["rest_rotate"]
				n["scale"] = n["rest_scale"]
				n["opacity"] = n["rest_opacity"]
				n["xform"] = Transform2D()
			"warp":
				n["type"] = _NODE_WARP
				var rect: Array = d["rect"]
				n["rect"] = Rect2(float(rect[0]), float(rect[1]), float(rect[2]), float(rect[3]))
				n["cols"] = int(d["cols"])
				n["rows"] = int(d["rows"])
				var rest := PackedVector2Array()
				if d.has("points"):
					rest = _vec2_array(d["points"])
				else:
					for j in range(n["rows"] + 1):
						for i in range(n["cols"] + 1):
							rest.append(n["rect"].position + Vector2(
									n["rect"].size.x * i / n["cols"], n["rect"].size.y * j / n["rows"]))
				n["rest_points"] = rest
				n["points"] = rest.duplicate()
				if d.has("points"):
					# Resting points that are not evenly spread: look the cell up from the real column and row positions.
					var rr: Rect2 = n["rect"]
					var stride := int(n["cols"]) + 1
					var even := true
					var col_x := PackedFloat32Array()
					var row_y := PackedFloat32Array()
					for i in stride:
						col_x.append(rest[i].x)
						if absf(rest[i].x - (rr.position.x + rr.size.x * i / n["cols"])) > 0.001 * maxf(1.0, rr.size.x):
							even = false
					for j in int(n["rows"]) + 1:
						row_y.append(rest[j * stride].y)
						if absf(rest[j * stride].y - (rr.position.y + rr.size.y * j / n["rows"])) > 0.001 * maxf(1.0, rr.size.y):
							even = false
					if not even:
						n["col_x"] = col_x
						n["row_y"] = row_y
			"curve":
				# A deformer that bends everything below it along a curve through its control points (see FORMAT.md). It
				# is a warp for the rest of the runtime: same parent chain, same "offsets" key shapes on its points.
				n["type"] = _NODE_WARP
				n["curve"] = true
				var c_from := _vec2(d["from"])
				var c_to := _vec2(d["to"])
				var c_count := maxi(3, int(d["count"]))
				var c_rest := PackedVector2Array()
				for i in c_count:
					c_rest.append(c_from.lerp(c_to, float(i) / (c_count - 1)))
				n["curve_from"] = c_from
				n["curve_to"] = c_to
				n["rest_points"] = c_rest
				n["points"] = c_rest.duplicate()
			"mesh":
				n["type"] = _NODE_MESH
				n["rest_vertices"] = _vec2_array(d["vertices"])
				n["offsets"] = PackedVector2Array()
				n["uvs"] = _vec2_array(d["uvs"])
				n["indices"] = PackedInt32Array(d["indices"])
				n["texture"] = int(d.get("texture", 0))
				n["rest_order"] = float(d.get("draw_order", 0.0))
				n["order"] = n["rest_order"]
				n["rest_opacity"] = float(d.get("opacity", 1.0))
				n["opacity"] = n["rest_opacity"]
				n["color"] = _color(d.get("color", [1, 1, 1, 1]))
				n["blend"] = String(d.get("blend", "normal"))
				n["mask_ids"] = d.get("masks", [])
				n["occluder_ids"] = d.get("occluded_by", [])
				n["rest_occlusion"] = clampf(float(d.get("occlusion", 1.0)), 0.0, 1.0)
				n["occlusion"] = n["rest_occlusion"]
				n["occludes"] = [] # groups in which this mesh erases another one
				n["track_bounds"] = false # set for meshes in an occlusion (layer and occluders): their bounds are kept in n["bounds"]
				n["bounds"] = Rect2()
				n["mask_only"] = bool(d.get("mask_only", false)) or bool(d.get("hidden", false))
				n["vertices"] = n["rest_vertices"].duplicate()
				var colors := PackedColorArray()
				colors.resize(n["vertices"].size())
				colors.fill(Color.WHITE)
				n["colors"] = colors
				n["geom_dirty"] = true
				n["alpha_dirty"] = true
				n["item"] = RID()
				n["group"] = -1
				n["batch"] = -1
				n["world_opacity"] = 1.0
			_:
				continue
		n["binding_ids"] = []
		_node_index[n["id"]] = _nodes.size()
		_nodes.append(n)
	# Parents (they may appear later in the document than their children).
	var idx := 0
	for d: Dictionary in _doc.get("nodes", []):
		var parent_id := String(d.get("parent", ""))
		if not parent_id.is_empty() and _node_index.has(parent_id):
			var p: int = _node_index[parent_id]
			_nodes[idx]["parent"] = p
			(_nodes[p]["children"] as Array).append(idx)
		idx += 1
	for i in _nodes.size():
		if _nodes[i]["type"] == _NODE_MESH:
			_meshes.append(i)
			var chain: Array = []
			var p: int = _nodes[i]["parent"]
			while p >= 0:
				chain.append(p)
				p = _nodes[p]["parent"]
			_nodes[i]["chain"] = chain


func _load_bindings() -> void:
	for d: Dictionary in _doc.get("bindings", []):
		_binding_of_doc.append(-1)
		if not _node_index.has(String(d["node"])):
			continue
		var node_i: int = _node_index[String(d["node"])]
		var prop := String(d["property"])
		var pids: Array = d["params"]
		var b := {"node": node_i, "prop": prop, "dirty": true, "params": [], "keys": [], "values": []}
		for pid in pids:
			if not _param_index.has(String(pid)):
				b = {}
				break
			b["params"].append(_param_index[String(pid)])
		if b.is_empty():
			continue
		var keys: Array = d["keys"]
		if pids.size() == 1:
			b["keys"] = [PackedFloat32Array(keys)]
		else:
			for k: Array in keys:
				b["keys"].append(PackedFloat32Array(k))
		for v in d["values"]:
			b["values"].append(_binding_value(prop, v))
		(_nodes[node_i]["binding_ids"] as Array).append(_bindings.size())
		_binding_of_doc[_binding_of_doc.size() - 1] = _bindings.size()
		_bindings.append(b)


func apply_binding_values(bindings: Array) -> bool:
	var old: Array = _doc.get("bindings", [])
	if bindings.size() != old.size() or _binding_of_doc.size() != old.size():
		return false
	var changed: Array[int] = []
	for i in old.size():
		var n: Dictionary = bindings[i]
		var o: Dictionary = old[i]
		if n["node"] != o["node"] or n["property"] != o["property"] or n["params"] != o["params"] or n["keys"] != o["keys"]:
			return false
		if n["values"] != o["values"]:
			changed.append(i)
	for i in changed:
		var n: Dictionary = bindings[i]
		(old[i] as Dictionary)["values"] = (n["values"] as Array).duplicate(true)
		var bi: int = _binding_of_doc[i]
		if bi < 0:
			continue
		var b: Dictionary = _bindings[bi]
		var prop := String(n["property"])
		var values := []
		for v in n["values"]:
			values.append(_binding_value(prop, v))
		b["values"] = values
		b["dirty"] = true
	return true


func _binding_value(prop: String, v: Variant) -> Variant:
	match prop:
		"offsets":
			return _vec2_array(v)
		"translate", "scale":
			return _vec2(v)
	return float(v)


func _load_motions() -> void:
	for m: Dictionary in _doc.get("motions", []):
		var curves: Array = []
		var duration := float(m.get("duration", 0.0))
		for c: Dictionary in m.get("curves", []):
			if not _param_index.has(String(c["param"])):
				continue
			var keys := PackedFloat32Array()
			for k: Array in c["keys"]:
				keys.append(float(k[0]))
				keys.append(float(k[1]))
			duration = maxf(duration, keys[keys.size() - 2] if keys.size() >= 2 else 0.0)
			curves.append({"param": _param_index[String(c["param"])], "keys": keys, "smooth": String(c.get("interp", "linear")) == "smooth"})
		_motions[String(m["id"])] = {
			"duration": duration, "loop": bool(m.get("loop", false)), "fade_in": float(m.get("fade_in", 0.2)),
			"fade_out": float(m.get("fade_out", 0.2)), "curves": curves,
		}


func _load_expressions() -> void:
	for e: Dictionary in _doc.get("expressions", []):
		var entries: Array = []
		for en: Dictionary in e.get("entries", []):
			if _param_index.has(String(en["param"])):
				entries.append({"param": _param_index[String(en["param"])], "blend": String(en.get("blend", "add")), "value": float(en["value"])})
		_expressions[String(e["id"])] = {"fade": maxf(0.001, float(e.get("fade", 0.3))), "entries": entries}
		_expr_weight[String(e["id"])] = 0.0


func _load_physics() -> void:
	for p: Dictionary in _doc.get("physics", []):
		if not _param_index.has(String(p["output"]["param"])):
			continue
		var inputs: Array = []
		for i: Dictionary in p.get("inputs", []):
			if _param_index.has(String(i["param"])):
				inputs.append({"param": _param_index[String(i["param"])], "weight": float(i.get("weight", 1.0))})
		_physics.append({
			"inputs": inputs, "out": _param_index[String(p["output"]["param"])], "scale": float(p["output"].get("scale", 1.0)),
			"freq": maxf(0.1, float(p.get("frequency", 2.0))), "zeta": clampf(float(p.get("damping_ratio", 0.25)), 0.02, 4.0),
			"x": 0.0, "v": 0.0, "target": 0.0, "kick": float(p.get("kick", 0.0)), "last_input": 0.0,
		})


func _load_chains() -> void:
	var index := 0
	for c: Dictionary in _doc.get("chains", []):
		var outputs: Array = []
		for o: Dictionary in c.get("outputs", []):
			if _param_index.has(String(o.get("param", ""))):
				var seg: Variant = o.get("segment", "tip")
				outputs.append({"param": _param_index[String(o["param"])], "segment": -1 if seg is String else int(seg), "scale": float(o.get("scale", 1.0)),
						"relative": bool(o.get("relative", false))})
		var bend := -1
		var bend_id := String(c.get("bend", ""))
		if not bend_id.is_empty() and _node_index.has(bend_id) and _nodes[_node_index[bend_id]].get("curve", false):
			bend = _node_index[bend_id]
		if outputs.is_empty() and bend < 0:
			continue
		var inputs: Array = []
		for i: Dictionary in c.get("inputs", []):
			if _param_index.has(String(i.get("param", ""))):
				inputs.append({"param": _param_index[String(i["param"])], "weight": float(i.get("weight", 1.0)), "angle": String(i.get("kind", "x")) == "angle"})
		var chain := PuppeteerChain.new(c, float(index) * 1.37)
		_chains.append({"chain": chain, "inputs": inputs, "outputs": outputs, "bend": bend,
				"reach": float(c.get("reach", chain.length * 0.15)), "tilt": deg_to_rad(float(c.get("tilt", 20.0)))})
		index += 1


## The control points of a curve node follow the joints of a chain: the strand drawn under the curve bends smoothly, as one piece.
## The chain hangs "down" in its own space; the strand's own direction (the curve's from -> to) is turned onto it, and the length of the
## strand is scaled to the length of the chain.
func _bend_curve(ni: int, chain: PuppeteerChain) -> void:
	var n: Dictionary = _nodes[ni]
	var rest: PackedVector2Array = n["rest_points"]
	var count := rest.size()
	var from: Vector2 = n["curve_from"]
	var along: Vector2 = (n["curve_to"] as Vector2) - from
	var turn := along.angle() - Vector2.DOWN.angle()
	var scale := along.length() / maxf(0.001, chain.length)
	var root := chain.joint(0)
	var offsets := PackedVector2Array()
	offsets.resize(count)
	for i in count:
		var f := float(i) / float(count - 1) * float(chain.segments)
		var k := mini(int(floor(f)), chain.segments - 1)
		var p := chain.joint(k).lerp(chain.joint(k + 1), f - float(k)) - root
		offsets[i] = from + p.rotated(turn) * scale - rest[i]
	n["chain_offsets"] = offsets
	_bend_touched[ni] = true


func _update_chains(delta: float) -> void:
	if _chains.is_empty():
		return
	for c: Dictionary in _chains:
		var chain: PuppeteerChain = c["chain"]
		if not _physics_enabled:
			chain.reset()
			if c["bend"] >= 0 and _nodes[c["bend"]].has("chain_offsets"):
				_nodes[c["bend"]].erase("chain_offsets")
				_bend_touched[c["bend"]] = true
			continue
		var root_x := 0.0
		var root_angle := 0.0
		for inp: Dictionary in c["inputs"]:
			var def := _params[inp["param"]] as PuppeteerParameter
			var half := (def.max_value - def.min_value) * 0.5
			var norm: float = (_final[inp["param"]] - (def.min_value + half)) / maxf(0.0001, half)
			if inp["angle"]:
				root_angle += norm * inp["weight"] * c["tilt"]
			else:
				root_x += norm * inp["weight"] * c["reach"]
		chain.step(delta, root_x, root_angle)
		if c["bend"] >= 0:
			_bend_curve(c["bend"], chain)
		for o: Dictionary in c["outputs"]:
			var v := chain.tip() if int(o["segment"]) < 0 else chain.angle(int(o["segment"]))
			if o["relative"]: # the angle against the rod before it, for parts that hang one from the other
				var before := (chain.segments - 2 if int(o["segment"]) < 0 else int(o["segment"]) - 1)
				if before >= 0:
					v = clampf(v - chain.angle(before), -1.0, 1.0)
			var out_def := _params[o["param"]] as PuppeteerParameter
			_final[o["param"]] = out_def.clamp_value(_final[o["param"]] + v * o["scale"])


func _load_hit_areas() -> void:
	for h: Dictionary in _doc.get("hit_areas", []):
		if _node_index.has(String(h["node"])):
			_hit_areas.append({"id": String(h["id"]), "node": _node_index[String(h["node"])]})


# ---------------------------------------------------------------------------------------------------------------
# Drawing items

func _create_draw_items() -> void:
	var host_item := _host.get_canvas_item()
	var group_of := {}
	for mi in _meshes:
		var n: Dictionary = _nodes[mi]
		var mask_ids: Array = n["mask_ids"]
		if mask_ids.is_empty():
			_create_occlusion_group(mi)
			continue # unmasked meshes are batched in _rebuild_layout
		var key := ",".join(PackedStringArray(mask_ids))
		if not group_of.has(key):
			var g := RenderingServer.canvas_item_create()
			_draw_items.append(g)
			RenderingServer.canvas_item_set_parent(g, host_item)
			RenderingServer.canvas_item_set_canvas_group_mode(g, RenderingServer.CANVAS_GROUP_MODE_CLIP_ONLY, 5.0, true, 0.0, false)
			var masks: Array = []
			for mid in mask_ids:
				if _node_index.has(String(mid)):
					masks.append(_node_index[String(mid)])
			group_of[key] = _groups.size()
			_groups.append({"item": g, "masks": masks, "members": [], "dirty": true, "order": 0.0})
		var gi: int = group_of[key]
		n["group"] = gi
		(_groups[gi]["members"] as Array).append(mi)
		var it := RenderingServer.canvas_item_create()
		_draw_items.append(it)
		RenderingServer.canvas_item_set_parent(it, _groups[gi]["item"])
		RenderingServer.canvas_item_set_visible(it, not bool(n["mask_only"]))
		if n["blend"] != "normal":
			RenderingServer.canvas_item_set_material(it, _get_material(String(n["blend"])).get_rid())
		n["item"] = it


## A mesh that is hidden where other meshes cover it ("occluded_by") is drawn in a group of its own: the group buffers the mesh,
## then each occluder is drawn over it with a shader that multiplies the buffer's alpha by 1 - coverage * amount (the amount is
## the mesh's "occlusion", keyable by sliders). Several occluders multiply, so their union hides it.
func _create_occlusion_group(mi: int) -> void:
	var n: Dictionary = _nodes[mi]
	var occluders: Array = []
	for oid in n["occluder_ids"]:
		var key := String(oid)
		if _node_index.has(key) and _node_index[key] != mi and _nodes[_node_index[key]]["type"] == _NODE_MESH:
			occluders.append(_node_index[key])
	if occluders.is_empty():
		return
	var g := RenderingServer.canvas_item_create()
	_draw_items.append(g)
	RenderingServer.canvas_item_set_parent(g, _host.get_canvas_item())
	RenderingServer.canvas_item_set_canvas_group_mode(g, RenderingServer.CANVAS_GROUP_MODE_TRANSPARENT, 5.0, true, 4.0, false)
	var material := ShaderMaterial.new()
	material.shader = _occlusion_shader()
	material.set_shader_parameter("amount", n["occlusion"])
	var erasers: Array = []
	for oi: int in occluders:
		var e := RenderingServer.canvas_item_create()
		_draw_items.append(e)
		RenderingServer.canvas_item_set_parent(e, g)
		if DisplayServer.get_name() != "headless": # the dummy renderer of a headless run has no shaders and complains about one
			RenderingServer.canvas_item_set_material(e, material.get_rid())
		erasers.append(e)
		(_nodes[oi]["occludes"] as Array).append(_groups.size())
	n["group"] = _groups.size()
	n["track_bounds"] = true
	for oi: int in occluders:
		_nodes[oi]["track_bounds"] = true
	_groups.append({"item": g, "masks": occluders, "members": [mi], "dirty": true, "order": 0.0, "kind": "occlusion", "erasers": erasers,
			"material": material, "active": true, "draw_index": 0})
	var it := RenderingServer.canvas_item_create()
	_draw_items.append(it)
	RenderingServer.canvas_item_set_parent(it, g)
	RenderingServer.canvas_item_set_visible(it, not bool(n["mask_only"]))
	if n["blend"] != "normal":
		RenderingServer.canvas_item_set_material(it, _get_material(String(n["blend"])).get_rid())
	n["item"] = it


static var _occlusion_shader_instance: Shader


static func _occlusion_shader() -> Shader:
	if _occlusion_shader_instance == null:
		_occlusion_shader_instance = Shader.new()
		_occlusion_shader_instance.code = """shader_type canvas_item;
render_mode blend_mul;
uniform float amount = 1.0;
void fragment() {
	float cover = smoothstep(0.45, 0.55, texture(TEXTURE, UV).a * COLOR.a);
	float keep = 1.0 - cover * amount;
	COLOR = vec4(keep, keep, keep, keep); // the group's buffer holds premultiplied colors: scale them like the alpha
}
"""
	return _occlusion_shader_instance


func _get_material(mode: String) -> CanvasItemMaterial:
	if not _materials.has(mode):
		var m := CanvasItemMaterial.new()
		m.blend_mode = CanvasItemMaterial.BLEND_MODE_ADD if mode == "add" else CanvasItemMaterial.BLEND_MODE_MUL
		_materials[mode] = m
	return _materials[mode]


func _mark_all_dirty() -> void:
	for n: Dictionary in _nodes:
		n["dirty"] = true
	for b: Dictionary in _bindings:
		b["dirty"] = true
	for g: Dictionary in _groups:
		g["dirty"] = true
	_order_dirty = true
	_rect_dirty = true


# ---------------------------------------------------------------------------------------------------------------
# The interface

func get_parameters() -> Array:
	return _params


func has_parameter(id: String) -> bool:
	return _param_index.has(id)


func get_parameter(id: String) -> float:
	return _base[_param_index[id]] if _param_index.has(id) else 0.0


func set_parameter(id: String, value: float) -> void:
	if _param_index.has(id):
		var i: int = _param_index[id]
		_base[i] = (_params[i] as PuppeteerParameter).clamp_value(value)


## The value after motions, expressions and physics (what is drawn).
func get_effective_parameter(id: String) -> float:
	return _final[_param_index[id]] if _param_index.has(id) else 0.0


func get_parts() -> Array:
	var out: Array = []
	for n: Dictionary in _nodes:
		if n["type"] == _NODE_PART:
			out.append({"id": n["id"], "name": n["name"] if not String(n["name"]).is_empty() else String(n["id"]).capitalize()})
	return out


func get_part_opacity(id: String) -> float:
	if _node_index.has(id) and _nodes[_node_index[id]]["type"] == _NODE_PART:
		return _nodes[_node_index[id]]["user_opacity"]
	return 1.0


func set_part_opacity(id: String, value: float) -> void:
	if _node_index.has(id) and _nodes[_node_index[id]]["type"] == _NODE_PART:
		var n: Dictionary = _nodes[_node_index[id]]
		value = clampf(value, 0.0, 1.0)
		if n["user_opacity"] != value:
			n["user_opacity"] = value
			n["dirty"] = true


func get_expressions() -> PackedStringArray:
	return PackedStringArray(_expressions.keys())


func set_expression(id: String) -> void:
	_expr_target = id if _expressions.has(id) else ""


func get_motions() -> PackedStringArray:
	return PackedStringArray(_motions.keys())


func play_motion(id: String, loop := false) -> float:
	if not _motions.has(id):
		return -1.0
	_motion_id = id
	_motion_time = 0.0
	_motion_loop = loop or bool(_motions[id]["loop"])
	_motion_playing = true
	return _motions[id]["duration"]


func stop_motion() -> void:
	_motion_playing = false


func is_motion_playing() -> bool:
	return _motion_playing


func get_hit_areas() -> PackedStringArray:
	var out := PackedStringArray()
	for h: Dictionary in _hit_areas:
		out.append(h["id"])
	return out


func get_hit_area_at(point: Vector2) -> String:
	for k in range(_hit_areas.size() - 1, -1, -1):
		var n: Dictionary = _nodes[_hit_areas[k]["node"]]
		if n["type"] != _NODE_MESH:
			continue
		var v: PackedVector2Array = n["vertices"]
		var idx: PackedInt32Array = n["indices"]
		for t in range(0, idx.size() - 2, 3):
			if _point_in_triangle(point, v[idx[t]], v[idx[t + 1]], v[idx[t + 2]]):
				return _hit_areas[k]["id"]
	return ""


func get_rect() -> Rect2:
	if _rect_dirty:
		var r := Rect2()
		var first := true
		for mi in _meshes:
			var n: Dictionary = _nodes[mi]
			if n["mask_only"]:
				continue
			var v: PackedVector2Array = n["vertices"]
			for p in v:
				if first:
					r = Rect2(p, Vector2.ZERO)
					first = false
				else:
					r = r.expand(p)
		_rect = r
		_rect_dirty = false
	return _rect


func get_standard_parameters() -> Dictionary:
	return _standard


## The drawn outline of a mesh in the figure's local space (after key shapes, warps and parts). For tools and tests.
func get_mesh_vertices(id: String) -> PackedVector2Array:
	if _node_index.has(id) and _nodes[_node_index[id]]["type"] == _NODE_MESH:
		return _nodes[_node_index[id]]["vertices"]
	return PackedVector2Array()


## The points of a mesh (its vertices with the key shape offsets, before any parent moves them) or of a warp (its control
## points), in the space of the node's parent. The Studio edits key shapes with these.
func get_local_points(id: String) -> PackedVector2Array:
	if not _node_index.has(id):
		return PackedVector2Array()
	var n: Dictionary = _nodes[_node_index[id]]
	if n["type"] == _NODE_MESH:
		var v: PackedVector2Array = n["rest_vertices"]
		if not (n["offsets"] as PackedVector2Array).is_empty():
			v = _vadd(v, n["offsets"])
		return v
	if n["type"] == _NODE_WARP:
		return n["points"]
	return PackedVector2Array()


## Carries points given in the space of a node's parent through the parents (parts and warps, as they are now) to the figure.
func map_to_figure(id: String, pts: PackedVector2Array) -> PackedVector2Array:
	if not _node_index.has(id):
		return pts
	var v := pts
	var acc := Transform2D()
	var identity := true
	var p: int = _nodes[_node_index[id]]["parent"]
	while p >= 0:
		var a: Dictionary = _nodes[p]
		if a["type"] == _NODE_PART:
			acc = (a["xform"] as Transform2D) * acc
			identity = false
		else:
			if not identity:
				v = PackedMath.vec2_transform(v, acc)
				acc = Transform2D()
				identity = true
			v = _warp(v, a)
		p = a["parent"]
	if not identity:
		v = PackedMath.vec2_transform(v, acc)
	return v


func get_info() -> Dictionary:
	var verts := 0
	for mi in _meshes:
		verts += (_nodes[mi]["vertices"] as PackedVector2Array).size()
	return {
		"meshes": _meshes.size(), "vertices": verts, "mask_groups": _groups.size(), "draw_items": _draw_items.size() + _batches.size(), "batches": _batches.size(),
		"parameters": _params.size(), "bindings": _bindings.size(), "evaluate_usec": _eval_usec, "draw_usec": _draw_usec,
	}


# ---------------------------------------------------------------------------------------------------------------
# Time step

func advance(delta: float) -> void:
	if _host == null:
		return
	var t0 := Time.get_ticks_usec()
	_final = _base.duplicate()
	_update_motion(delta)
	_update_expressions(delta)
	_update_physics(delta)
	_update_chains(delta)
	var any := false
	for i in _final.size():
		if _final[i] != _last[i]:
			any = true
			break
	if any:
		for b: Dictionary in _bindings:
			for pi: int in b["params"]:
				if _final[pi] != _last[pi]:
					b["dirty"] = true
					break
		_last = _final.duplicate()
	_evaluate_bindings()
	_evaluate_parts()
	var t1 := Time.get_ticks_usec()
	if _order_dirty:
		_rebuild_layout()
	_evaluate_meshes()
	_eval_usec = t1 - t0
	_draw_usec = Time.get_ticks_usec() - t1


func _update_motion(delta: float) -> void:
	if not _motions.has(_motion_id):
		return
	var m: Dictionary = _motions[_motion_id]
	if _motion_playing:
		_motion_time += delta
		var dur: float = m["duration"]
		if _motion_time >= dur:
			if _motion_loop and dur > 0.0:
				_motion_time = fmod(_motion_time, dur)
			else:
				_motion_playing = false
		var fade_in: float = maxf(0.001, m["fade_in"])
		_motion_weight = minf(1.0, _motion_time / fade_in) if _motion_playing else _motion_weight
		if not _motion_loop:
			var left := dur - _motion_time
			_motion_weight = minf(_motion_weight, clampf(left / maxf(0.001, m["fade_out"]), 0.0, 1.0))
	else:
		_motion_weight = maxf(0.0, _motion_weight - delta / maxf(0.001, m["fade_out"]))
	if _motion_weight <= 0.0:
		return
	for c: Dictionary in m["curves"]:
		var v := _sample_curve(c["keys"], _motion_time if _motion_playing else float(m["duration"]), c["smooth"])
		var pi: int = c["param"]
		_final[pi] = lerpf(_final[pi], (_params[pi] as PuppeteerParameter).clamp_value(v), _motion_weight)


func _sample_curve(keys: PackedFloat32Array, t: float, smooth: bool) -> float:
	var n := keys.size() / 2
	if n == 0:
		return 0.0
	if t <= keys[0]:
		return keys[1]
	if t >= keys[(n - 1) * 2]:
		return keys[(n - 1) * 2 + 1]
	for i in range(n - 1):
		var t1 := keys[i * 2 + 2]
		if t <= t1:
			var t0 := keys[i * 2]
			var w := (t - t0) / maxf(0.00001, t1 - t0)
			if smooth:
				w = w * w * (3.0 - 2.0 * w)
			return lerpf(keys[i * 2 + 1], keys[i * 2 + 3], w)
	return keys[(n - 1) * 2 + 1]


func _update_expressions(delta: float) -> void:
	for id: String in _expressions:
		var e: Dictionary = _expressions[id]
		var target := 1.0 if id == _expr_target else 0.0
		var w: float = _expr_weight[id]
		w = move_toward(w, target, delta / e["fade"])
		_expr_weight[id] = w
		if w <= 0.0:
			continue
		for en: Dictionary in e["entries"]:
			var pi: int = en["param"]
			match en["blend"]:
				"add":
					_final[pi] += en["value"] * w
				"multiply":
					_final[pi] *= lerpf(1.0, en["value"], w)
				_:
					_final[pi] = lerpf(_final[pi], en["value"], w)
			_final[pi] = (_params[pi] as PuppeteerParameter).clamp_value(_final[pi])


func set_physics_enabled(on: bool) -> void:
	_physics_enabled = on


func _update_physics(delta: float) -> void:
	if _physics.is_empty():
		return
	if not _physics_enabled:
		for p: Dictionary in _physics:
			p["x"] = 0.0
			p["v"] = 0.0
		return
	# Fixed small steps keep the spring stable at any frame rate; a frame longer than 0.1 s (a hitch) counts as 0.1 s.
	delta = minf(delta, 0.1)
	var steps := clampi(ceili(delta * 120.0), 1, 8) if delta > 0.0 else 0
	var h := delta / maxf(1.0, steps)
	for p: Dictionary in _physics:
		var target := 0.0
		for inp: Dictionary in p["inputs"]:
			var def := _params[inp["param"]] as PuppeteerParameter
			var half := (def.max_value - def.min_value) * 0.5
			target += inp["weight"] * ((_final[inp["param"]] - (def.min_value + half)) / maxf(0.0001, half))
		var w: float = 2.0 * PI * float(p["freq"])
		var k: float = w * w
		var c: float = 2.0 * float(p["zeta"]) * w
		var last_input: float = p["last_input"]
		var kick: float = p["kick"] * (target - last_input) / maxf(delta, 0.0001) * 0.02 if delta > 0.0 else 0.0
		p["last_input"] = target
		for s in steps:
			var a: float = k * (target - p["x"]) - c * p["v"]
			p["v"] += (a + kick) * h
			p["x"] += p["v"] * h
		p["x"] = clampf(p["x"], -3.0, 3.0)
		var out_def := _params[p["out"]] as PuppeteerParameter
		_final[p["out"]] = out_def.clamp_value(_final[p["out"]] + p["x"] * p["scale"])


# ---------------------------------------------------------------------------------------------------------------
# Key shapes

func _evaluate_bindings() -> void:
	var touched := {}
	for b: Dictionary in _bindings:
		if b["dirty"]:
			touched[b["node"]] = true
			b["dirty"] = false
	for ni: int in _bend_touched:
		touched[ni] = true
	_bend_touched.clear()
	for ni: int in touched:
		var n: Dictionary = _nodes[ni]
		match n["type"]:
			_NODE_PART:
				var tr: Vector2 = n["rest_translate"]
				var rot: float = n["rest_rotate"]
				var sc: Vector2 = n["rest_scale"]
				var op: float = n["rest_opacity"]
				for bi: int in n["binding_ids"]:
					var v: Variant = _evaluate_binding(_bindings[bi])
					match _bindings[bi]["prop"]:
						"translate": tr += v
						"rotate": rot += v
						"scale": sc *= v
						"opacity": op *= v
				n["translate"] = tr
				n["rotate"] = rot
				n["scale"] = sc
				n["opacity"] = op
				n["dirty"] = true
			_NODE_WARP:
				var pts: PackedVector2Array = n["rest_points"]
				for bi: int in n["binding_ids"]:
					if _bindings[bi]["prop"] == "offsets":
						pts = _vadd(pts, _evaluate_binding(_bindings[bi]))
				if n.has("chain_offsets"):
					pts = _vadd(pts, n["chain_offsets"])
				n["points"] = pts
				n["dirty"] = true
			_NODE_MESH:
				var offs := PackedVector2Array()
				var op: float = n["rest_opacity"]
				var order: float = n["rest_order"]
				var occ: float = n["rest_occlusion"]
				for bi: int in n["binding_ids"]:
					var v: Variant = _evaluate_binding(_bindings[bi])
					match _bindings[bi]["prop"]:
						"offsets": offs = v if offs.is_empty() else _vadd(offs, v)
						"opacity": op *= v
						"draw_order": order += v
						"occlusion": occ *= v
				occ = clampf(occ, 0.0, 1.0)
				if n["occlusion"] != occ:
					n["occlusion"] = occ
					if n["group"] >= 0 and _groups[n["group"]].has("material"):
						(_groups[n["group"]]["material"] as ShaderMaterial).set_shader_parameter("amount", occ)
						_groups[n["group"]]["dirty"] = true # an amount of 0 switches the group off
				n["offsets"] = offs
				if n["opacity"] != op:
					n["opacity"] = op
					n["alpha_dirty"] = true
				if n["order"] != order:
					n["order"] = order
					_order_dirty = true
				n["geom_dirty"] = true


func _evaluate_binding(b: Dictionary) -> Variant:
	var params: Array = b["params"]
	var keys: Array = b["keys"]
	var values: Array = b["values"]
	if params.size() == 1:
		var seg := _segment(keys[0], _final[params[0]])
		var i := int(seg.x)
		if seg.y <= 0.0:
			return values[i]
		return _mix(values[i], values[i + 1], seg.y)
	var sx := _segment(keys[0], _final[params[0]])
	var sy := _segment(keys[1], _final[params[1]])
	var ny: int = (keys[1] as PackedFloat32Array).size()
	var ix := int(sx.x)
	var iy := int(sy.x)
	var a: Variant = values[ix * ny + iy]
	var bb: Variant = a if sy.y <= 0.0 else _mix(a, values[ix * ny + iy + 1], sy.y)
	if sx.y <= 0.0:
		return bb
	var c: Variant = values[(ix + 1) * ny + iy]
	var d: Variant = c if sy.y <= 0.0 else _mix(c, values[(ix + 1) * ny + iy + 1], sy.y)
	return _mix(bb, d, sx.y)


## Finds the segment of the keys that holds [param x]: Vector2(index of the lower key, weight of the upper key).
func _segment(keys: PackedFloat32Array, x: float) -> Vector2:
	var n := keys.size()
	if n <= 1 or x <= keys[0]:
		return Vector2(0.0, 0.0)
	if x >= keys[n - 1]:
		return Vector2(n - 1, 0.0)
	for i in range(n - 1):
		if x <= keys[i + 1]:
			return Vector2(i, (x - keys[i]) / maxf(0.00001, keys[i + 1] - keys[i]))
	return Vector2(n - 1, 0.0)


func _mix(a: Variant, b: Variant, t: float) -> Variant:
	if a is PackedVector2Array:
		return PackedMath.vec2_lerp(a, b, t)
	return lerp(a, b, t)


func _vadd(a: PackedVector2Array, b: PackedVector2Array) -> PackedVector2Array:
	return PackedMath.vec2_add(a, b)


# ---------------------------------------------------------------------------------------------------------------
# Parts, vertices, drawing

func _evaluate_parts() -> void:
	# Parts first, in document order (a parent is always before its children after the fix-up below).
	for ni in _nodes.size():
		var n: Dictionary = _nodes[ni]
		if n["type"] == _NODE_PART and n["dirty"]:
			var o: Vector2 = n["origin"]
			var xf := Transform2D(deg_to_rad(n["rotate"]), n["scale"], 0.0, Vector2.ZERO)
			xf.origin = o + n["translate"] - xf.basis_xform(o)
			n["xform"] = xf
			n["dirty"] = false
			_dirty_subtree(ni)
		elif n["type"] == _NODE_WARP and n["dirty"]:
			n["dirty"] = false
			_dirty_subtree(ni)


func _dirty_subtree(ni: int) -> void:
	for ci: int in _nodes[ni]["children"]:
		var c: Dictionary = _nodes[ci]
		if c["type"] == _NODE_MESH:
			c["geom_dirty"] = true
			c["alpha_dirty"] = true
		else:
			_dirty_subtree(ci)


func _evaluate_meshes() -> void:
	for mi in _meshes:
		var n: Dictionary = _nodes[mi]
		if n["geom_dirty"]:
			var v: PackedVector2Array = n["rest_vertices"]
			if not (n["offsets"] as PackedVector2Array).is_empty():
				v = _vadd(v, n["offsets"])
			var acc := Transform2D()
			var identity := true
			for ai: int in n["chain"]:
				var a: Dictionary = _nodes[ai]
				if a["type"] == _NODE_PART:
					acc = (a["xform"] as Transform2D) * acc
					identity = false
				else:
					if not identity:
						v = PackedMath.vec2_transform(v, acc)
						acc = Transform2D()
						identity = true
					v = _warp(v, a)
			if not identity:
				v = PackedMath.vec2_transform(v, acc)
			n["vertices"] = v
			n["geom_dirty"] = false
			_rect_dirty = true
			if n["track_bounds"]:
				n["bounds"] = _bounds_of(n)
			if n["group"] >= 0:
				_upload_mesh(n)
				_groups[n["group"]]["dirty"] = true
			elif n["batch"] >= 0:
				_batches[n["batch"]]["dirty"] = true
			for gi: int in n["occludes"]:
				_groups[gi]["dirty"] = true
		if n["alpha_dirty"]:
			for gi: int in n["occludes"]:
				_groups[gi]["dirty"] = true
			var op: float = n["opacity"]
			var p: int = n["parent"]
			while p >= 0:
				if _nodes[p]["type"] == _NODE_PART:
					op *= _nodes[p]["opacity"] * _nodes[p]["user_opacity"]
				p = _nodes[p]["parent"]
			var c: Color = n["color"]
			var tint := Color(c.r, c.g, c.b, c.a * clampf(op, 0.0, 1.0))
			if n["group"] >= 0:
				RenderingServer.canvas_item_set_modulate(n["item"], tint)
			elif n["batch"] >= 0:
				var fill_colors: PackedColorArray = n["colors"]
				fill_colors.fill(tint)
				n["colors"] = fill_colors
				_batches[n["batch"]]["dirty"] = true
			n["alpha_dirty"] = false
	for g: Dictionary in _groups:
		if g["dirty"]:
			_upload_group(g)
			g["dirty"] = false
	for b: Dictionary in _batches:
		if b["dirty"]:
			_upload_batch(b)
			b["dirty"] = false


func _texture_rid(n: Dictionary) -> RID:
	var ti: int = n["texture"]
	if ti >= 0 and ti < _textures.size() and _textures[ti] != null:
		return (_textures[ti] as Texture2D).get_rid()
	return RID()


func _upload_mesh(n: Dictionary) -> void:
	var item: RID = n["item"]
	RenderingServer.canvas_item_clear(item)
	var pts: PackedVector2Array = n["vertices"]
	RenderingServer.canvas_item_add_triangle_array(item, n["indices"], pts, n["colors"], n["uvs"],
			PackedInt32Array(), PackedFloat32Array(), _texture_rid(n))


func _upload_group(g: Dictionary) -> void:
	if g.get("kind", "") == "occlusion":
		_update_occlusion(g)
		return
	var item: RID = g["item"]
	RenderingServer.canvas_item_clear(item)
	for mi: int in g["masks"]:
		var n: Dictionary = _nodes[mi]
		var pts: PackedVector2Array = n["vertices"]
		RenderingServer.canvas_item_add_triangle_array(item, n["indices"], pts, n["colors"], n["uvs"],
				PackedInt32Array(), PackedFloat32Array(), _texture_rid(n))


## The bounds of a mesh's points. Four calls of PackedMath instead of a loop in the script (the points of every mesh in an occlusion move
## often, and a crowd of figures has hundreds of them).
func _bounds_of(n: Dictionary) -> Rect2:
	var pts: PackedVector2Array = n["vertices"]
	if pts.is_empty():
		return Rect2()
	if not n.has("axis_x"):
		var ax := PackedVector2Array()
		ax.resize(pts.size())
		ax.fill(Vector2.RIGHT)
		var ay := PackedVector2Array()
		ay.resize(pts.size())
		ay.fill(Vector2.DOWN)
		n["axis_x"] = ax
		n["axis_y"] = ay
	var xs: PackedFloat32Array = PackedMath.vec2_dot(pts, n["axis_x"])
	var ys: PackedFloat32Array = PackedMath.vec2_dot(pts, n["axis_y"])
	var lo := Vector2(PackedMath.min_value(xs), PackedMath.min_value(ys))
	return Rect2(lo, Vector2(PackedMath.max_value(xs), PackedMath.max_value(ys)) - lo)


## Brings an occlusion group up to date. The group (a buffer, a clear and a composite on the GPU) is only used while it can change
## the picture: when the amount is 0, or no occluder with enough opacity overlaps the layer, the layer is drawn like any other mesh
## (it moves out of the group and the group is hidden). Only the occluders that overlap the layer are drawn into the buffer, and each
## one is given the area it can matter in as its rectangle, so the buffer is not fitted to a big occluder such as a head.
func _update_occlusion(g: Dictionary) -> void:
	var n: Dictionary = _nodes[g["members"][0]]
	var layer_bounds: Rect2 = (n["bounds"] as Rect2).grow(2.0)
	var occluders: Array = g["masks"]
	var overlapping := []
	for k in occluders.size():
		var o: Dictionary = _nodes[occluders[k]]
		var area := layer_bounds.intersection(o["bounds"])
		var useful: bool = layer_bounds.intersects(o["bounds"], true) and _effective_opacity(o) > 0.46
		RenderingServer.canvas_item_set_visible(g["erasers"][k], useful and not n["mask_only"])
		if useful:
			RenderingServer.canvas_item_set_custom_rect(g["erasers"][k], true, area.grow(2.0))
			overlapping.append(k)
	var active: bool = float(n["occlusion"]) > 0.001 and not overlapping.is_empty() and not n["mask_only"] and (n["vertices"] as PackedVector2Array).size() > 0
	if active != g["active"]:
		_set_occlusion_active(g, n, active)
	if not active:
		return
	for k: int in overlapping:
		var o: Dictionary = _nodes[occluders[k]]
		var e: RID = g["erasers"][k]
		RenderingServer.canvas_item_clear(e)
		var colors := PackedColorArray()
		colors.resize((o["vertices"] as PackedVector2Array).size())
		colors.fill(Color(1, 1, 1, clampf(_effective_opacity(o), 0.0, 1.0)))
		RenderingServer.canvas_item_add_triangle_array(e, o["indices"], o["vertices"], colors, o["uvs"],
				PackedInt32Array(), PackedFloat32Array(), _texture_rid(o))


## Moves the layer's item between its group and the host (where it takes the group's place in the draw order).
func _set_occlusion_active(g: Dictionary, n: Dictionary, active: bool) -> void:
	g["active"] = active
	RenderingServer.canvas_item_set_visible(g["item"], active)
	if active:
		RenderingServer.canvas_item_set_parent(n["item"], g["item"])
		RenderingServer.canvas_item_set_draw_index(n["item"], 0)
	else:
		RenderingServer.canvas_item_set_parent(n["item"], _host.get_canvas_item())
		RenderingServer.canvas_item_set_draw_index(n["item"], int(g["draw_index"]))


## A mesh's opacity with its parents' (what the picture is drawn with).
func _effective_opacity(n: Dictionary) -> float:
	var op: float = n["opacity"] * (n["color"] as Color).a
	var p: int = n["parent"]
	while p >= 0:
		if _nodes[p]["type"] == _NODE_PART:
			op *= _nodes[p]["opacity"] * _nodes[p]["user_opacity"]
		p = _nodes[p]["parent"]
	return op


func _upload_batch(b: Dictionary) -> void:
	var item: RID = b["item"]
	var pts := PackedVector2Array()
	var cols := PackedColorArray()
	for mi: int in b["members"]:
		pts.append_array(_nodes[mi]["vertices"])
		cols.append_array(_nodes[mi]["colors"])
	RenderingServer.canvas_item_clear(item)
	RenderingServer.canvas_item_add_triangle_array(item, b["indices"], pts, cols, b["uvs"],
			PackedInt32Array(), PackedFloat32Array(), b["texture"])


## Decides what is drawn with which command. Unmasked meshes that follow each other in the draw order and share a
## picture and blend mode are merged into one batch (one draw call); a masked mesh keeps its own item inside a clip
## group. Runs once, and again when a key shape changes a draw order.
func _rebuild_layout() -> void:
	for b: Dictionary in _batches:
		if (b["item"] as RID).is_valid():
			RenderingServer.free_rid(b["item"])
	_batches.clear()
	var entries: Array = []
	for gi in _groups.size():
		var g: Dictionary = _groups[gi]
		var lo := INF
		for mi: int in g["members"]:
			lo = minf(lo, _nodes[mi]["order"])
		g["order"] = lo
		entries.append([lo, gi, 1, g["item"]])
	for mi in _meshes:
		var n: Dictionary = _nodes[mi]
		n["batch"] = -1
		if n["group"] < 0 and not n["mask_only"]:
			entries.append([n["order"], mi, 0, RID()])
	entries.sort_custom(func(a: Array, b: Array) -> bool: return a[0] < b[0] or (a[0] == b[0] and a[1] < b[1]))
	var host_item := _host.get_canvas_item()
	var current := {}
	var index := 0
	for e: Array in entries:
		if e[2] == 1:
			RenderingServer.canvas_item_set_draw_index(e[3], index)
			_groups[e[1]]["draw_index"] = index
			index += 1
			current = {}
			continue
		var n: Dictionary = _nodes[e[1]]
		var tex := _texture_rid(n)
		if current.is_empty() or current["tex_index"] != n["texture"] or current["blend"] != n["blend"]:
			var item := RenderingServer.canvas_item_create()
			RenderingServer.canvas_item_set_parent(item, host_item)
			if n["blend"] != "normal":
				RenderingServer.canvas_item_set_material(item, _get_material(String(n["blend"])).get_rid())
			RenderingServer.canvas_item_set_draw_index(item, index)
			index += 1
			current = {"item": item, "members": [], "indices": PackedInt32Array(), "uvs": PackedVector2Array(),
					"texture": tex, "tex_index": n["texture"], "blend": n["blend"], "dirty": true, "vertex_count": 0}
			_batches.append(current)
		var offset: int = current["vertex_count"]
		var idx: PackedInt32Array = n["indices"]
		var merged: PackedInt32Array = current["indices"]
		for i in idx:
			merged.append(i + offset)
		current["indices"] = merged
		var merged_uvs: PackedVector2Array = current["uvs"]
		merged_uvs.append_array(n["uvs"])
		current["uvs"] = merged_uvs
		current["vertex_count"] += (n["vertices"] as PackedVector2Array).size()
		(current["members"] as Array).append(e[1])
		n["batch"] = _batches.size() - 1
		n["geom_dirty"] = true
		n["alpha_dirty"] = true
	# Masked meshes inside a group keep the order among themselves.
	for g: Dictionary in _groups:
		var members: Array = g["members"].duplicate()
		members.sort_custom(func(a: int, b: int) -> bool: return _nodes[a]["order"] < _nodes[b]["order"])
		if g.get("kind", "") == "occlusion":
			if g["active"]:
				RenderingServer.canvas_item_set_draw_index(_nodes[members[0]]["item"], 0)
			else: # drawn like an ordinary mesh, where the group would be
				RenderingServer.canvas_item_set_draw_index(_nodes[members[0]]["item"], int(g["draw_index"]))
			for k in (g["erasers"] as Array).size(): # the erasers come after the mesh they erase
				RenderingServer.canvas_item_set_draw_index(g["erasers"][k], members.size() + k)
			continue
		for i in members.size():
			RenderingServer.canvas_item_set_draw_index(_nodes[members[i]]["item"], i)
	_order_dirty = false


# ---------------------------------------------------------------------------------------------------------------
# Warp deformer

## Bends [param pts] with the control lattice of a warp node (bilinear). Points outside the lattice are extended
## from the nearest border cell, so nothing jumps at the edge.
func _warp(pts: PackedVector2Array, w: Dictionary) -> PackedVector2Array:
	if w.has("curve"):
		return curve_points(pts, w["points"], w["curve_from"], w["curve_to"])
	if w.has("col_x"):
		return warp_points_uneven(pts, w["points"], w["col_x"], w["row_y"])
	var rect: Rect2 = w["rect"]
	if _native_warp:
		return PackedMath.call("vec2_warp", pts, w["points"], rect, w["cols"], w["rows"])
	return warp_points(pts, w["points"], rect.position.x, rect.position.y, rect.size.x, rect.size.y, w["cols"], w["rows"])


## Bends [param pts] along the curve through [param ctrl] (a Catmull-Rom spline). At rest the control points lie evenly on the
## straight line [param from] to [param to] and nothing moves. A point keeps its place along that line and its distance to it
## (measured along the curve's normal); beyond the ends the curve continues straight in the direction it ends with.
static func curve_points(pts: PackedVector2Array, ctrl: PackedVector2Array, from: Vector2, to: Vector2) -> PackedVector2Array:
	var out := PackedVector2Array()
	out.resize(pts.size())
	var axis := to - from
	var length := axis.length()
	var n := ctrl.size()
	if length <= 0.0001 or n < 3:
		return pts
	var dir := axis / length
	var rest_normal := Vector2(-dir.y, dir.x)
	var steps := 12 * (n - 1)
	var pos := PackedVector2Array()
	var tan := PackedVector2Array()
	pos.resize(steps + 1)
	tan.resize(steps + 1)
	for k in steps + 1:
		var t := float(k) / steps * (n - 1)
		var seg := mini(int(t), n - 2)
		var u := t - seg
		var p1 := ctrl[seg]
		var p2 := ctrl[seg + 1]
		var p0 := ctrl[seg - 1] if seg > 0 else 2.0 * p1 - p2
		var p3 := ctrl[seg + 2] if seg + 2 < n else 2.0 * p2 - p1
		var u2 := u * u
		var u3 := u2 * u
		pos[k] = 0.5 * (2.0 * p1 + (p2 - p0) * u + (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * u2 + (3.0 * p1 - p0 - 3.0 * p2 + p3) * u3)
		var d := 0.5 * ((p2 - p0) + 2.0 * (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * u + 3.0 * (3.0 * p1 - p0 - 3.0 * p2 + p3) * u2)
		tan[k] = d.normalized() if d.length_squared() > 1e-12 else dir
	for i in pts.size():
		var rel := pts[i] - from
		var s := rel.dot(dir) / length
		var dist := rel.dot(rest_normal)
		var f := clampf(s, 0.0, 1.0) * steps
		var k := mini(int(f), steps - 1)
		var fr := f - k
		var c := pos[k].lerp(pos[k + 1], fr)
		var tg := tan[k].lerp(tan[k + 1], fr).normalized()
		if s < 0.0:
			c = pos[0] + tan[0] * (s * length)
			tg = tan[0]
		elif s > 1.0:
			c = pos[steps] + tan[steps] * ((s - 1.0) * length)
			tg = tan[steps]
		out[i] = c + Vector2(-tg.y, tg.x) * dist
	return out


## [method warp_points] for a lattice whose resting columns and rows are not evenly spaced ([param col_x] and [param row_y] are
## their positions): the cell of a point is looked up there. Slower; only used by figures that have such lattices.
static func warp_points_uneven(pts: PackedVector2Array, ctrl: PackedVector2Array, col_x: PackedFloat32Array, row_y: PackedFloat32Array) -> PackedVector2Array:
	var out := PackedVector2Array()
	out.resize(pts.size())
	var cols := col_x.size() - 1
	var rows := row_y.size() - 1
	var stride := cols + 1
	for k in pts.size():
		var p := pts[k]
		var i := 0
		while i < cols - 1 and p.x >= col_x[i + 1]:
			i += 1
		var j := 0
		while j < rows - 1 and p.y >= row_y[j + 1]:
			j += 1
		var fu := (p.x - col_x[i]) / maxf(col_x[i + 1] - col_x[i], 0.00001)
		var fv := (p.y - row_y[j]) / maxf(row_y[j + 1] - row_y[j], 0.00001)
		var a := ctrl[j * stride + i]
		var b := ctrl[j * stride + i + 1]
		var c := ctrl[(j + 1) * stride + i]
		var d := ctrl[(j + 1) * stride + i + 1]
		out[k] = a.lerp(b, fu).lerp(c.lerp(d, fu), fv)
	return out


static func warp_points(pts: PackedVector2Array, ctrl: PackedVector2Array, rx: float, ry: float, rw: float, rh: float, cols: int, rows: int) -> PackedVector2Array:
	var out := PackedVector2Array()
	out.resize(pts.size())
	var stride := cols + 1
	for k in pts.size():
		var p := pts[k]
		var u := (p.x - rx) / rw * cols
		var v := (p.y - ry) / rh * rows
		var i := clampi(int(floor(u)), 0, cols - 1)
		var j := clampi(int(floor(v)), 0, rows - 1)
		var fu := u - i
		var fv := v - j
		var a := ctrl[j * stride + i]
		var b := ctrl[j * stride + i + 1]
		var c := ctrl[(j + 1) * stride + i]
		var d := ctrl[(j + 1) * stride + i + 1]
		out[k] = a.lerp(b, fu).lerp(c.lerp(d, fu), fv)
	return out


# ---------------------------------------------------------------------------------------------------------------
# Small helpers

static func _vec2(a: Variant) -> Vector2:
	return Vector2(float(a[0]), float(a[1]))


static func _vec2_array(flat: Variant) -> PackedVector2Array:
	var out := PackedVector2Array()
	var n: int = flat.size() / 2
	out.resize(n)
	for i in n:
		out[i] = Vector2(float(flat[i * 2]), float(flat[i * 2 + 1]))
	return out


static func _color(a: Variant) -> Color:
	return Color(float(a[0]), float(a[1]), float(a[2]), float(a[3]) if a.size() > 3 else 1.0)


static func _point_in_triangle(p: Vector2, a: Vector2, b: Vector2, c: Vector2) -> bool:
	var d1 := (p - b).cross(a - b)
	var d2 := (p - c).cross(b - c)
	var d3 := (p - a).cross(c - a)
	var neg := d1 < 0.0 or d2 < 0.0 or d3 < 0.0
	var pos := d1 > 0.0 or d2 > 0.0 or d3 > 0.0
	return not (neg and pos)
