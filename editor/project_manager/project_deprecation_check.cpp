/**************************************************************************/
/*  project_deprecation_check.cpp                                         */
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

#include "project_deprecation_check.h"

#include "core/doc_data.h"
#include "core/io/file_access.h"
#include "core/object/class_db.h"
#include "core/string/char_utils.h"
#include "core/string/translation_server.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "editor/doc/doc_data_compressed.gen.h"
#include "editor/doc/doc_tools.h"

String ProjectDeprecationCheck::strip_bbcode(const String &p_text) {
	String out;
	int i = 0;
	while (i < p_text.length()) {
		if (p_text[i] != '[') {
			out += p_text[i++];
			continue;
		}
		const int end = p_text.find_char(']', i);
		if (end < 0) {
			out += p_text.substr(i);
			break;
		}
		const String tag = p_text.substr(i + 1, end - i - 1);
		const int space = tag.find_char(' ');
		// "[member x]", "[method x]", "[code]x[/code]": keep what follows the tag name, drop the closing tags.
		if (space > 0 && !tag.begins_with("/")) {
			out += tag.substr(space + 1);
		}
		i = end + 1;
	}
	return out.strip_edges();
}

String ProjectDeprecationCheck::snake_to_pascal(const String &p_name) {
	String out;
	for (const String &part : p_name.split("_", false)) {
		// "2d" and "3d" become "2D" and "3D", as in the C# API.
		const bool is_dimension = part.length() >= 2 && part.ends_with("d") && part.substr(0, part.length() - 1).is_valid_int();
		for (int i = 0; i < part.length(); i++) {
			const char32_t c = part[i];
			const bool upper = (i == 0 && c >= 'a' && c <= 'z') || (is_dimension && i == part.length() - 1);
			out += String::chr(upper ? c - 32 : c);
		}
	}
	return out;
}

const Vector<ProjectDeprecationCheck::Member> &ProjectDeprecationCheck::get_deprecated_members() {
	static Vector<Member> members;
	static bool loaded = false;
	if (loaded) {
		return members;
	}
	loaded = true;

	DocTools docs;
	if (docs.load_compressed(_doc_data_compressed, _doc_data_compressed_size, _doc_data_uncompressed_size) != OK) {
		return members;
	}
	Vector<String> class_names;
	for (const KeyValue<String, DocData::ClassDoc> &kv : docs.class_list) {
		class_names.push_back(kv.key);
	}
	class_names.sort();
	for (const String &class_name : class_names) {
		const DocData::ClassDoc &doc = docs.class_list[class_name];
		for (const DocData::MethodDoc &method : doc.methods) {
			if (method.is_deprecated) {
				members.push_back({ class_name, method.name, "method", strip_bbcode(method.deprecated_message) });
			}
		}
		for (const DocData::MethodDoc &signal : doc.signals) {
			if (signal.is_deprecated) {
				members.push_back({ class_name, signal.name, "signal", strip_bbcode(signal.deprecated_message) });
			}
		}
		for (const DocData::PropertyDoc &property : doc.properties) {
			if (property.is_deprecated) {
				members.push_back({ class_name, property.name, "property", strip_bbcode(property.deprecated_message) });
			}
		}
		for (const DocData::ConstantDoc &constant : doc.constants) {
			if (constant.is_deprecated) {
				members.push_back({ class_name, constant.name, "constant", strip_bbcode(constant.deprecated_message) });
			}
		}
	}
	return members;
}

namespace {

struct Use {
	String file;
	int line = 0;
};

struct Finding {
	const ProjectDeprecationCheck::Member *member = nullptr;
	Vector<Use> uses;
};

bool _is_identifier_char(char32_t p_char) {
	return is_ascii_alphanumeric_char(p_char) || p_char == '_';
}

// True when p_class is p_ancestor or derives from it.
bool _derives_from(const StringName &p_class, const StringName &p_ancestor) {
	return p_class == p_ancestor || (ClassDB::class_exists(p_class) && ClassDB::is_parent_class(p_class, p_ancestor));
}

} // namespace

void ProjectDeprecationCheck::check(const Input &p_input, const Vector<Member> &p_members, Vector<ProjectCompatCheck::Finding> &r_findings) {
	if (p_members.is_empty()) {
		return;
	}

	// Lookup tables. GDScript uses the documented names, C# the PascalCase form of them.
	HashMap<String, Vector<int>> gd_names;
	HashMap<String, Vector<int>> cs_names;
	HashMap<String, Vector<int>> properties_by_class; // Class -> indices of deprecated properties.
	for (int i = 0; i < p_members.size(); i++) {
		const Member &member = p_members[i];
		gd_names[member.name].push_back(i);
		cs_names[member.kind == "constant" ? member.name : snake_to_pascal(member.name)].push_back(i);
		if (member.kind == "property") {
			properties_by_class[member.class_name].push_back(i);
		}
	}

	HashMap<int, Finding> found; // Member index -> uses.
	const auto add_use = [&](int p_member, const String &p_file, int p_line) {
		Finding &finding = found[p_member];
		finding.member = &p_members[p_member];
		for (const Use &use : finding.uses) {
			if (use.file == p_file) {
				return; // One entry per file is enough.
			}
		}
		finding.uses.push_back({ p_file, p_line });
	};

	// Scripts.
	for (const String &rel : p_input.scripts) {
		const String ext = rel.get_extension().to_lower();
		const bool is_cs = ext == "cs";
		Ref<FileAccess> file = FileAccess::open(p_input.project_path.path_join(rel), FileAccess::READ);
		if (file.is_null() || file->get_length() > MAX_SCRIPT_SIZE) {
			continue;
		}
		const String text = file->get_as_text();

		// Classes the file names, to decide whether a member name can belong to a deprecated one.
		HashSet<String> named_classes;
		String extends_class;
		{
			int i = 0;
			while (i < text.length()) {
				if (!_is_identifier_char(text[i])) {
					i++;
					continue;
				}
				int end = i;
				while (end < text.length() && _is_identifier_char(text[end])) {
					end++;
				}
				const String word = text.substr(i, end - i);
				if (is_ascii_upper_case(word[0]) && ClassDB::class_exists(word)) {
					named_classes.insert(word);
				}
				if (word == "extends" && extends_class.is_empty()) {
					int j = end;
					while (j < text.length() && (text[j] == ' ' || text[j] == '\t')) {
						j++;
					}
					int k = j;
					while (k < text.length() && _is_identifier_char(text[k])) {
						k++;
					}
					extends_class = text.substr(j, k - j);
				}
				i = end;
			}
		}
		if (!extends_class.is_empty() && ClassDB::class_exists(extends_class)) {
			named_classes.insert(extends_class);
		}
		const auto plausible = [&](const Member &p_member) {
			for (const String &named : named_classes) {
				if (_derives_from(named, p_member.class_name)) {
					return true;
				}
			}
			return false;
		};

		const HashMap<String, Vector<int>> &names = is_cs ? cs_names : gd_names;
		const Vector<String> lines = text.split("\n", true);
		for (int l = 0; l < lines.size(); l++) {
			const String &line = lines[l];
			const String trimmed = line.strip_edges(true, false);
			if (trimmed.begins_with(is_cs ? "//" : "#")) {
				continue;
			}
			int i = 0;
			while (i < line.length()) {
				if (!_is_identifier_char(line[i])) {
					i++;
					continue;
				}
				int end = i;
				while (end < line.length() && _is_identifier_char(line[end])) {
					end++;
				}
				const String word = line.substr(i, end - i);
				const bool after_dot = i > 0 && line[i - 1] == '.';
				// Class.CONSTANT: the class name stands in front of the dot.
				HashMap<String, Vector<int>>::ConstIterator it = names.find(word);
				if (it && (after_dot || (!is_cs && !extends_class.is_empty() && end < line.length() && line[end] == '('))) {
					for (int index : it->value) {
						const Member &member = p_members[index];
						if (member.kind == "constant") {
							if (after_dot && i >= member.class_name.length() + 1 && line.substr(i - member.class_name.length() - 1, member.class_name.length()) == member.class_name) {
								add_use(index, rel, l + 1);
							}
						} else if (plausible(member)) {
							// Without a dot only a call in a script that extends the class counts.
							if (after_dot || (end < line.length() && line[end] == '(')) {
								add_use(index, rel, l + 1);
							}
						}
					}
				}
				i = end;
			}
		}
	}

	// Text scenes and resources: property lines under a node or resource of a known type.
	for (const String &rel : p_input.text_resources) {
		Ref<FileAccess> file = FileAccess::open(p_input.project_path.path_join(rel), FileAccess::READ);
		if (file.is_null() || file->get_length() > MAX_SCRIPT_SIZE) {
			continue;
		}
		String current_class;
		int line_number = 0;
		while (!file->eof_reached()) {
			const String line = file->get_line();
			line_number++;
			if (line.begins_with("[")) {
				current_class = String();
				const int start = line.find(" type=\"");
				if (start >= 0) {
					const int from = start + 7;
					const int end = line.find_char('"', from);
					if (end > from) {
						current_class = line.substr(from, end - from);
					}
				}
				continue;
			}
			if (current_class.is_empty() || line.is_empty() || !_is_identifier_char(line[0])) {
				continue;
			}
			int end = 0;
			while (end < line.length() && _is_identifier_char(line[end])) {
				end++;
			}
			if (end >= line.length() || (line[end] != ' ' && line[end] != '/' && line[end] != '=')) {
				continue;
			}
			const String property = line.substr(0, end);
			for (const KeyValue<String, Vector<int>> &kv : properties_by_class) {
				if (!_derives_from(current_class, kv.key)) {
					continue;
				}
				for (int index : kv.value) {
					if (p_members[index].name == property) {
						add_use(index, rel, line_number);
					}
				}
			}
		}
	}

	// One finding per member, in the order of the class reference.
	Vector<int> order;
	for (const KeyValue<int, Finding> &kv : found) {
		order.push_back(kv.key);
	}
	order.sort();
	for (int index : order) {
		const Finding &finding = found[index];
		const Member &member = *finding.member;
		String places;
		for (int i = 0; i < finding.uses.size() && i < MAX_PLACES_SHOWN; i++) {
			places += (i ? ", " : "") + vformat("%s:%d", finding.uses[i].file, finding.uses[i].line);
		}
		if (finding.uses.size() > MAX_PLACES_SHOWN) {
			places += vformat(TTR(", +%d more files"), finding.uses.size() - MAX_PLACES_SHOWN);
		}
		String text = vformat(TTR("%s.%s (%s) is deprecated and may be used in %s."), member.class_name, member.name, member.kind, places);
		if (!member.message.is_empty()) {
			text += " " + member.message;
		}
		r_findings.push_back({ ProjectCompatCheck::SEVERITY_INFO, text });
	}
}
