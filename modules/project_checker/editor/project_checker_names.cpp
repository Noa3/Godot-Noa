/**************************************************************************/
/*  project_checker_names.cpp                                             */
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

#ifdef TOOLS_ENABLED

#include "project_checker.h"
#include "project_checker_context.h"

#include "core/io/config_file.h"
#include "core/object/class_db.h"
#include "core/object/fork_classes.h"
#include "core/string/translation_server.h"

// GodotN adds classes that upstream Godot does not have (Timeline, InputManager, SaveSystem, PlayerPrefs, ...). A project
// from upstream Godot may already use one of these names for its own script class or autoload. The project's own class
// wins in scripts (GDScript warning SHADOWED_FORK_CLASS, see ClassDB::is_class_shadowed()), so the project keeps working,
// but a script, plugin or GodotN package that expects the GodotN class under that name now gets the project's class. This
// check names every such project name and says what it means, so the person can decide whether to rename.

namespace {

// The module of a fork class that is in this build, or an empty string for any other name.
String _fork_class_module(const String &p_name, const HashMap<String, String> &p_fork) {
	if (!p_fork.has(p_name) || !ClassDB::class_exists(p_name)) {
		return String();
	}
	return p_fork[p_name];
}

// The identifier at the start of p_text (letters, digits, underscore), or empty.
String _leading_identifier(const String &p_text) {
	int end = 0;
	while (end < p_text.length() && (is_ascii_alphanumeric_char(p_text[end]) || p_text[end] == '_')) {
		end++;
	}
	return p_text.substr(0, end);
}

// The text after "p_keyword " at the start of p_line (after annotations such as @tool), or empty.
String _after_keyword(const String &p_line, const String &p_keyword) {
	String line = p_line;
	// "@tool class_name Foo" or "@icon("x.svg") class_name Foo" on one line. Strings are blanked by the caller, so the
	// brackets of an annotation can be matched by counting.
	while (line.begins_with("@")) {
		int i = 1;
		while (i < line.length() && (is_ascii_alphanumeric_char(line[i]) || line[i] == '_')) {
			i++;
		}
		if (i < line.length() && line[i] == '(') {
			int depth = 0;
			for (; i < line.length(); i++) {
				depth += line[i] == '(' ? 1 : (line[i] == ')' ? -1 : 0);
				if (depth == 0) {
					i++;
					break;
				}
			}
		}
		line = line.substr(i).strip_edges();
	}
	if (line.begins_with("abstract ")) {
		line = line.substr(9).strip_edges();
	}
	if (line.begins_with("static ")) {
		line = line.substr(7).strip_edges();
	}
	if (!line.begins_with(p_keyword + " ")) {
		return String();
	}
	return line.substr(p_keyword.length() + 1).strip_edges();
}

} // namespace

void ProjectChecker::_check_class_names(Context &p_ctx) {
	if (!p_ctx.enabled("class_name_collision")) {
		return;
	}
	HashMap<String, String> fork;
	for (int i = 0; i < ForkClasses::COUNT; i++) {
		fork[ForkClasses::ENTRIES[i].name] = ForkClasses::ENTRIES[i].module;
	}
	const String category = TTR("Scripts");

	auto report = [&](const String &p_path, int p_line, const String &p_name, const String &p_module, const String &p_what, const String &p_effect) {
		p_ctx.report("class_name_collision", SEVERITY_WARNING, category, p_path, p_line,
				vformat(TTR("%s \"%s\" has the same name as a GodotN class"), p_what, p_name),
				vformat(TTR("GodotN adds a built-in class named \"%s\" (module %s) that upstream Godot does not have. %s Nothing is broken: the project's own declaration wins and GDScript only shows the warning SHADOWED_FORK_CLASS. If a script, plugin or package expects the GodotN class under this name, rename yours, for example to \"Game%s\" (update the places that use the name; Project Settings > Globals > Autoload for an autoload). See docs/godot-noa/DIFFERENCES_FROM_GODOT_4_8.md, \"Class names that can collide with your own classes\"."), p_name, p_module, p_effect, p_name));
	};
	const String effect_class = TTR("In scripts the name now means your class, not the engine class; scenes (.tscn/.tres) and ClassDB.instantiate() still create the engine class.");
	const String effect_member = TTR("Inside this script the name means your member, not the engine class.");
	const String effect_autoload = TTR("In scripts the name now means your autoload, not the engine class or singleton; Engine.get_singleton() still returns the engine singleton.");

	// GDScript: class_name, inner classes and members.
	Vector<String> script_paths;
	for (const KeyValue<String, String> &kv : p_ctx.scripts) {
		script_paths.push_back(kv.key);
	}
	script_paths.sort();
	for (const String &path : script_paths) {
		if (path.begins_with("res://addons/")) {
			continue; // Not the project's own names; an addon is the author's to fix.
		}
		const Vector<String> lines = p_ctx.scripts[path].split("\n");
		for (int i = 0; i < lines.size(); i++) {
			const String code = ProjectCheckerUtil::strip_gdscript_line(lines[i], true);
			String name = _leading_identifier(_after_keyword(code.strip_edges(), "class_name"));
			String what = TTR("class_name");
			String effect = effect_class;
			if (name.is_empty()) {
				name = _leading_identifier(_after_keyword(code.strip_edges(), "class"));
				what = TTR("Inner class");
			}
			// Members of the script itself (no indentation), for example const Timeline = preload("timeline.gd").
			if (name.is_empty() && !code.is_empty() && code[0] != ' ' && code[0] != '\t') {
				for (const char *keyword : { "const", "var", "func", "signal", "enum" }) {
					name = _leading_identifier(_after_keyword(code, keyword));
					if (!name.is_empty()) {
						what = vformat(TTR("Member (%s)"), keyword);
						effect = effect_member;
						break;
					}
				}
			}
			if (name.is_empty()) {
				continue;
			}
			const String module = _fork_class_module(name, fork);
			if (!module.is_empty()) {
				report(path, i + 1, name, module, what, effect);
			}
		}
	}

	// C#: a [GlobalClass] class is registered under its name, like a GDScript class_name.
	for (const String &path : p_ctx.files) {
		if (path.get_extension().to_lower() != "cs" || path.begins_with("res://addons/")) {
			continue;
		}
		const Vector<String> lines = p_ctx.read_text(path).split("\n");
		int global_class_line = -100; // Line of the last [GlobalClass] attribute.
		for (int i = 0; i < lines.size(); i++) {
			const String line = lines[i].strip_edges();
			if (line.begins_with("[") && line.contains("GlobalClass")) {
				global_class_line = i;
			}
			const int at = line.find(" class ");
			const int start = line.begins_with("class ") ? 6 : (at >= 0 ? at + 7 : -1);
			if (start < 0 || i - global_class_line > 3 || line.begins_with("//")) {
				continue;
			}
			const String name = _leading_identifier(line.substr(start));
			const String module = _fork_class_module(name, fork);
			if (!module.is_empty()) {
				report(path, i + 1, name, module, TTR("[GlobalClass] class"), effect_class);
				global_class_line = -100;
			}
		}
	}

	// Autoloads, from project.godot.
	Ref<ConfigFile> cf;
	cf.instantiate();
	if (cf->load(p_ctx.disk("res://project.godot")) == OK && cf->has_section("autoload")) {
		Vector<String> keys = cf->get_section_keys("autoload");
		keys.sort();
		for (const String &key : keys) {
			const String module = _fork_class_module(key, fork);
			if (!module.is_empty()) {
				report("res://project.godot", -1, key, module, TTR("Autoload"), effect_autoload);
			}
		}
	}
}

#endif // TOOLS_ENABLED
