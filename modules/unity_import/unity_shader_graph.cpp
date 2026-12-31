/**************************************************************************/
/*  unity_shader_graph.cpp                                                    */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "unity_shader_graph.h"

#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/templates/hash_map.h"
#include "core/variant/dictionary.h"
#include "servers/rendering/shader_language.h"
#include "servers/rendering/shader_types.h"

namespace {

struct Graph {
	HashMap<String, Dictionary> objs;
	Dictionary root;
	HashMap<String, Dictionary> in_edge; // "node:slot" of an input -> {node, slot} of the output that feeds it.
};

struct Val {
	String e;
	int dim = 0; // 1 to 4, -1 a texture, 0 nothing.
};

struct Ctx {
	Graph *g = nullptr;
	String id;
	HashMap<String, Val> bindings; // Property object id -> what a sub graph's caller passes in.
};

static String type_of(const Dictionary &p_obj) {
	return String(p_obj.get("m_Type", "")).get_slicec('.', String(p_obj.get("m_Type", "")).get_slice_count(".") - 1);
}

// JSON::parse_string prints an error for every bad chunk; the graph files are read leniently and bad chunks are just skipped.
static Variant parse_silent(const String &p_text) {
	if (p_text.is_empty()) {
		return Variant();
	}
	JSON json;
	if (json.parse(p_text) != OK) {
		return Variant();
	}
	return json.get_data();
}

static Graph *load_graph(const String &p_path) {
	String text = FileAccess::get_file_as_string(p_path);
	if (text.is_empty()) {
		return nullptr;
	}
	text = text.replace("\r\n", "\n");
	Graph *g = memnew(Graph);
	const Vector<String> parts = text.split("\n\n{");
	for (int i = 0; i < parts.size(); i++) {
		const String blob = i == 0 ? parts[i] : "{" + parts[i];
		const String stripped = blob.strip_edges().trim_prefix(String::chr(0xFEFF));
		if (!stripped.begins_with("{")) {
			continue; // An empty chunk at the end or a byte order mark alone.
		}
		Variant v = parse_silent(stripped);
		if (v.get_type() != Variant::DICTIONARY) {
			continue;
		}
		Dictionary d = v;
		if (d.has("m_ObjectId")) {
			g->objs[String(d["m_ObjectId"])] = d;
		}
		if (type_of(d) == "GraphData") {
			g->root = d;
		}
	}
	if (g->root.is_empty()) {
		memdelete(g);
		return nullptr;
	}
	Array edges = g->root.get("m_Edges", Array());
	for (const Variant &ev : edges) {
		Dictionary e = ev;
		Dictionary in = e.get("m_InputSlot", Dictionary());
		Dictionary out = e.get("m_OutputSlot", Dictionary());
		const String key = String(Dictionary(in.get("m_Node", Dictionary())).get("m_Id", "")) + ":" + itos((int64_t)in.get("m_SlotId", 0));
		Dictionary src;
		src["node"] = String(Dictionary(out.get("m_Node", Dictionary())).get("m_Id", ""));
		src["slot"] = (int64_t)out.get("m_SlotId", 0);
		g->in_edge[key] = src;
	}
	return g;
}

static String swz(int p_n) {
	return String("xyzw").substr(0, p_n);
}

static String num(double p_v) {
	String s = String::num(p_v, 6);
	if (!s.contains(".") && !s.contains("e")) {
		s += ".0";
	}
	return s;
}

class Translator {
public:
	UnityShaderGraph::Result &res;
	String (*resolve)(const String &);
	HashMap<String, Val> cache;
	Vector<String> lines;
	int next_var = 0;
	bool failed = false;
	Vector<Ctx *> ctxs;
	HashMap<String, Graph *> sub_graphs;
	HashMap<String, String> uniform_of_prop; // "ctx-independent": property object id of the root graph -> uniform name.
	HashSet<String> uniform_names;
	int depth = 0;
	const HashSet<String> *keywords = nullptr;
	HashMap<String, String> helpers; // Function name -> source, written before fragment().

	void helper(const String &p_name, const String &p_code) {
		if (!helpers.has(p_name)) {
			helpers[p_name] = p_code;
		}
	}

	// A texture input nobody connected: the node's own default picture, or white.
	Val texture_default(Ctx &c, const String &p_node_id, const Dictionary &p_slot) {
		UnityShaderGraph::Uniform u;
		u.name = "t" + itos((int64_t)(c.id + "|" + p_node_id).hash());
		u.type = "sampler2D";
		Dictionary tex = p_slot.get("m_Texture", Dictionary());
		Variant ser = parse_silent(String(tex.get("m_SerializedTexture", "")));
		if (ser.get_type() == Variant::DICTIONARY) {
			u.default_texture_guid = String(Dictionary(Dictionary(ser).get("texture", Dictionary())).get("guid", ""));
		}
		bool known = false;
		for (const UnityShaderGraph::Uniform &e : res.uniforms) {
			known = known || e.name == u.name;
		}
		if (!known) {
			res.uniforms.push_back(u);
		}
		Val v;
		v.e = u.name;
		v.dim = -1;
		return v;
	}

	Translator(UnityShaderGraph::Result &r_res, String (*p_resolve)(const String &)) :
			res(r_res), resolve(p_resolve) {}
	~Translator() {
		for (Ctx *c : ctxs) {
			memdelete(c);
		}
		for (KeyValue<String, Graph *> &kv : sub_graphs) {
			if (kv.value) {
				memdelete(kv.value);
			}
		}
	}

	Val fail(const String &p_type) {
		failed = true;
		res.unsupported.insert(p_type);
		return Val();
	}

	Val var(const String &p_expr, int p_dim) {
		const String name = vformat("v%d", next_var++);
		const char *types[5] = { "float", "float", "vec2", "vec3", "vec4" };
		lines.push_back(vformat("\t%s %s = %s;", types[p_dim], name, p_expr));
		Val v;
		v.e = name;
		v.dim = p_dim;
		return v;
	}

	static Val trunc(const Val &p_v, int p_dim) {
		if (p_v.dim <= p_dim || p_v.dim <= 1) {
			return p_v;
		}
		Val r;
		r.e = "(" + p_v.e + ")." + swz(p_dim);
		r.dim = p_dim;
		return r;
	}
	static Val splat(const Val &p_v, int p_dim) {
		if (p_v.dim != 1 || p_dim <= 1) {
			return p_v;
		}
		Val r;
		r.e = vformat("vec%d(%s)", p_dim, p_v.e);
		r.dim = p_dim;
		return r;
	}
	// Unity's dynamic vectors: scalars stay, the other inputs are cut to the smallest vector size among them.
	static int common_dim(const Vector<Val> &p_vals) {
		int m = 0;
		for (const Val &v : p_vals) {
			if (v.dim > 1 && (m == 0 || v.dim < m)) {
				m = v.dim;
			}
		}
		return m == 0 ? 1 : m;
	}
	// Exactly p_dim components: a scalar is repeated, a longer vector cut, a shorter one padded with zeros.
	static String exact(const Val &p_v, int p_dim) {
		if (p_v.dim == p_dim) {
			return p_v.e;
		}
		if (p_dim == 1) {
			return "(" + p_v.e + ").x";
		}
		if (p_v.dim == 1) {
			return vformat("vec%d(%s)", p_dim, p_v.e);
		}
		if (p_v.dim > p_dim) {
			return "(" + p_v.e + ")." + swz(p_dim);
		}
		String parts = p_v.e;
		for (int i = p_v.dim; i < p_dim; i++) {
			parts += ", 0.0";
		}
		return vformat("vec%d(%s)", p_dim, parts);
	}
	// Unity's dynamic vector inputs: a vector is cut to the common size, a scalar is repeated (Godot's functions do not accept a mix of both).
	static Val to_dim(const Val &p_v, int p_dim) {
		Val r = p_v.dim == 1 ? p_v : trunc(p_v, p_dim);
		if (p_dim > 1 && r.dim == 1) {
			r = splat(r, p_dim);
		}
		return r;
	}

	Dictionary obj(Ctx &c, const String &p_id) {
		return c.g->objs.has(p_id) ? c.g->objs[p_id] : Dictionary();
	}

	Dictionary find_slot(Ctx &c, const Dictionary &p_node, bool p_input, const String &p_name, int64_t p_id = INT64_MIN) {
		Array slots = p_node.get("m_Slots", Array());
		for (const Variant &sv : slots) {
			Dictionary s = obj(c, String(Dictionary(sv).get("m_Id", "")));
			if (((int)(int64_t)s.get("m_SlotType", 0) == 0) != p_input) {
				continue;
			}
			if (p_id != INT64_MIN) {
				if ((int64_t)s.get("m_Id", 0) == p_id) {
					return s;
				}
				continue;
			}
			// The reference name ("LengthScale") or the display name ("Length Scale"), spaces and case ignored.
			const String want = p_name.replace(" ", "").to_lower();
			if (String(s.get("m_ShaderOutputName", "")).replace(" ", "").to_lower() == want || String(s.get("m_DisplayName", "")).replace(" ", "").to_lower() == want) {
				return s;
			}
		}
		return Dictionary();
	}

	bool needs_obj_pos = false;
	bool needs_world_pos = false;
	// Unity's Position node spaces: 0 object, 1 view, 2 world, 3 tangent, 4 absolute world. Object and world need a varying from the vertex stage.
	String position(int p_space) {
		if (p_space == 1) {
			return "VERTEX";
		}
		if (p_space == 2 || p_space == 4) {
			needs_world_pos = true;
			return "world_pos";
		}
		needs_obj_pos = true;
		return "obj_pos";
	}

	Val slot_default(const Dictionary &p_slot, const String &p_node_type) {
		const String t = type_of(p_slot);
		const Variant mv = p_slot.get("m_Value", Variant());
		auto comp = [&](const char *k) { return mv.get_type() == Variant::DICTIONARY ? (double)Dictionary(mv).get(k, 0.0) : 0.0; };
		Val v;
		if (t == "Vector1MaterialSlot" || t == "DynamicVectorMaterialSlot" || t == "DynamicValueMaterialSlot") {
			v.dim = 1;
			v.e = num(mv.get_type() == Variant::DICTIONARY ? comp("x") : (double)mv);
		} else if (t == "Vector2MaterialSlot") {
			v.dim = 2;
			v.e = vformat("vec2(%s, %s)", num(comp("x")), num(comp("y")));
		} else if (t == "Vector3MaterialSlot" || t == "ColorRGBMaterialSlot") {
			v.dim = 3;
			v.e = vformat("vec3(%s, %s, %s)", num(comp("x")), num(comp("y")), num(comp("z")));
		} else if (t == "Vector4MaterialSlot" || t == "ColorRGBAMaterialSlot") {
			v.dim = 4;
			v.e = vformat("vec4(%s, %s, %s, %s)", num(comp("x")), num(comp("y")), num(comp("z")), num(comp("w")));
		} else if (t == "BooleanMaterialSlot") {
			v.dim = 1;
			v.e = bool(mv) ? "1.0" : "0.0";
		} else if (t == "UVMaterialSlot") {
			v.dim = 2;
			v.e = "vec2(UV.x, 1.0 - UV.y)";
		} else if (t == "PositionMaterialSlot") {
			v.dim = 3;
			v.e = position((int)(int64_t)p_slot.get("m_Space", 0));
		} else if (t == "NormalMaterialSlot") {
			v.dim = 3;
			v.e = (int)(int64_t)p_slot.get("m_Space", 0) == 0 ? "NORMAL" : "normalize((INV_VIEW_MATRIX * vec4(NORMAL, 0.0)).xyz)";
			if ((int)(int64_t)p_slot.get("m_Space", 0) == 1) {
				v.e = "NORMAL"; // View space.
			}
		} else {
			return fail(p_node_type + " (input " + t.replace("MaterialSlot", "") + " not connected)");
		}
		return v;
	}

	Val input(Ctx &c, const String &p_node_id, const Dictionary &p_node, const String &p_name) {
		Dictionary s = find_slot(c, p_node, true, p_name);
		if (s.is_empty()) {
			return fail(type_of(p_node) + " (no input " + p_name + ")");
		}
		const String key = p_node_id + ":" + itos((int64_t)s.get("m_Id", 0));
		if (c.g->in_edge.has(key)) {
			Dictionary src = c.g->in_edge[key];
			return eval(c, String(src["node"]), (int64_t)src["slot"]);
		}
		if (type_of(s).begins_with("Texture2D")) {
			return texture_default(c, p_node_id, s);
		}
		return slot_default(s, type_of(p_node));
	}

	Val input_by_id(Ctx &c, const String &p_node_id, const Dictionary &p_node, int64_t p_slot_id) {
		Dictionary s = find_slot(c, p_node, true, "", p_slot_id);
		if (s.is_empty()) {
			return fail(type_of(p_node) + " (no input)");
		}
		const String key = p_node_id + ":" + itos(p_slot_id);
		if (c.g->in_edge.has(key)) {
			Dictionary src = c.g->in_edge[key];
			return eval(c, String(src["node"]), (int64_t)src["slot"]);
		}
		if (type_of(s).begins_with("Texture2D")) {
			return texture_default(c, p_node_id, s);
		}
		return slot_default(s, type_of(p_node));
	}

	Val property(Ctx &c, const String &p_prop_id) {
		if (c.bindings.has(p_prop_id)) {
			return c.bindings[p_prop_id];
		}
		Dictionary p = obj(c, p_prop_id);
		const String t = type_of(p);
		const String ref = String(p.get("m_OverrideReferenceName", "")).is_empty() ? String(p.get("m_DefaultReferenceName", "")) : String(p.get("m_OverrideReferenceName", ""));
		if (ref.is_empty()) {
			return fail("Property (unnamed)");
		}
		UnityShaderGraph::Uniform u;
		u.reference = ref;
		u.name = "p" + ref.replace(" ", "_");
		Variant val = p.get("m_Value", Variant());
		Val out;
		if (t == "Vector1ShaderProperty" || t == "BooleanShaderProperty") {
			u.type = "float";
			u.default_value = val.get_type() == Variant::DICTIONARY ? 0.0 : (double)val;
			out.dim = 1;
		} else if (t == "Vector2ShaderProperty" || t == "Vector3ShaderProperty" || t == "Vector4ShaderProperty") {
			const int n = t == "Vector2ShaderProperty" ? 2 : (t == "Vector3ShaderProperty" ? 3 : 4);
			Dictionary d = val.get_type() == Variant::DICTIONARY ? Dictionary(val) : Dictionary();
			u.type = vformat("vec%d", n);
			u.default_value = Vector4(d.get("x", 0.0), d.get("y", 0.0), d.get("z", 0.0), d.get("w", 0.0));
			out.dim = n;
		} else if (t == "ColorShaderProperty") {
			Dictionary d = val.get_type() == Variant::DICTIONARY ? Dictionary(val) : Dictionary();
			u.type = "color";
			u.default_value = Color(d.get("r", 1.0), d.get("g", 1.0), d.get("b", 1.0), d.get("a", 1.0));
			out.dim = 4;
		} else if (t == "Texture2DShaderProperty") {
			u.type = "sampler2D";
			Dictionary d = val.get_type() == Variant::DICTIONARY ? Dictionary(val) : Dictionary();
			Variant ser = parse_silent(String(d.get("m_SerializedTexture", "")));
			if (ser.get_type() == Variant::DICTIONARY) {
				u.default_texture_guid = String(Dictionary(Dictionary(ser).get("texture", Dictionary())).get("guid", ""));
			}
			out.dim = -1;
		} else {
			return fail(t.replace("ShaderProperty", "") + " property");
		}
		out.e = u.name;
		if (!uniform_names.has(u.name)) {
			uniform_names.insert(u.name);
			res.uniforms.push_back(u);
		}
		return out;
	}

	Val sub_graph(Ctx &c, const String &p_node_id, const Dictionary &p_node, int64_t p_slot_id) {
		Variant ser = parse_silent(String(p_node.get("m_SerializedSubGraph", "")));
		const String guid = ser.get_type() == Variant::DICTIONARY ? String(Dictionary(Dictionary(ser).get("subGraph", Dictionary())).get("guid", "")) : String();
		const String path = guid.is_empty() || !resolve ? String() : resolve(guid);
		if (path.is_empty() || depth > 6) {
			return fail("SubGraph (file not found)");
		}
		Graph *sg = nullptr;
		if (sub_graphs.has(path)) {
			sg = sub_graphs[path];
		} else {
			sg = load_graph(path);
			sub_graphs[path] = sg;
		}
		if (!sg) {
			return fail("SubGraph (file not readable)");
		}
		Ctx *child = memnew(Ctx);
		ctxs.push_back(child);
		child->g = sg;
		child->id = c.id + "/" + p_node_id;
		Array props = sg->root.get("m_Properties", Array());
		for (const Variant &pv : props) {
			const String pid = String(Dictionary(pv).get("m_Id", ""));
			Dictionary p = sg->objs.has(pid) ? sg->objs[pid] : Dictionary();
			const String ref = String(p.get("m_OverrideReferenceName", "")).is_empty() ? String(p.get("m_DefaultReferenceName", "")) : String(p.get("m_OverrideReferenceName", ""));
			// A property the node has no input for (the sub graph changed after the node was made) keeps its own default.
			if (find_slot(c, p_node, true, ref).is_empty()) {
				continue;
			}
			Val in = input(c, p_node_id, p_node, ref);
			if (failed) {
				return Val();
			}
			child->bindings[pid] = in;
		}
		Dictionary out_slot = find_slot(c, p_node, false, "", p_slot_id);
		Dictionary out_node = sg->objs.has(String(Dictionary(sg->root.get("m_OutputNode", Dictionary())).get("m_Id", ""))) ? sg->objs[String(Dictionary(sg->root.get("m_OutputNode", Dictionary())).get("m_Id", ""))] : Dictionary();
		if (out_node.is_empty() || out_slot.is_empty()) {
			return fail("SubGraph (no output)");
		}
		depth++;
		Val r = input_by_id(*child, String(out_node["m_ObjectId"]), out_node, p_slot_id);
		depth--;
		return r;
	}

	Val eval(Ctx &c, const String &p_node_id, int64_t p_slot_id) {
		const String ckey = c.id + "|" + p_node_id + ":" + itos(p_slot_id);
		if (cache.has(ckey)) {
			return cache[ckey];
		}
		Val r = eval_uncached(c, p_node_id, p_slot_id);
		if (!failed && r.dim > 0 && r.dim != -1 && !r.e.begins_with("v") && !r.e.begins_with("p")) {
			// Plain expressions are cheap; anything larger becomes a variable so that it is evaluated once.
		}
		if (!failed) {
			cache[ckey] = r;
		}
		return r;
	}

	Val eval_uncached(Ctx &c, const String &p_node_id, int64_t p_slot_id) {
		Dictionary n = obj(c, p_node_id);
		if (n.is_empty()) {
			return fail("(missing node)");
		}
		const String t = type_of(n);
		Dictionary out_slot = find_slot(c, n, false, "", p_slot_id);
		const String out_name = String(out_slot.get("m_ShaderOutputName", ""));
		auto in = [&](const char *name) { return input(c, p_node_id, n, name); };

		if (t == "PropertyNode") {
			return property(c, String(Dictionary(n.get("m_Property", Dictionary())).get("m_Id", "")));
		}
		if (t == "Vector1Node") {
			return in("X");
		}
		if (t == "Vector2Node" || t == "Vector3Node" || t == "Vector4Node") {
			const int dim = t == "Vector2Node" ? 2 : (t == "Vector3Node" ? 3 : 4);
			const char *names[4] = { "X", "Y", "Z", "W" };
			String parts;
			for (int i = 0; i < dim; i++) {
				Val v = in(names[i]);
				if (failed) {
					return Val();
				}
				parts += (i ? ", " : "") + trunc(v, 1).e;
			}
			return var(vformat("vec%d(%s)", dim, parts), dim);
		}
		if (t == "ColorNode") {
			Dictionary col = Dictionary(n.get("m_Color", Dictionary())).get("color", Dictionary());
			return var(vformat("vec4(%s, %s, %s, %s)", num(col.get("r", 1.0)), num(col.get("g", 1.0)), num(col.get("b", 1.0)), num(col.get("a", 1.0))), 4);
		}
		if (t == "UVNode") {
			if ((int)(int64_t)n.get("m_OutputChannel", 0) != 0) {
				return fail("UV (channel above 0)");
			}
			Val v;
			v.e = "vec2(UV.x, 1.0 - UV.y)";
			v.dim = 2;
			return v;
		}
		if (t == "VertexColorNode") {
			Val v;
			v.e = "COLOR";
			v.dim = 4;
			return v;
		}
		if (t == "TimeNode") {
			Val v;
			v.dim = 1;
			v.e = out_name == "Sine Time" ? "sin(TIME)" : (out_name == "Cosine Time" ? "cos(TIME)" : (out_name == "Time" ? "TIME" : "0.016"));
			return v;
		}
		if (t == "TilingAndOffsetNode") {
			Val uv = trunc(in("UV"), 2);
			Val tiling = trunc(in("Tiling"), 2);
			Val offset = trunc(in("Offset"), 2);
			if (failed) {
				return Val();
			}
			return var(vformat("%s * %s + %s", uv.e, tiling.e, offset.e), 2);
		}
		if (t == "SampleTexture2DNode") {
			if ((int)(int64_t)n.get("m_TextureType", 0) != 0) {
				return fail("SampleTexture2D (normal map type)");
			}
			Val tex = in("Texture");
			Val uv = trunc(in("UV"), 2);
			if (failed) {
				return Val();
			}
			if (tex.dim != -1) {
				return fail("SampleTexture2D (texture input)");
			}
			const String ckey2 = c.id + "|" + p_node_id + ":sample";
			Val whole;
			if (cache.has(ckey2)) {
				whole = cache[ckey2];
			} else {
				whole = var(vformat("texture(%s, vec2(%s.x, 1.0 - %s.y))", tex.e, uv.e, uv.e), 4);
				cache[ckey2] = whole;
			}
			if (out_name == "RGBA") {
				return whole;
			}
			Val comp;
			comp.dim = 1;
			comp.e = whole.e + (out_name == "R" ? ".r" : (out_name == "G" ? ".g" : (out_name == "B" ? ".b" : ".a")));
			return comp;
		}
		if (t == "SplitNode") {
			Val v = in("In");
			if (failed) {
				return Val();
			}
			Val comp;
			comp.dim = 1;
			const int idx = out_name == "R" ? 0 : (out_name == "G" ? 1 : (out_name == "B" ? 2 : 3));
			comp.e = v.dim == 1 ? v.e : "(" + v.e + ")." + swz(4).substr(idx, 1);
			if (v.dim > 1 && idx >= v.dim) {
				comp.e = "0.0";
			}
			return comp;
		}
		if (t == "CombineNode") {
			const char *names[4] = { "R", "G", "B", "A" };
			String parts[4];
			for (int i = 0; i < 4; i++) {
				Val v = in(names[i]);
				if (failed) {
					return Val();
				}
				parts[i] = trunc(v, 1).e;
			}
			if (out_name == "RGBA") {
				return var(vformat("vec4(%s, %s, %s, %s)", parts[0], parts[1], parts[2], parts[3]), 4);
			}
			if (out_name == "RGB") {
				return var(vformat("vec3(%s, %s, %s)", parts[0], parts[1], parts[2]), 3);
			}
			return var(vformat("vec2(%s, %s)", parts[0], parts[1]), 2);
		}
		if (t == "MultiplyNode" || t == "AddNode" || t == "SubtractNode" || t == "DivideNode" || t == "MaximumNode" || t == "MinimumNode" || t == "PowerNode") {
			Vector<Val> v;
			v.push_back(in("A"));
			v.push_back(in("B"));
			if (failed) {
				return Val();
			}
			const int d = common_dim(v);
			const Val a = to_dim(v[0], d);
			const Val b = to_dim(v[1], d);
			String expr;
			if (t == "MultiplyNode") {
				expr = a.e + " * " + b.e;
			} else if (t == "AddNode") {
				expr = a.e + " + " + b.e;
			} else if (t == "SubtractNode") {
				expr = a.e + " - " + b.e;
			} else if (t == "DivideNode") {
				expr = a.e + " / " + b.e;
			} else if (t == "MaximumNode") {
				expr = "max(" + a.e + ", " + b.e + ")";
			} else if (t == "MinimumNode") {
				expr = "min(" + a.e + ", " + b.e + ")";
			} else {
				expr = "pow(" + a.e + ", " + b.e + ")";
			}
			return var(expr, d);
		}
		if (t == "OneMinusNode" || t == "SaturateNode" || t == "FractionNode" || t == "AbsoluteNode" || t == "NegateNode" || t == "SineNode" || t == "CosineNode" || t == "FloorNode" || t == "CeilingNode" || t == "NormalizeNode") {
			Val v = in("In");
			if (failed) {
				return Val();
			}
			String expr;
			if (t == "OneMinusNode") {
				expr = "1.0 - " + v.e;
			} else if (t == "SaturateNode") {
				expr = "clamp(" + v.e + ", 0.0, 1.0)";
			} else if (t == "NegateNode") {
				expr = "-" + v.e;
			} else {
				const String fn = t == "FractionNode" ? "fract" : (t == "AbsoluteNode" ? "abs" : (t == "SineNode" ? "sin" : (t == "CosineNode" ? "cos" : (t == "FloorNode" ? "floor" : (t == "CeilingNode" ? "ceil" : "normalize")))));
				expr = fn + "(" + v.e + ")";
			}
			return var(expr, v.dim);
		}
		if (t == "LengthNode") {
			Val v = in("In");
			if (failed) {
				return Val();
			}
			return var(v.dim == 1 ? "abs(" + v.e + ")" : "length(" + v.e + ")", 1);
		}
		if (t == "LerpNode") {
			Vector<Val> v;
			v.push_back(in("A"));
			v.push_back(in("B"));
			v.push_back(in("T"));
			if (failed) {
				return Val();
			}
			const int d = common_dim(v);
			Val t2 = to_dim(v[2], d);
			return var(vformat("mix(%s, %s, %s)", to_dim(v[0], d).e, to_dim(v[1], d).e, t2.e), MAX(d, 1));
		}
		if (t == "StepNode") {
			Vector<Val> v;
			v.push_back(in("Edge"));
			v.push_back(in("In"));
			if (failed) {
				return Val();
			}
			const int d = common_dim(v);
			return var(vformat("step(%s, %s)", to_dim(v[0], d).e, to_dim(v[1], d).e), d);
		}
		if (t == "SmoothstepNode") {
			Vector<Val> v;
			v.push_back(in("Edge1"));
			v.push_back(in("Edge2"));
			v.push_back(in("In"));
			if (failed) {
				return Val();
			}
			const int d = common_dim(v);
			return var(vformat("smoothstep(%s, %s, %s)", to_dim(v[0], d).e, to_dim(v[1], d).e, to_dim(v[2], d).e), d);
		}
		if (t == "ClampNode") {
			Vector<Val> v;
			v.push_back(in("In"));
			v.push_back(in("Min"));
			v.push_back(in("Max"));
			if (failed) {
				return Val();
			}
			const int d = common_dim(v);
			return var(vformat("clamp(%s, %s, %s)", to_dim(v[0], d).e, to_dim(v[1], d).e, to_dim(v[2], d).e), d);
		}
		if (t == "BlendNode") {
			Vector<Val> v;
			v.push_back(in("Base"));
			v.push_back(in("Blend"));
			Val op = in("Opacity");
			if (failed) {
				return Val();
			}
			const int d = common_dim(v);
			const String b = to_dim(v[0], d).e;
			const String s = to_dim(v[1], d).e;
			String f;
			switch ((int)(int64_t)n.get("m_BlendMode", 0)) {
				case 1:
					f = vformat("min(%s, %s)", b, s);
					break;
				case 2:
					f = vformat("abs(%s - %s)", s, b);
					break;
				case 8:
					f = vformat("max(%s, %s)", s, b);
					break;
				case 10:
					f = vformat("%s + %s", b, s);
					break;
				case 13:
					f = vformat("%s * %s", b, s);
					break;
				case 15:
					f = vformat("mix(1.0 - 2.0 * (1.0 - %s) * (1.0 - %s), 2.0 * %s * %s, step(%s, 0.5))", b, s, b, s, b);
					break;
				case 17:
					f = vformat("1.0 - (1.0 - %s) * (1.0 - %s)", s, b);
					break;
				case 19:
					f = vformat("%s - %s", b, s);
					break;
				case 21:
					f = s;
					break;
				default:
					return fail(vformat("Blend (mode %d)", (int)(int64_t)n.get("m_BlendMode", 0)));
			}
			return var(vformat("mix(%s, %s, %s)", b, f, trunc(op, 1).e), d);
		}
		if (t == "PolarCoordinatesNode") {
			Val uv = trunc(in("UV"), 2);
			Val center = trunc(in("Center"), 2);
			Val rs = trunc(in("Radial Scale"), 1);
			Val ls = trunc(in("Length Scale"), 1);
			if (failed) {
				return Val();
			}
			return var(vformat("vec2(length(%s - %s) * 2.0 * %s, atan((%s - %s).x, (%s - %s).y) * 0.15915494 * %s)", exact(uv, 2), exact(center, 2), rs.e, exact(uv, 2), exact(center, 2), exact(uv, 2), exact(center, 2), ls.e), 2);
		}
		if (t == "PosterizeNode") {
			Vector<Val> v;
			v.push_back(in("In"));
			v.push_back(in("Steps"));
			if (failed) {
				return Val();
			}
			const int d = common_dim(v);
			return var(vformat("floor(%s / (1.0 / %s)) * (1.0 / %s)", to_dim(v[0], d).e, to_dim(v[1], d).e, to_dim(v[1], d).e), d);
		}
		if (t == "ModuloNode") {
			Vector<Val> v;
			v.push_back(in("A"));
			v.push_back(in("B"));
			if (failed) {
				return Val();
			}
			const int d = common_dim(v);
			// HLSL fmod keeps the sign of the dividend (truncation), unlike Godot's mod().
			return var(vformat("%s - %s * trunc(%s / %s)", to_dim(v[0], d).e, to_dim(v[1], d).e, to_dim(v[0], d).e, to_dim(v[1], d).e), d);
		}
		if (t == "RemapNode") {
			Val x = in("In");
			Val a = trunc(in("In Min Max"), 2);
			Val b = trunc(in("Out Min Max"), 2);
			if (failed) {
				return Val();
			}
			const String am = exact(a, 2);
			const String bm = exact(b, 2);
			return var(vformat("%s.x + (%s - %s.x) * (%s.y - %s.x) / (%s.y - %s.x)", bm, x.e, am, bm, bm, am, am), MAX(x.dim, 1));
		}
		if (t == "SaturationNode") {
			Val x = trunc(in("In"), 3);
			Val sat = trunc(in("Saturation"), 1);
			if (failed) {
				return Val();
			}
			const String c3 = exact(x, 3);
			return var(vformat("vec3(dot(%s, vec3(0.2126729, 0.7151522, 0.0721750))) + %s * (%s - vec3(dot(%s, vec3(0.2126729, 0.7151522, 0.0721750))))", c3, sat.e, c3, c3), 3);
		}
		if (t == "HueNode") {
			Val x = trunc(in("In"), 3);
			Val off = trunc(in("Offset"), 1);
			if (failed) {
				return Val();
			}
			helper("hue_shift", "vec3 hue_shift(vec3 c, float off) {\n\tvec4 K = vec4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0);\n\tvec4 P = mix(vec4(c.bg, K.wz), vec4(c.gb, K.xy), step(c.b, c.g));\n\tvec4 Q = mix(vec4(P.xyw, c.r), vec4(c.r, P.yzx), step(P.x, c.r));\n\tfloat D = Q.x - min(Q.w, Q.y);\n\tfloat eps = 1e-10;\n\tvec3 hsv = vec3(abs(Q.z + (Q.w - Q.y) / (6.0 * D + eps)), D / (Q.x + eps), Q.x);\n\tfloat h = hsv.x + off;\n\thsv.x = (h < 0.0) ? h + 1.0 : ((h > 1.0) ? h - 1.0 : h);\n\tvec3 P2 = abs(fract(hsv.xxx + K.xyz) * 6.0 - K.www);\n\treturn hsv.z * mix(K.xxx, clamp(P2 - K.xxx, 0.0, 1.0), hsv.y);\n}\n");
			const bool degrees = (int)(int64_t)n.get("m_HueMode", 0) == 0;
			return var(vformat("hue_shift(%s, %s)", exact(x, 3), degrees ? off.e + " / 360.0" : off.e), 3);
		}
		if (t == "FlipbookNode") {
			Val uv = trunc(in("UV"), 2);
			Val w = trunc(in("Width"), 1);
			Val h = trunc(in("Height"), 1);
			Val tile = trunc(in("Tile"), 1);
			String inv;
			if (!find_slot(c, n, true, "Invert").is_empty()) {
				inv = exact(trunc(in("Invert"), 2), 2);
			} else {
				inv = vformat("vec2(%s, %s)", bool(n.get("m_InvertX", false)) ? "1.0" : "0.0", bool(n.get("m_InvertY", false)) ? "1.0" : "0.0");
			}
			if (failed) {
				return Val();
			}
			Val wv = var(vformat("max(1.0, %s)", w.e), 1);
			Val hv = var(vformat("max(1.0, %s)", h.e), 1);
			Val tv = var(vformat("trunc(%s - %s * trunc(%s / (%s * %s)))", tile.e, wv.e + " * " + hv.e, tile.e, wv.e, hv.e), 1);
			Val count = var(vformat("vec2(1.0) / vec2(%s, %s)", wv.e, hv.e), 2);
			Val tile_y = var(vformat("abs(%s.y * %s - (floor(%s * %s.x) + %s.y))", inv, hv.e, tv.e, count.e, inv), 1);
			Val tile_x = var(vformat("abs(%s.x * %s - ((%s - %s * floor(%s * %s.x)) + %s.x))", inv, wv.e, tv.e, wv.e, tv.e, count.e, inv), 1);
			return var(vformat("(%s + vec2(%s, %s)) * %s", exact(uv, 2), tile_x.e, tile_y.e, count.e), 2);
		}
		if (t == "AndNode") {
			Val a = trunc(in("A"), 1);
			Val b = trunc(in("B"), 1);
			if (failed) {
				return Val();
			}
			return var(vformat("(%s > 0.5 && %s > 0.5) ? 1.0 : 0.0", a.e, b.e), 1);
		}
		if (t == "GradientNoiseNode") {
			Val uv = trunc(in("UV"), 2);
			Val scale = trunc(in("Scale"), 1);
			if (failed) {
				return Val();
			}
			helper("gradient_noise", "vec2 gradient_noise_dir(vec2 p) {\n\tp = mod(p, 289.0);\n\tfloat x = mod((34.0 * p.x + 1.0) * p.x, 289.0) + p.y;\n\tx = mod((34.0 * x + 1.0) * x, 289.0);\n\tx = fract(x / 41.0) * 2.0 - 1.0;\n\treturn normalize(vec2(x - floor(x + 0.5), abs(x) - 0.5));\n}\nfloat gradient_noise(vec2 p) {\n\tvec2 ip = floor(p);\n\tvec2 fp = fract(p);\n\tfloat d00 = dot(gradient_noise_dir(ip), fp);\n\tfloat d01 = dot(gradient_noise_dir(ip + vec2(0.0, 1.0)), fp - vec2(0.0, 1.0));\n\tfloat d10 = dot(gradient_noise_dir(ip + vec2(1.0, 0.0)), fp - vec2(1.0, 0.0));\n\tfloat d11 = dot(gradient_noise_dir(ip + vec2(1.0, 1.0)), fp - vec2(1.0, 1.0));\n\tfp = fp * fp * fp * (fp * (fp * 6.0 - 15.0) + 10.0);\n\treturn mix(mix(d00, d10, fp.x), mix(d01, d11, fp.x), fp.y);\n}\n");
			return var(vformat("gradient_noise(%s * %s) + 0.5", exact(uv, 2), scale.e), 1);
		}
		if (t == "Texture2DPropertiesNode") {
			Val tex = in("Texture");
			if (failed) {
				return Val();
			}
			if (tex.dim != -1) {
				return fail("Texture2DProperties (texture input)");
			}
			Val v;
			v.dim = 1;
			if (out_name == "Width") {
				v.e = vformat("float(textureSize(%s, 0).x)", tex.e);
			} else if (out_name == "Height") {
				v.e = vformat("float(textureSize(%s, 0).y)", tex.e);
			} else if (out_name == "Texel Width") {
				v.e = vformat("(1.0 / float(textureSize(%s, 0).x))", tex.e);
			} else {
				v.e = vformat("(1.0 / float(textureSize(%s, 0).y))", tex.e);
			}
			return v;
		}
		if (t == "PositionNode") {
			const int space = (int)(int64_t)n.get("m_Space", 0);
			if (space == 3) {
				return fail("Position (tangent space)");
			}
			Val v;
			v.dim = 3;
			v.e = position(space);
			return v;
		}
		if (t == "RoundNode") {
			Val x = in("In");
			if (failed) {
				return Val();
			}
			return var(vformat("round(%s)", x.e), MAX(x.dim, 1));
		}
		if (t == "TriangleWaveNode") {
			Val x = in("In");
			if (failed) {
				return Val();
			}
			return var(vformat("2.0 * abs(2.0 * (%s - floor(0.5 + %s))) - 1.0", x.e, x.e), MAX(x.dim, 1));
		}
		if (t == "KeywordNode") {
			// The keyword's default decides (a material's own keywords are not read): On/Off for a boolean keyword, the entry at the default index for an enum.
			Dictionary kw = obj(c, String(Dictionary(n.get("m_Keyword", Dictionary())).get("m_Id", "")));
			int value = (int)(int64_t)kw.get("m_Value", 0);
			if (keywords) {
				// The material's own switches: a boolean keyword is on if its reference name is listed; an enum keyword is "<name>_<entry>".
				const String ref = String(kw.get("m_OverrideReferenceName", "")).is_empty() ? String(kw.get("m_DefaultReferenceName", "")) : String(kw.get("m_OverrideReferenceName", ""));
				Array entries = kw.get("m_Entries", Array());
				if (entries.is_empty()) {
					value = keywords->has(ref) ? 1 : 0;
				} else {
					value = 0;
					for (int i = 0; i < entries.size(); i++) {
						Dictionary e = entries[i];
						if (keywords->has(ref + "_" + String(e.get("referenceName", "")).to_upper()) || keywords->has(ref + "_" + String(e.get("referenceName", "")))) {
							value = i;
							break;
						}
					}
				}
			}
			Array slots = n.get("m_Slots", Array());
			Vector<Dictionary> inputs;
			for (const Variant &sv : slots) {
				Dictionary sd = obj(c, String(Dictionary(sv).get("m_Id", "")));
				if ((int)(int64_t)sd.get("m_SlotType", 0) == 0) {
					inputs.push_back(sd);
				}
			}
			if (inputs.is_empty()) {
				return fail("Keyword (no inputs)");
			}
			Dictionary pick;
			if (inputs.size() == 2 && !find_slot(c, n, true, "On").is_empty()) {
				pick = find_slot(c, n, true, value != 0 ? "On" : "Off");
			} else {
				pick = inputs[CLAMP(value, 0, inputs.size() - 1)];
			}
			if (pick.is_empty()) {
				return fail("Keyword (input not found)");
			}
			return input_by_id(c, p_node_id, n, (int64_t)pick.get("m_Id", 0));
		}
		if (t == "TriplanarNode") {
			Val tex = in("Texture");
			Val pos = trunc(in("Position"), 3);
			Val normal = trunc(in("Normal"), 3);
			Val tile = trunc(in("Tile"), 1);
			Val blend = trunc(in("Blend"), 1);
			if (failed) {
				return Val();
			}
			if (tex.dim != -1) {
				return fail("Triplanar (texture input)");
			}
			Val w = var(vformat("pow(abs(%s), vec3(%s))", exact(normal, 3), blend.e), 3);
			Val wn = var(vformat("%s / (%s.x + %s.y + %s.z)", w.e, w.e, w.e, w.e), 3);
			Val p3 = var(vformat("%s * %s", exact(pos, 3), tile.e), 3);
			return var(vformat("texture(%s, vec2(%s.z, 1.0 - %s.y)) * %s.x + texture(%s, vec2(%s.x, 1.0 - %s.z)) * %s.y + texture(%s, vec2(%s.x, 1.0 - %s.y)) * %s.z", tex.e, p3.e, p3.e, wn.e, tex.e, p3.e, p3.e, wn.e, tex.e, p3.e, p3.e, wn.e), 4);
		}
		if (t == "SubGraphNode") {
			return sub_graph(c, p_node_id, n, p_slot_id);
		}
		if (t == "PreviewNode") {
			return in("In");
		}
		if (t == "RedirectNodeData") {
			Array slots = n.get("m_Slots", Array());
			for (const Variant &sv : slots) {
				Dictionary sd = obj(c, String(Dictionary(sv).get("m_Id", "")));
				if ((int)(int64_t)sd.get("m_SlotType", 0) == 0) {
					return input_by_id(c, p_node_id, n, (int64_t)sd.get("m_Id", 0));
				}
			}
			return fail("RedirectData");
		}
		if (t == "ColorspaceConversionNode") {
			// Colours and pictures are already linear here, so the usual RGB -> Linear conversion changes nothing.
			if ((int)(int64_t)n.get("m_ConversionFrom", 0) == 0 && (int)(int64_t)n.get("m_ConversionTo", 0) == 1) {
				return in("In");
			}
			return fail("ColorspaceConversion (other than RGB to Linear)");
		}
		if (t == "FresnelNode") {
			Dictionary ns = find_slot(c, n, true, "Normal");
			Dictionary vs = find_slot(c, n, true, "View Dir");
			if (vs.is_empty()) {
				vs = find_slot(c, n, true, "ViewDir");
			}
			const bool normal_wired = !ns.is_empty() && c.g->in_edge.has(p_node_id + ":" + itos((int64_t)ns.get("m_Id", 0)));
			const bool view_wired = !vs.is_empty() && c.g->in_edge.has(p_node_id + ":" + itos((int64_t)vs.get("m_Id", 0)));
			if (normal_wired || view_wired) {
				return fail("Fresnel (wired normal or view direction)");
			}
			Val power = in("Power");
			if (failed) {
				return Val();
			}
			return var(vformat("pow(1.0 - clamp(dot(NORMAL, VIEW), 0.0, 1.0), %s)", trunc(power, 1).e), 1);
		}
		if (t == "DotProductNode" || t == "DistanceNode") {
			Vector<Val> v;
			v.push_back(in("A"));
			v.push_back(in("B"));
			if (failed) {
				return Val();
			}
			const int d = common_dim(v);
			return var(vformat("%s(%s, %s)", t == "DotProductNode" ? "dot" : "distance", to_dim(v[0], d).e, to_dim(v[1], d).e), 1);
		}
		if (t == "ScreenPositionNode") {
			if ((int)(int64_t)n.get("m_ScreenSpaceType", 0) != 0) {
				return fail("ScreenPosition (not default)");
			}
			Val v;
			v.e = "vec4(SCREEN_UV, 0.0, 1.0)";
			v.dim = 4;
			return v;
		}
		if (t == "ComparisonNode") {
			Val a = trunc(in("A"), 1);
			Val b = trunc(in("B"), 1);
			if (failed) {
				return Val();
			}
			const char *ops[6] = { "==", "!=", "<", "<=", ">", ">=" };
			const int type = CLAMP((int)(int64_t)n.get("m_ComparisonType", 0), 0, 5);
			return var(vformat("(%s %s %s) ? 1.0 : 0.0", a.e, ops[type], b.e), 1);
		}
		if (t == "BranchNode") {
			Val pred = trunc(in("Predicate"), 1);
			Vector<Val> v;
			v.push_back(in("True"));
			v.push_back(in("False"));
			if (failed) {
				return Val();
			}
			const int d = common_dim(v);
			return var(vformat("(%s > 0.5) ? %s : %s", pred.e, to_dim(v[0], d).e, to_dim(v[1], d).e), d);
		}
		return fail(t.replace("Node", ""));
	}
};

} // namespace

UnityShaderGraph::Result UnityShaderGraph::translate(const String &p_path, String (*p_resolve_guid)(const String &), const HashSet<String> *p_keywords) {
	Result res;
	Graph *g = load_graph(p_path);
	if (!g) {
		res.unsupported.insert("(file not readable)");
		return res;
	}
	Translator tr(res, p_resolve_guid);
	tr.keywords = p_keywords;
	Ctx *root = memnew(Ctx);
	tr.ctxs.push_back(root);
	root->g = g;
	root->id = "root";

	Array nodes = g->root.get("m_Nodes", Array());
	for (const Variant &nv : nodes) {
		const String id = String(Dictionary(nv).get("m_Id", ""));
		if (g->objs.has(id)) {
			res.node_types.insert(type_of(g->objs[id]));
		}
	}
	// The target decides lighting, blending and culling.
	bool unlit = false;
	bool transparent = false;
	bool two_sided = false;
	bool alpha_clip = false;
	int alpha_mode = 0;
	Array targets = g->root.get("m_ActiveTargets", Array());
	for (const Variant &tv : targets) {
		Dictionary t = g->objs.has(String(Dictionary(tv).get("m_Id", ""))) ? g->objs[String(Dictionary(tv).get("m_Id", ""))] : Dictionary();
		transparent = (int)(int64_t)t.get("m_SurfaceType", 0) == 1;
		two_sided = bool(t.get("m_TwoSided", false));
		alpha_clip = bool(t.get("m_AlphaClip", false));
		alpha_mode = (int)(int64_t)t.get("m_AlphaMode", 0);
		Dictionary sub = g->objs.has(String(Dictionary(t.get("m_ActiveSubTarget", Dictionary())).get("m_Id", ""))) ? g->objs[String(Dictionary(t.get("m_ActiveSubTarget", Dictionary())).get("m_Id", ""))] : Dictionary();
		unlit = type_of(sub).contains("Unlit");
	}

	String assign;
	String alpha_expr;
	String clip_expr;
	Dictionary frag = g->root.get("m_FragmentContext", Dictionary());
	Array blocks = frag.get("m_Blocks", Array());
	for (const Variant &bv : blocks) {
		const String id = String(Dictionary(bv).get("m_Id", ""));
		Dictionary b = g->objs.has(id) ? g->objs[id] : Dictionary();
		const String name = String(b.get("m_Name", "")).get_slice(".", 1);
		Array slots = b.get("m_Slots", Array());
		if (slots.is_empty()) {
			continue;
		}
		Dictionary slot = g->objs.has(String(Dictionary(slots[0]).get("m_Id", ""))) ? g->objs[String(Dictionary(slots[0]).get("m_Id", ""))] : Dictionary();
		const bool connected = g->in_edge.has(id + ":" + itos((int64_t)slot.get("m_Id", 0)));
		if (name == "BaseColor" || name == "Alpha" || name == "Emission" || name == "Metallic" || name == "Smoothness" || name == "AlphaClipThreshold") {
			if (!connected && name != "BaseColor" && name != "Alpha" && name != "AlphaClipThreshold") {
				continue; // The block's own default is not worth a line.
			}
			Val v = tr.input_by_id(*root, id, b, (int64_t)slot.get("m_Id", 0));
			if (tr.failed) {
				continue;
			}
			if (name == "BaseColor") {
				assign += "\tALBEDO = " + Translator::exact(v, 3) + ";\n";
			} else if (name == "Alpha") {
				alpha_expr = Translator::exact(v, 1);
			} else if (name == "AlphaClipThreshold") {
				clip_expr = Translator::exact(v, 1);
			} else if (name == "Emission") {
				assign += "\tEMISSION = " + Translator::exact(v, 3) + ";\n";
			} else if (name == "Metallic") {
				assign += "\tMETALLIC = " + Translator::exact(v, 1) + ";\n";
			} else {
				assign += "\tROUGHNESS = 1.0 - " + Translator::exact(v, 1) + ";\n";
			}
		} else if (connected) {
			res.ignored.insert(name);
		}
	}
	if (tr.failed) {
		memdelete(g);
		return res;
	}
	Vector<String> modes;
	if (unlit) {
		modes.push_back("unshaded");
	}
	if (two_sided) {
		modes.push_back("cull_disabled");
	}
	if (transparent && alpha_mode == 2) {
		modes.push_back("blend_add");
	} else if (transparent && alpha_mode == 3) {
		modes.push_back("blend_mul");
	}
	String code = "shader_type spatial;\n";
	if (modes.size()) {
		code += "render_mode " + String(", ").join(modes) + ";\n";
	}
	for (const UnityShaderGraph::Uniform &u : res.uniforms) {
		if (u.type == "color") {
			code += "uniform vec4 " + u.name + " : source_color = vec4(1.0);\n";
		} else if (u.type == "sampler2D") {
			code += "uniform sampler2D " + u.name + " : source_color, hint_default_white, repeat_enable, filter_linear_mipmap;\n";
		} else {
			code += "uniform " + u.type + " " + u.name + ";\n";
		}
	}
	if (tr.needs_obj_pos) {
		code += "varying vec3 obj_pos;\n";
	}
	if (tr.needs_world_pos) {
		code += "varying vec3 world_pos;\n";
	}
	if (tr.needs_obj_pos || tr.needs_world_pos) {
		code += String("void vertex() {\n") + (tr.needs_obj_pos ? "\tobj_pos = VERTEX;\n" : "") + (tr.needs_world_pos ? "\tworld_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;\n" : "") + "}\n";
	}
	for (const KeyValue<String, String> &kv : tr.helpers) {
		code += kv.value;
	}
	code += "void fragment() {\n";
	for (const String &l : tr.lines) {
		code += l + "\n";
	}
	code += assign;
	if (!alpha_expr.is_empty() && (transparent || alpha_clip)) {
		if (transparent) {
			code += "\tALPHA = " + alpha_expr + ";\n";
		}
		if (alpha_clip && !clip_expr.is_empty()) {
			code += "\tif (" + alpha_expr + " < " + clip_expr + ") {\n\t\tdiscard;\n\t}\n";
		}
	}
	code += "}\n";
	res.code = code;
	res.ok = true;
	// Only a shader that compiles counts as translated: a generated function that Godot rejects would leave the material without a surface.
	if (ShaderTypes::get_singleton()) {
		ShaderLanguage parser;
		ShaderLanguage::ShaderCompileInfo info;
		info.functions = ShaderTypes::get_singleton()->get_functions(RSE::SHADER_SPATIAL);
		info.render_modes = ShaderTypes::get_singleton()->get_modes(RSE::SHADER_SPATIAL);
		info.shader_types = ShaderTypes::get_singleton()->get_types();
		if (parser.compile(code, info) != OK) {
			res.ok = false;
			const Vector<String> code_lines = code.split("\n");
			const int line = parser.get_error_line();
			res.compile_error = parser.get_error_text() + " in: " + (line >= 1 && line <= code_lines.size() ? code_lines[line - 1].strip_edges() : String());
			res.unsupported.insert("(generated shader does not compile)");
		}
	}
	memdelete(g);
	return res;
}
