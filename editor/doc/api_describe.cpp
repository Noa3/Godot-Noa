/**************************************************************************/
/*  api_describe.cpp                                                      */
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

#include "api_describe.h"

#include "core/config/engine.h"
#include "core/doc_data.h"
#include "core/io/json.h"
#include "core/os/os.h"
#include "core/templates/hash_set.h"
#include "editor/doc/doc_data_compressed.gen.h"
#include "editor/doc/doc_tools.h"

namespace {

// Removes the BBCode of the class reference so that the text reads as plain text.
String _plain(const String &p_text) {
	String out;
	int skip_depth = 0; // Inside [csharp]...[/csharp]: the agent writes GDScript.
	const int len = p_text.length();
	int i = 0;
	while (i < len) {
		const char32_t c = p_text[i];
		if (c != '[') {
			if (skip_depth == 0) {
				out += c;
			}
			i++;
			continue;
		}
		const int close = p_text.find_char(']', i);
		if (close < 0) {
			out += p_text.substr(i);
			break;
		}
		const String tag = p_text.substr(i + 1, close - i - 1);
		i = close + 1;
		if (tag == "csharp") {
			skip_depth++;
			continue;
		}
		if (tag == "/csharp") {
			skip_depth = MAX(0, skip_depth - 1);
			continue;
		}
		if (skip_depth > 0) {
			continue;
		}
		if (tag == "lb") {
			out += "[";
		} else if (tag == "rb") {
			out += "]";
		} else if (tag == "br") {
			out += "\n";
		} else if (tag == "*") {
			out += "\n- ";
		} else if (tag.begins_with("/") || tag == "b" || tag == "i" || tag == "u" || tag == "s" || tag == "code" || tag == "kbd" || tag == "center" || tag == "right" || tag == "fill" || tag == "ul" || tag == "ol" || tag == "gdscript" || tag == "codeblock" || tag == "codeblocks" || tag == "codeblock lang=gdscript" || tag == "codeblock lang=text" || tag.begins_with("url") || tag.begins_with("color") || tag.begins_with("font") || tag.begins_with("img") || tag.begins_with("lang") || tag.begins_with("codeblock")) {
			if (tag == "codeblock" || tag.begins_with("codeblock ") || tag == "gdscript") {
				out += "\n";
			}
		} else {
			// [param x], [member x], [method x], [Class] ...: keep the name.
			const int sp = tag.find_char(' ');
			out += sp >= 0 ? tag.substr(sp + 1) : tag;
		}
	}
	return out.strip_edges();
}

String _first_paragraph(const String &p_text) {
	const String plain = _plain(p_text);
	const int cut = plain.find("\n\n");
	return cut >= 0 ? plain.substr(0, cut).strip_edges() : plain;
}

String _first_sentence(const String &p_text) {
	const String para = _first_paragraph(p_text).replace("\n", " ");
	const int dot = para.find(". ");
	return dot >= 0 ? para.substr(0, dot + 1) : para;
}

String _type_of(const String &p_type, const String &p_enum) {
	if (!p_enum.is_empty()) {
		return p_enum;
	}
	return p_type.is_empty() ? "Variant" : p_type;
}

String _signature(const DocData::MethodDoc &p_method, bool p_with_return) {
	String args;
	for (int i = 0; i < p_method.arguments.size(); i++) {
		const DocData::ArgumentDoc &a = p_method.arguments[i];
		if (i > 0) {
			args += ", ";
		}
		args += a.name + ": " + _type_of(a.type, a.enumeration);
		if (!a.default_value.is_empty()) {
			args += " = " + a.default_value;
		}
	}
	if (p_method.qualifiers.contains("vararg")) {
		args += p_method.arguments.is_empty() ? "..." : ", ...";
	}
	String s;
	if (p_with_return) {
		s = (p_method.return_type.is_empty() ? String("void") : _type_of(p_method.return_type, p_method.return_enum)) + " ";
	}
	s += p_method.name + "(" + args + ")";
	if (p_method.qualifiers.contains("static")) {
		s = "static " + s;
	}
	if (p_method.qualifiers.contains("virtual")) {
		s = "virtual " + s;
	}
	return s;
}

String _property_line(const DocData::PropertyDoc &p_prop) {
	String s = p_prop.name + ": " + _type_of(p_prop.type, p_prop.enumeration);
	if (!p_prop.default_value.is_empty()) {
		s += " = " + p_prop.default_value;
	}
	return s;
}

String _flags(bool p_deprecated, bool p_experimental) {
	String s;
	if (p_deprecated) {
		s += " [deprecated]";
	}
	if (p_experimental) {
		s += " [experimental]";
	}
	return s;
}

int _distance(const String &p_a, const String &p_b) {
	const int n = p_a.length();
	const int m = p_b.length();
	Vector<int> prev;
	Vector<int> cur;
	prev.resize(m + 1);
	cur.resize(m + 1);
	for (int j = 0; j <= m; j++) {
		prev.write[j] = j;
	}
	for (int i = 1; i <= n; i++) {
		cur.write[0] = i;
		for (int j = 1; j <= m; j++) {
			const int cost = p_a[i - 1] == p_b[j - 1] ? 0 : 1;
			cur.write[j] = MIN(MIN(prev[j] + 1, cur[j - 1] + 1), prev[j - 1] + cost);
		}
		SWAP(prev, cur);
	}
	return prev[m];
}

// Enum names of a class: from the enum list and from the constants that name an enum.
Vector<String> _enum_names(const DocData::ClassDoc &p_class) {
	HashSet<String> seen;
	Vector<String> names;
	for (const KeyValue<String, DocData::EnumDoc> &E : p_class.enums) {
		if (seen.insert(E.key)) {
			names.push_back(E.key);
		}
	}
	for (const DocData::ConstantDoc &c : p_class.constants) {
		if (!c.enumeration.is_empty() && seen.insert(c.enumeration)) {
			names.push_back(c.enumeration);
		}
	}
	names.sort();
	return names;
}

struct Describer {
	DocTools doc;
	bool json = false;

	String find_class(const String &p_name) const {
		if (doc.class_list.has(p_name)) {
			return p_name;
		}
		for (const KeyValue<String, DocData::ClassDoc> &E : doc.class_list) {
			if (E.key.nocasecmp_to(p_name) == 0) {
				return E.key;
			}
		}
		return String();
	}

	Array inheritance_chain(const DocData::ClassDoc &p_class) const {
		Array chain;
		String parent = p_class.inherits;
		while (!parent.is_empty() && doc.class_list.has(parent)) {
			chain.push_back(parent);
			parent = doc.class_list[parent].inherits;
		}
		return chain;
	}

	static Dictionary method_dict(const DocData::MethodDoc &p_m) {
		Dictionary d;
		d["name"] = p_m.name;
		d["signature"] = _signature(p_m, true);
		d["return_type"] = p_m.return_type.is_empty() ? String("void") : _type_of(p_m.return_type, p_m.return_enum);
		Array args;
		for (const DocData::ArgumentDoc &a : p_m.arguments) {
			Dictionary ad;
			ad["name"] = a.name;
			ad["type"] = _type_of(a.type, a.enumeration);
			ad["default"] = a.default_value;
			args.push_back(ad);
		}
		d["arguments"] = args;
		d["qualifiers"] = p_m.qualifiers;
		d["description"] = _plain(p_m.description);
		d["deprecated"] = p_m.is_deprecated;
		d["experimental"] = p_m.is_experimental;
		return d;
	}

	static Dictionary property_dict(const DocData::PropertyDoc &p_p) {
		Dictionary d;
		d["name"] = p_p.name;
		d["type"] = _type_of(p_p.type, p_p.enumeration);
		d["default"] = p_p.default_value;
		d["setter"] = p_p.setter;
		d["getter"] = p_p.getter;
		d["description"] = _plain(p_p.description);
		d["deprecated"] = p_p.is_deprecated;
		d["experimental"] = p_p.is_experimental;
		return d;
	}

	static Dictionary constant_dict(const DocData::ConstantDoc &p_c) {
		Dictionary d;
		d["name"] = p_c.name;
		d["value"] = p_c.value;
		d["enum"] = p_c.enumeration;
		d["description"] = _plain(p_c.description);
		d["deprecated"] = p_c.is_deprecated;
		d["experimental"] = p_c.is_experimental;
		return d;
	}

	void emit(const Dictionary &p_dict, const String &p_text) const {
		if (json) {
			print_line(JSON::stringify(p_dict, "", true));
		} else {
			print_line(p_text);
		}
	}

	// One class: header, own members in one line each.
	void describe_class(const DocData::ClassDoc &p_class) const {
		Dictionary d;
		d["found"] = true;
		d["kind"] = "class";
		d["name"] = p_class.name;
		d["inherits"] = inheritance_chain(p_class);
		d["brief"] = _plain(p_class.brief_description);
		d["description"] = _first_paragraph(p_class.description);

		String t = p_class.name;
		Array chain = inheritance_chain(p_class);
		if (!chain.is_empty()) {
			t += "  (inherits ";
			for (int i = 0; i < chain.size(); i++) {
				t += String(chain[i]) + (i + 1 < chain.size() ? " < " : "");
			}
			t += ")";
		}
		t += _flags(p_class.is_deprecated, p_class.is_experimental);
		const String brief = _plain(p_class.brief_description);
		if (!brief.is_empty()) {
			t += "\n" + brief;
		}
		const String para = _first_paragraph(p_class.description);
		if (!para.is_empty() && para != brief) {
			t += "\n\n" + para;
		}

		Array props;
		Array methods;
		Array signals;
		Array consts;
		Array enums;
		String section;

		Vector<DocData::PropertyDoc> properties = p_class.properties;
		properties.sort();
		if (!properties.is_empty()) {
			section = "\n\nProperties:";
			for (const DocData::PropertyDoc &p : properties) {
				section += "\n  " + _property_line(p) + _flags(p.is_deprecated, p.is_experimental);
				props.push_back(property_dict(p));
			}
			t += section;
		}
		Vector<DocData::MethodDoc> ctors = p_class.constructors;
		if (!ctors.is_empty()) {
			t += "\n\nConstructors:";
			for (const DocData::MethodDoc &m : ctors) {
				DocData::MethodDoc c = m;
				c.name = p_class.name;
				t += "\n  " + _signature(c, false);
			}
		}
		Vector<DocData::MethodDoc> meths = p_class.methods;
		meths.sort();
		if (!meths.is_empty()) {
			t += "\n\nMethods:";
			for (const DocData::MethodDoc &m : meths) {
				t += "\n  " + _signature(m, true) + _flags(m.is_deprecated, m.is_experimental);
				methods.push_back(method_dict(m));
			}
		}
		if (!p_class.signals.is_empty()) {
			t += "\n\nSignals:";
			for (const DocData::MethodDoc &m : p_class.signals) {
				t += "\n  " + _signature(m, false);
				signals.push_back(method_dict(m));
			}
		}
		const Vector<String> enum_names = _enum_names(p_class);
		if (!enum_names.is_empty()) {
			t += "\n\nEnums:";
			const Vector<String> &names = enum_names;
			for (const String &n : names) {
				String values;
				for (const DocData::ConstantDoc &c : p_class.constants) {
					if (c.enumeration == n) {
						values += (values.is_empty() ? "" : ", ") + c.name + "=" + c.value;
					}
				}
				t += "\n  " + n + ": " + values;
				Dictionary ed;
				ed["name"] = n;
				ed["values"] = values;
				enums.push_back(ed);
			}
		}
		bool plain_header = false;
		for (const DocData::ConstantDoc &c : p_class.constants) {
			if (!c.enumeration.is_empty()) {
				continue;
			}
			if (!plain_header) {
				t += "\n\nConstants:";
				plain_header = true;
			}
			t += "\n  " + c.name + " = " + c.value;
			consts.push_back(constant_dict(c));
		}
		t += "\n\nOnly the members of " + p_class.name + " itself are listed. Details: godotn --describe " + p_class.name + ".<member>";
		d["properties"] = props;
		d["methods"] = methods;
		d["signals"] = signals;
		d["enums"] = enums;
		d["constants"] = consts;
		emit(d, t);
	}

	// A member of a class or of one of its parents: full text.
	bool describe_member(const DocData::ClassDoc &p_class, const String &p_member) const {
		const DocData::ClassDoc *c = &p_class;
		while (c) {
			Dictionary d;
			d["found"] = true;
			d["class"] = c->name;
			d["queried_class"] = p_class.name;
			String t;
			const String where = c->name == p_class.name ? String() : " (inherited from " + c->name + ")";
			for (const DocData::PropertyDoc &p : c->properties) {
				if (p.name == p_member) {
					d["kind"] = "property";
					d["member"] = property_dict(p);
					t = p_class.name + "." + p.name + "  [property]" + where + _flags(p.is_deprecated, p.is_experimental) + "\n  " + _property_line(p);
					if (!p.setter.is_empty() || !p.getter.is_empty()) {
						t += "\n  setter: " + (p.setter.is_empty() ? String("-") : p.setter) + "  getter: " + (p.getter.is_empty() ? String("-") : p.getter);
					}
					if (!p.description.is_empty()) {
						t += "\n\n" + _plain(p.description);
					}
					emit(d, t);
					return true;
				}
			}
			const Vector<DocData::MethodDoc> *lists[4] = { &c->methods, &c->signals, &c->constructors, &c->annotations };
			const char *kinds[4] = { "method", "signal", "constructor", "annotation" };
			for (int k = 0; k < 4; k++) {
				for (const DocData::MethodDoc &m : *lists[k]) {
					const String name = k == 2 ? c->name : m.name;
					if (name == p_member) {
						DocData::MethodDoc copy = m;
						copy.name = name;
						d["kind"] = kinds[k];
						d["member"] = method_dict(copy);
						t = p_class.name + "." + p_member + "  [" + kinds[k] + "]" + where + _flags(m.is_deprecated, m.is_experimental) + "\n  " + _signature(copy, k != 1 && k != 3);
						if (!m.description.is_empty()) {
							t += "\n\n" + _plain(m.description);
						}
						// A method can be overloaded (constructors): show every variant.
						emit(d, t);
						return true;
					}
				}
			}
			for (const DocData::ConstantDoc &k : c->constants) {
				if (k.name == p_member) {
					d["kind"] = "constant";
					d["member"] = constant_dict(k);
					t = p_class.name + "." + k.name + "  [constant]" + where + "\n  " + k.name + " = " + k.value + (k.enumeration.is_empty() ? String() : "  (enum " + k.enumeration + ")");
					if (!k.description.is_empty()) {
						t += "\n\n" + _plain(k.description);
					}
					emit(d, t);
					return true;
				}
			}
			if (_enum_names(*c).has(p_member)) {
				d["kind"] = "enum";
				Array values;
				t = p_class.name + "." + p_member + "  [enum]" + where;
				for (const DocData::ConstantDoc &k : c->constants) {
					if (k.enumeration == p_member) {
						t += "\n  " + k.name + " = " + k.value + (k.description.is_empty() ? String() : "  " + _first_sentence(k.description));
						values.push_back(constant_dict(k));
					}
				}
				d["values"] = values;
				emit(d, t);
				return true;
			}
			c = c->inherits.is_empty() || !doc.class_list.has(c->inherits) ? nullptr : &doc.class_list[c->inherits];
		}
		return false;
	}

	struct Hit {
		String path;
		String line;
		String brief;
	};

	void collect_member_hits(const String &p_name, bool p_exact, Vector<Hit> &r_hits) const {
		const String lower = p_name.to_lower();
		for (const KeyValue<String, DocData::ClassDoc> &E : doc.class_list) {
			const DocData::ClassDoc &c = E.value;
			auto match = [&](const String &p_member) {
				return p_exact ? p_member.nocasecmp_to(p_name) == 0 : p_member.to_lower().contains(lower);
			};
			for (const DocData::MethodDoc &m : c.methods) {
				if (match(m.name)) {
					r_hits.push_back({ c.name + "." + m.name, _signature(m, true), _first_sentence(m.description) });
				}
			}
			for (const DocData::PropertyDoc &p : c.properties) {
				if (match(p.name)) {
					r_hits.push_back({ c.name + "." + p.name, _property_line(p), _first_sentence(p.description) });
				}
			}
			for (const DocData::MethodDoc &s : c.signals) {
				if (match(s.name)) {
					r_hits.push_back({ c.name + "." + s.name, "signal " + _signature(s, false), _first_sentence(s.description) });
				}
			}
			for (const DocData::ConstantDoc &k : c.constants) {
				if (match(k.name)) {
					r_hits.push_back({ c.name + "." + k.name, k.name + " = " + k.value, String() });
				}
			}
			for (const String &en : _enum_names(c)) {
				if (match(en)) {
					r_hits.push_back({ c.name + "." + en, "enum " + en, String() });
				}
			}
		}
		r_hits.sort_custom<HitLess>();
	}

	struct HitLess {
		bool operator()(const Hit &p_a, const Hit &p_b) const {
			return p_a.path < p_b.path;
		}
	};

	void print_hits(const String &p_query, const Vector<Hit> &p_hits, bool p_found, const String &p_title) const {
		Dictionary d;
		d["found"] = p_found;
		d["kind"] = "search";
		d["query"] = p_query;
		Array arr;
		String t = p_title;
		const int limit = 25;
		for (int i = 0; i < p_hits.size() && i < limit; i++) {
			Dictionary h;
			h["path"] = p_hits[i].path;
			h["signature"] = p_hits[i].line;
			h["brief"] = p_hits[i].brief;
			arr.push_back(h);
			t += "\n  " + p_hits[i].path + "  " + p_hits[i].line;
			if (!p_hits[i].brief.is_empty()) {
				t += "\n      " + p_hits[i].brief;
			}
		}
		if (p_hits.size() > limit) {
			t += vformat("\n  ... and %d more", p_hits.size() - limit);
		}
		d["matches"] = arr;
		emit(d, t);
	}

	int run(const String &p_query) const {
		String cls_name = p_query;
		String member;
		const int dot = p_query.find_char('.');
		if (dot > 0) {
			cls_name = p_query.substr(0, dot);
			member = p_query.substr(dot + 1);
		}

		const String cls = find_class(cls_name);
		if (!cls.is_empty()) {
			const DocData::ClassDoc &c = doc.class_list[cls];
			if (member.is_empty()) {
				describe_class(c);
				return EXIT_SUCCESS;
			}
			if (describe_member(c, member)) {
				return EXIT_SUCCESS;
			}
			// The class exists, the member does not: suggest the nearest member names of this class and its parents.
			Vector<Hit> near;
			const DocData::ClassDoc *cur = &c;
			while (cur) {
				for (const DocData::PropertyDoc &p : cur->properties) {
					if (_distance(p.name.to_lower(), member.to_lower()) <= 2 || p.name.to_lower().contains(member.to_lower())) {
						near.push_back({ c.name + "." + p.name, _property_line(p), String() });
					}
				}
				for (const DocData::MethodDoc &m : cur->methods) {
					if (_distance(m.name.to_lower(), member.to_lower()) <= 2 || m.name.to_lower().contains(member.to_lower())) {
						near.push_back({ c.name + "." + m.name, _signature(m, true), String() });
					}
				}
				for (const DocData::MethodDoc &m : cur->signals) {
					if (_distance(m.name.to_lower(), member.to_lower()) <= 2 || m.name.to_lower().contains(member.to_lower())) {
						near.push_back({ c.name + "." + m.name, "signal " + _signature(m, false), String() });
					}
				}
				cur = cur->inherits.is_empty() || !doc.class_list.has(cur->inherits) ? nullptr : &doc.class_list[cur->inherits];
			}
			print_hits(p_query, near, false, vformat("No member '%s' in %s or its parents.%s", member, c.name, near.is_empty() ? String() : " Did you mean:"));
			return EXIT_FAILURE;
		}

		// Not a class: a member name (print, lerp, look_at, ...) or an enum, in any class.
		Vector<Hit> exact;
		collect_member_hits(p_query, true, exact);
		if (!exact.is_empty()) {
			print_hits(p_query, exact, true, vformat("'%s' is a member of %d class(es):", p_query, exact.size()));
			return EXIT_SUCCESS;
		}

		// Nothing exact: classes and members that look like the query.
		Vector<Hit> like;
		const String lower = p_query.to_lower();
		for (const KeyValue<String, DocData::ClassDoc> &E : doc.class_list) {
			if (E.key.to_lower().contains(lower) || _distance(E.key.to_lower(), lower) <= 2) {
				like.push_back({ E.key, "class", _first_sentence(E.value.brief_description) });
			}
		}
		like.sort_custom<HitLess>();
		Vector<Hit> members;
		if (p_query.length() >= 3) {
			collect_member_hits(p_query, false, members);
		}
		for (int i = 0; i < members.size() && like.size() < 25; i++) {
			like.push_back(members[i]);
		}
		print_hits(p_query, like, false, vformat("Nothing named '%s'.%s", p_query, like.is_empty() ? String() : " Similar names:"));
		return EXIT_FAILURE;
	}
};

} // namespace

int ApiDescribe::run(const String &p_query, bool p_json) {
	if (p_query.strip_edges().is_empty() || p_query.begins_with("-")) {
		print_line("--describe needs a name: godotn --describe Node3D | Node3D.look_at | look_at | Node.ProcessMode  [--describe-json]");
		return EXIT_FAILURE;
	}
	// Editor classes and editor-only members belong to the reference too.
	Engine::get_singleton()->set_editor_hint(true);

	Describer describer;
	describer.json = p_json;
	describer.doc.generate();
	DocTools compressed;
	compressed.load_compressed(_doc_data_compressed, _doc_data_compressed_size, _doc_data_uncompressed_size);
	describer.doc.merge_from(compressed);
	return describer.run(p_query.strip_edges());
}
