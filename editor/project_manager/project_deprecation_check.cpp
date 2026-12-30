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

void _skip_spaces(const String &p_text, int &r_index) {
	while (r_index < p_text.length() && (p_text[r_index] == ' ' || p_text[r_index] == '\t')) {
		r_index++;
	}
}

// Reads the identifier at r_index and moves behind it.
String _read_word(const String &p_text, int &r_index) {
	const int start = r_index;
	while (r_index < p_text.length() && _is_identifier_char(p_text[r_index])) {
		r_index++;
	}
	return p_text.substr(start, r_index - start);
}

// Position of a whole word, or -1.
int _find_word(const String &p_text, const String &p_word, int p_from) {
	int at = p_text.find(p_word, p_from);
	while (at >= 0) {
		const bool left_ok = at == 0 || !_is_identifier_char(p_text[at - 1]);
		const int right = at + p_word.length();
		const bool right_ok = right >= p_text.length() || !_is_identifier_char(p_text[right]);
		if (left_ok && right_ok) {
			return at;
		}
		at = p_text.find(p_word, at + 1);
	}
	return -1;
}

// The source with the text of strings and comments replaced by spaces (new lines and positions stay), so that
// names inside them are never found. GDScript: "#" comments and """ / ' ' ' blocks. C#: "//" and "/* */".
String _blank_strings_and_comments(const String &p_text, bool p_is_cs) {
	String out;
	const int length = p_text.length();
	char32_t quote = 0; // The quote that closes the current string.
	bool triple = false;
	bool line_comment = false;
	bool block_comment = false;
	for (int i = 0; i < length; i++) {
		const char32_t c = p_text[i];
		const char32_t next = i + 1 < length ? p_text[i + 1] : 0;
		if (c == '\n') {
			out += c;
			line_comment = false;
			if (quote && !triple) {
				quote = 0; // An unclosed single-line string ends with the line.
			}
			continue;
		}
		if (line_comment || block_comment || quote) {
			if (block_comment && c == '*' && next == '/') {
				out += "  ";
				i++;
				block_comment = false;
				continue;
			}
			if (quote) {
				if (c == '\\' && next != '\n') {
					out += "  ";
					i++;
					continue;
				}
				if (c == quote) {
					if (triple) {
						if (next == quote && i + 2 < length && p_text[i + 2] == quote) {
							out += "   ";
							i += 2;
							quote = 0;
							triple = false;
							continue;
						}
					} else {
						out += ' ';
						quote = 0;
						continue;
					}
				}
			}
			out += ' ';
			continue;
		}
		if ((!p_is_cs && c == '#') || (p_is_cs && c == '/' && next == '/')) {
			line_comment = true;
			out += ' ';
			continue;
		}
		if (p_is_cs && c == '/' && next == '*') {
			block_comment = true;
			out += ' ';
			continue;
		}
		if (c == '"' || (!p_is_cs && c == '\'')) {
			quote = c;
			triple = !p_is_cs && next == c && i + 2 < length && p_text[i + 2] == c;
			if (triple) {
				out += "   ";
				i += 2;
			} else {
				out += ' ';
			}
			continue;
		}
		out += c;
	}
	return out;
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

	// What each script extends, to find the engine class behind a chain of the project's own classes.
	HashMap<String, String> extends_of_path; // Project-relative path -> extends target.
	HashMap<String, String> extends_of_name; // class_name / C# class name -> extends target.
	HashMap<String, String> source_by_path; // Blanked source of every script, filled in the first pass.
	for (const String &rel : p_input.scripts) {
		const bool is_cs = rel.get_extension().to_lower() == "cs";
		Ref<FileAccess> file = FileAccess::open(p_input.project_path.path_join(rel), FileAccess::READ);
		if (file.is_null() || file->get_length() > MAX_SCRIPT_SIZE) {
			continue;
		}
		const String code = _blank_strings_and_comments(file->get_as_text(), is_cs);
		source_by_path[rel] = code;

		String class_name;
		String extends_target;
		if (is_cs) {
			// First "class Name : Base".
			const int at = _find_word(code, "class", 0);
			if (at >= 0) {
				int i = at + 5;
				_skip_spaces(code, i);
				const String name = _read_word(code, i);
				_skip_spaces(code, i);
				if (i < code.length() && code[i] == ':') {
					i++;
					_skip_spaces(code, i);
					class_name = name;
					extends_target = _read_word(code, i);
				}
			}
		} else {
			for (const String &line : code.split("\n", true)) {
				int i = 0;
				if (line.begins_with("class_name ")) {
					i = 11;
					_skip_spaces(line, i);
					class_name = _read_word(line, i);
					_skip_spaces(line, i);
				}
				if (line.substr(i).begins_with("extends ")) {
					i += 8;
					_skip_spaces(line, i);
					// A path was blanked with its quotes, so nothing is left to read: take it from the original text.
					extends_target = _read_word(line, i);
					if (extends_target.is_empty()) {
						extends_target = "?path";
					}
					break;
				}
			}
			// A path after "extends" needs the unblanked text.
			if (extends_target == "?path") {
				extends_target = String();
				for (const String &line : file->get_as_text().split("\n", true)) {
					if (line.begins_with("extends ") || line.contains(" extends \"")) {
						const int q = line.find_char('"');
						const int q2 = q >= 0 ? line.find_char('"', q + 1) : -1;
						if (q >= 0 && q2 > q) {
							extends_target = line.substr(q + 1, q2 - q - 1);
						}
						break;
					}
				}
			}
		}
		extends_of_path[rel] = extends_target;
		if (!class_name.is_empty()) {
			extends_of_name[class_name] = extends_target;
		}
	}

	// The engine class a script derives from, or an empty string when the chain leaves the project or is unknown.
	const auto native_base = [&](const String &p_rel) {
		String target = extends_of_path.has(p_rel) ? extends_of_path[p_rel] : String();
		for (int depth = 0; depth < 16 && !target.is_empty(); depth++) {
			if (ClassDB::class_exists(target)) {
				return target;
			}
			if (extends_of_name.has(target)) {
				target = extends_of_name[target];
			} else if (target.begins_with("res://") && extends_of_path.has(target.trim_prefix("res://"))) {
				target = extends_of_path[target.trim_prefix("res://")];
			} else {
				break;
			}
		}
		return String();
	};

	// Scripts.
	for (const String &rel : p_input.scripts) {
		if (!source_by_path.has(rel)) {
			continue;
		}
		const bool is_cs = rel.get_extension().to_lower() == "cs";
		const String &code = source_by_path[rel];
		const String base_class = native_base(rel);

		// Classes the file names, to decide whether a member name can belong to a deprecated one.
		HashSet<String> named_classes;
		if (!base_class.is_empty()) {
			named_classes.insert(base_class);
		}
		// Names the file declares itself (variables, parameters, signals...): a bare use of one of them is the script's
		// own, not an inherited member. A "func" is not counted: defining a deprecated virtual method is a use of it.
		HashSet<String> declared;
		const Vector<String> lines = code.split("\n", true);
		for (const String &line : lines) {
			String previous;
			int previous_end = 0;
			int i = 0;
			while (i < line.length()) {
				if (!_is_identifier_char(line[i])) {
					i++;
					continue;
				}
				const int word_start = i;
				const String word = _read_word(line, i);
				if (is_ascii_upper_case(word[0]) && ClassDB::class_exists(word)) {
					named_classes.insert(word);
				}
				// C#: "Type Name" (only spaces between) declares Name, except after keywords that take an expression.
				if (is_cs && !previous.is_empty() && previous != "return" && previous != "new" && previous != "throw" && previous != "await" && previous != "in" && previous != "is" && previous != "as" && previous != "case" && previous != "else" && previous != "using") {
					bool only_spaces = true;
					for (int k = previous_end; k < word_start; k++) {
						if (line[k] != ' ' && line[k] != '\t') {
							only_spaces = false;
						}
					}
					if (only_spaces) {
						declared.insert(word);
					}
				}
				if (!is_cs && (previous == "var" || previous == "const" || previous == "signal" || previous == "enum" || previous == "class" || previous == "for")) {
					declared.insert(word);
				}
				previous = word;
				previous_end = i;
			}
			if (!is_cs) {
				const String trimmed = line.strip_edges(true, false);
				if (trimmed.begins_with("func ") || trimmed.begins_with("static func ")) {
					const int open = line.find_char('(');
					const int close = line.rfind_char(')');
					if (open >= 0 && close > open) {
						int j = open + 1;
						while (j < close) {
							if (_is_identifier_char(line[j])) {
								declared.insert(_read_word(line, j));
							} else {
								j++;
							}
						}
					}
				}
			}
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
		for (int l = 0; l < lines.size(); l++) {
			const String &line = lines[l];
			int i = 0;
			while (i < line.length()) {
				if (!_is_identifier_char(line[i])) {
					i++;
					continue;
				}
				const int start = i;
				const String word = _read_word(line, i);
				const int end = i;
				HashMap<String, Vector<int>>::ConstIterator it = names.find(word);
				if (!it) {
					continue;
				}
				// What stands before and after the name.
				int before = start - 1;
				while (before >= 0 && (line[before] == ' ' || line[before] == '\t')) {
					before--;
				}
				const bool after_dot = start > 0 && line[start - 1] == '.';
				const char32_t previous_char = before >= 0 ? line[before] : 0;
				int after = end;
				while (after < line.length() && (line[after] == ' ' || line[after] == '\t')) {
					after++;
				}
				const char32_t next_char = after < line.length() ? line[after] : 0;
				// In C# a type or "new" in front means a declaration.
				const bool declaration_like = is_cs && (_is_identifier_char(previous_char) || previous_char == '>');

				for (int index : it->value) {
					const Member &member = p_members[index];
					if (member.kind == "constant") {
						if (is_cs) {
							continue;
						}
						if (after_dot) {
							// Class.CONSTANT: the class name stands in front of the dot.
							const int class_length = member.class_name.length();
							if (start >= class_length + 1 && line.substr(start - class_length - 1, class_length) == member.class_name) {
								add_use(index, rel, l + 1);
							}
						} else if (!declared.has(word) && plausible(member)) {
							add_use(index, rel, l + 1);
						}
						continue;
					}
					if (after_dot) {
						if (plausible(member)) {
							add_use(index, rel, l + 1);
						}
						continue;
					}
					// Bare name: it must be an inherited member of the script's own base class.
					if (base_class.is_empty() || declared.has(word) || declaration_like || !_derives_from(base_class, member.class_name)) {
						continue;
					}
					const bool is_call = next_char == '(';
					const bool is_signal_use = next_char == '.';
					if ((member.kind == "method" && is_call) || (member.kind == "property" && !is_call) || (member.kind == "signal" && is_signal_use)) {
						add_use(index, rel, l + 1);
					}
				}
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
