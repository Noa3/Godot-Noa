/**************************************************************************/
/*  register_types.cpp                                                    */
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

#include "register_types.h"

#include "gdscript.h"
#include "gdscript_cache.h"
#include "gdscript_parser.h"
#include "gdscript_precompiled.h"
#include "gdscript_resource_format.h"
#include "gdscript_tokenizer_buffer.h"
#include "gdscript_utility_functions.h"

#ifdef TOOLS_ENABLED
#include "editor/gdscript_editor_language.h"
#include "editor/gdscript_highlighter.h"
#include "editor/gdscript_identifier_obfuscator.h"
#include "editor/gdscript_native_export.h"
#include "editor/gdscript_precompiled_export.h"
#include "editor/gdscript_string_obfuscator.h"
#include "editor/gdscript_translation_parser_plugin.h"
#include "editor/script/script_editor_plugin.h"

#ifndef GDSCRIPT_NO_LSP
#include "language_server/gdscript_language_protocol.h"
#include "language_server/gdscript_language_server.h"
#endif
#endif // TOOLS_ENABLED

#ifdef TESTS_ENABLED
#include "tests/test_gdscript.h"
#endif

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_db.h"
#include "core/os/time.h"

#ifdef TOOLS_ENABLED
#include "core/config/project_settings.h"
#include "editor/editor_node.h"
#include "editor/export/editor_export.h"
#include "editor/file_system/editor_paths.h"
#include "editor/translations/editor_translation_parser.h"

#ifndef GDSCRIPT_NO_LSP
#include "core/config/engine.h"
#endif
#endif // TOOLS_ENABLED

#ifdef TESTS_ENABLED
#include "tests/test_macros.h"
#endif

GDScriptLanguage *script_language_gd = nullptr;
Ref<ResourceFormatLoaderGDScript> resource_loader_gd;
Ref<ResourceFormatSaverGDScript> resource_saver_gd;
GDScriptCache *gdscript_cache = nullptr;

#ifdef TOOLS_ENABLED

Ref<GDScriptEditorTranslationParserPlugin> gdscript_translation_parser_plugin;

class GDScriptExportPlugin : public EditorExportPlugin {
	GDSOFTCLASS(GDScriptExportPlugin, EditorExportPlugin);

	static constexpr EditorExportPreset::ScriptExportMode DEFAULT_SCRIPT_MODE = EditorExportPreset::MODE_SCRIPT_BINARY_TOKENS_COMPRESSED;
	static constexpr const char *OPTION_PRECOMPILED = "gdscript/precompiled_scripts";
	static constexpr const char *OPTION_OBFUSCATE_LOCALS = "gdscript/obfuscate_local_names";
	static constexpr const char *OPTION_OBFUSCATE_STRINGS = "gdscript/obfuscate_strings";
	EditorExportPreset::ScriptExportMode script_mode = DEFAULT_SCRIPT_MODE;

	// Build protection, step 3, level 1: off unless the export preset turns it on.
	bool obfuscate_locals = false;
	String obfuscate_mapping_path;
	int obfuscate_renamed_total = 0;
	int obfuscate_skipped_total = 0;
	Vector<String> obfuscate_mapping;

	// Build protection: string literals. Off unless the export preset turns it on.
	bool obfuscate_strings = false;
	String strings_report_path;
	int strings_files = 0;
	int strings_files_changed = 0;
	int strings_files_left_alone = 0;
	int strings_total = 0;
	int strings_hidden = 0;
	HashMap<String, int> strings_kept_by_reason;
	Vector<String> strings_report;

	// Precompiled scripts: off unless the export preset turns it on.
	bool precompile = false;
	String project_digest;
	GDScriptPrecompiledExport::Stats precompile_stats;
	HashSet<String> precompile_used_files;

	// Native functions (`@native`): a library next to the game, made when the project has such functions.
	void _tell(const String &p_message) {
		Ref<EditorExportPlatform> platform = get_export_platform();
		if (platform.is_valid()) {
			platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, "GDScript", p_message);
		} else {
			print_line("GDScript native functions: " + p_message);
		}
	}

	// What the game computes when it loads the exported script (see `_export_file`).
	uint32_t _exported_hash(const String &p_source) const {
		if (script_mode == EditorExportPreset::MODE_SCRIPT_TEXT) {
			return GDScriptPrecompiled::hash_source(p_source, Vector<uint8_t>());
		}
		GDScriptTokenizerBuffer::CompressMode compress_mode = script_mode == EditorExportPreset::MODE_SCRIPT_BINARY_TOKENS_COMPRESSED ? GDScriptTokenizerBuffer::COMPRESS_ZSTD : GDScriptTokenizerBuffer::COMPRESS_NONE;
		const Vector<uint8_t> tokens = GDScriptTokenizerBuffer::parse_code_string(p_source, compress_mode);
		if (tokens.is_empty()) {
			return GDScriptPrecompiled::hash_source(p_source, Vector<uint8_t>());
		}
		return GDScriptPrecompiled::hash_source(String(), tokens);
	}

	void _native_functions(const HashSet<String> &p_features) {
		if (!bool(get_option(GDScriptNativeExport::OPTION_ENABLED))) {
			return;
		}
		Vector<String> paths;
		GDScriptPrecompiledExport::collect_scripts("res://", paths);
		paths.sort();
		Vector<GDScriptNative::LibraryFunction> functions;
		Vector<GDScriptNative::Issue> issues;
		for (const String &path : paths) {
			const Vector<uint8_t> file = FileAccess::get_file_as_bytes(path);
			const String source = String::utf8(reinterpret_cast<const char *>(file.ptr()), file.size());
			if (!GDScriptNativeExport::has_marker(source)) {
				continue;
			}
			GDScriptNativeExport::translate_file(path, _exported_hash(source), functions.size(), functions, issues);
		}
		for (const GDScriptNative::Issue &issue : issues) {
			_tell(issue.message);
		}
		if (functions.is_empty()) {
			return;
		}

		GDScriptNativeExport::Target target;
		String reason;
		if (!GDScriptNativeExport::get_target(p_features, target, reason)) {
			_tell(vformat("%d function(s) marked @native run in the VM, because %s.", functions.size(), reason));
			return;
		}
		GDScriptNativeExport::Compiler compiler;
		if (!GDScriptNativeExport::find_compiler(String(get_option(GDScriptNativeExport::OPTION_COMPILER)), target, compiler, reason)) {
			_tell(vformat("%d function(s) marked @native run in the VM (same result, slower), because %s. Install the tool \"zig\" (Project > Tools > Package Manager... > Extensions..., nothing is downloaded without your click) or choose a C compiler in the export option \"%s\".", functions.size(), reason, GDScriptNativeExport::OPTION_COMPILER));
			return;
		}
		String library;
		String log;
		bool from_cache = false;
		if (GDScriptNativeExport::build_library(functions, target, compiler, library, from_cache, log) != OK) {
			_tell(vformat("%d function(s) marked @native run in the VM, because the C compiler failed: %s", functions.size(), log.strip_edges().left(600)));
			return;
		}
		GDScriptNativeExport::remove_outdated(library.get_base_dir());
		add_shared_object(library, Vector<String>(), String());
		print_line(vformat("GDScript native functions: %d function(s) for %s, %s (%s).", functions.size(), target.zig, from_cache ? "from the cache" : "newly compiled", compiler.id));
	}

	// Precompiled data is made from the script on disk, so it would carry the plain strings that
	// `gdscript/obfuscate_strings` just hid. Such a script is exported without precompiled data.
	bool _precompile_allowed(const String &p_path, bool p_strings_changed) {
		if (!p_strings_changed) {
			return true;
		}
		precompile_stats.skipped++;
		precompile_stats.skipped_messages.push_back(vformat("%s: its strings are hidden (gdscript/obfuscate_strings), precompiled data would contain them in plain text", p_path));
		return false;
	}

	void _precompile_script(const String &p_script_path, const String &p_exported_path, uint32_t p_source_hash) {
		Vector<uint8_t> data;
		bool from_cache = false;
		String reason;
		const Error err = GDScriptPrecompiledExport::get_data(p_script_path, project_digest, p_source_hash, data, from_cache, reason);
		if (err != OK) {
			precompile_stats.skipped++;
			precompile_stats.skipped_messages.push_back(vformat("%s: %s", p_script_path, reason));
			return;
		}
		precompile_used_files.insert(GDScriptPrecompiledExport::cache_file_name(p_script_path, project_digest, p_source_hash));
		if (from_cache) {
			precompile_stats.cached++;
		} else {
			precompile_stats.built++;
		}
		add_file(p_exported_path + "." + GDScriptPrecompiled::FILE_EXTENSION, data, false);
	}

	void _write_strings_report() {
		const int kept = strings_total - strings_hidden;
		const String summary = vformat("GDScript strings: %d of %d string literals hidden in %d of %d scripts (%d scripts left unchanged); %d stay readable.", strings_hidden, strings_total, strings_files_changed, strings_files, strings_files_left_alone, kept);
		Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
		da->make_dir_recursive(strings_report_path.get_base_dir());
		Ref<FileAccess> f = FileAccess::open(strings_report_path, FileAccess::WRITE);
		if (f.is_null()) {
			print_line(summary + vformat(" The report could not be written to %s.", strings_report_path));
			return;
		}
		f->store_line("Godot-Noa build protection: string literal report for this export. Never copy it next to the exported game.");
		f->store_line("This is a hurdle against reading the exported file, not secrecy. A language model reads scrambled code more easily than a person does; secrets belong on a server.");
		f->store_line("");
		f->store_line(summary);
		f->store_line("");
		f->store_line("Why literals stayed readable (count):");
		Vector<String> reasons;
		for (const KeyValue<String, int> &kv : strings_kept_by_reason) {
			reasons.push_back(vformat("%8d  %s", kv.value, kv.key));
		}
		reasons.sort();
		for (const String &line : reasons) {
			f->store_line(line);
		}
		f->store_line("");
		f->store_line("Readable literals of 3 or more characters, per script:");
		for (const String &line : strings_report) {
			f->store_line(line);
		}
		print_line(summary + vformat(" Report: %s (outside the export folder on purpose).", strings_report_path));
	}

protected:
	virtual void _get_export_options(const Ref<EditorExportPlatform> &p_export_platform, List<EditorExportPlatform::ExportOption> *r_options) const override {
		// Precompiled scripts are loaded without parser, analyzer and compiler. Off by default; the project is never changed.
		r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, OPTION_PRECOMPILED), false));
		// Functions marked `@native` become machine code in the export. Only has an effect if the project uses `@native`.
		r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, GDScriptNativeExport::OPTION_ENABLED), true));
		r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::STRING, GDScriptNativeExport::OPTION_COMPILER, PROPERTY_HINT_GLOBAL_FILE, "*"), ""));
		// Build protection, step 3, level 1 ("local names"). Off by default; see docs/godot-noa/BUILD_PROTECTION.md.
		r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, OPTION_OBFUSCATE_LOCALS), false));
		// Build protection: hide string literals inside function bodies. Off by default; see docs/godot-noa/BUILD_PROTECTION.md.
		r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, OPTION_OBFUSCATE_STRINGS), false));
	}

	virtual String _get_export_option_warning(const Ref<EditorExportPlatform> &p_export_platform, const String &p_option_name) const override {
		if (p_option_name == OPTION_OBFUSCATE_LOCALS) {
			return TTR("Renames local variables, parameters, loop and match/pattern variables to short generated names, so the exported scripts are harder to read. Only names that can never be reached by a string (no local has a string-based lookup in GDScript) are renamed; member variables, functions and class names never change. A mapping file, needed to translate an error report back, is written to the editor's own data folder (never into the export folder itself, so it cannot be shipped by accident), one subfolder per export so an older export's mapping is never overwritten; its exact path is printed in the export log each time. This only makes the exported scripts harder to read, it does not encrypt or hide them.");
		}
		if (p_option_name == OPTION_OBFUSCATE_STRINGS) {
			return TTR("Hides string literals inside function bodies in the exported scripts: the text is stored scrambled and turned back into exactly the same string when the game runs, so the game behaves the same. Strings the compiler needs as constants (const, match patterns, annotations, preload paths, class-level code) and strings passed to calls that look things up by name (call, get, connect, get_node, tr, play, input actions ...) stay readable. A report of what stayed readable is written to the editor's own data folder (never into the export folder); its path is printed in the export log. This is only a hurdle against reading the exported file, not secrecy: anyone who knows this method can undo it, and a language model reads scrambled code more easily than a person does. Truly secret data belongs on a server. A small cost is paid at run time (one lookup per string use).");
		}
		return String();
	}

	virtual void _export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) override {
		script_mode = DEFAULT_SCRIPT_MODE;

		const Ref<EditorExportPreset> &preset = get_export_preset();
		if (preset.is_valid()) {
			script_mode = preset->get_script_export_mode();
		}

		obfuscate_locals = bool(get_option(OPTION_OBFUSCATE_LOCALS));
		// Godot-Noa: deliberately NOT next to the exported files (p_path's folder), so a developer
		// zipping or uploading that folder can never accidentally ship this mapping along with the
		// game. It lives in the editor's own DATA folder instead (not the cache folder, which can
		// be cleared at any time, while a developer may need this mapping months later to read a
		// crash/error report from a shipped version), one subfolder per project (the project's own
		// path is hashed in, since two projects can share a name), then one subfolder per export
		// (preset, project version and export time) so an earlier export's mapping is never
		// overwritten by a later one.
		{
			const String project_name = String(GLOBAL_GET("application/config/name")).validate_filename();
			const String project_key = vformat("%s_%016x", project_name.is_empty() ? "project" : project_name, ProjectSettings::get_singleton()->get_resource_path().hash64());
			const String preset_name = preset.is_valid() ? preset->get_name() : String("export");
			const String project_version = String(GLOBAL_GET("application/config/version"));
			String export_key = preset_name.validate_filename();
			if (!project_version.is_empty()) {
				export_key += "_" + project_version.validate_filename();
			}
			export_key += "_" + Time::get_singleton()->get_datetime_string_from_system(true).replace(":", "-").replace(" ", "_");
			obfuscate_mapping_path = EditorPaths::get_singleton()->get_data_dir().path_join("build_protection_reports").path_join(project_key).path_join(export_key).path_join("locals_mapping.txt");
		}
		obfuscate_renamed_total = 0;
		obfuscate_skipped_total = 0;
		obfuscate_mapping.clear();

		obfuscate_strings = bool(get_option(OPTION_OBFUSCATE_STRINGS));
		strings_report_path = obfuscate_mapping_path.get_base_dir().path_join("strings_report.txt");
		strings_files = 0;
		strings_files_changed = 0;
		strings_files_left_alone = 0;
		strings_total = 0;
		strings_hidden = 0;
		strings_kept_by_reason.clear();
		strings_report.clear();

		precompile = false;
		precompile_stats = GDScriptPrecompiledExport::Stats();
		precompile_used_files.clear();
		if (bool(get_option(OPTION_PRECOMPILED))) {
			// The data is made by this editor, so it only fits targets with the same pointer size. (The game also checks this.)
			if (p_features.has("x86_32") || p_features.has("arm32") || p_features.has("wasm32") || p_features.has("ppc32") || p_features.has("riscv32")) {
				print_line("GDScript precompiled scripts: skipped, the target is a 32-bit platform.");
			} else {
				precompile = true;
				project_digest = GDScriptPrecompiledExport::project_digest();
			}
		}

		_native_functions(p_features);
	}

	virtual void _export_end() override {
		if (obfuscate_locals && !obfuscate_mapping.is_empty()) {
			Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
			da->make_dir_recursive(obfuscate_mapping_path.get_base_dir());
			Ref<FileAccess> f = FileAccess::open(obfuscate_mapping_path, FileAccess::WRITE);
			if (f.is_valid()) {
				f->store_line("Godot-Noa build protection: local name mapping for this export. Keep this file for your own crash/error reports; never copy it next to the exported game.");
				f->store_line(vformat("%d name(s) renamed, %d declaration(s) left unchanged (could not be verified safely).", obfuscate_renamed_total, obfuscate_skipped_total));
				f->store_line("");
				for (const String &line : obfuscate_mapping) {
					f->store_line(line);
				}
				print_line(vformat("GDScript local names: %d renamed, %d left unchanged; mapping written to %s (outside the export folder on purpose, do not copy it next to the game).", obfuscate_renamed_total, obfuscate_skipped_total, obfuscate_mapping_path));
			} else {
				print_line(vformat("GDScript local names: %d renamed, but the mapping file could not be written to %s.", obfuscate_renamed_total, obfuscate_mapping_path));
			}
		}

		if (obfuscate_strings) {
			_write_strings_report();
			obfuscate_strings = false;
		}

		if (!precompile) {
			return;
		}
		GDScriptPrecompiledExport::remove_outdated(precompile_used_files);
		print_line(vformat("GDScript precompiled scripts: %d from cache, %d newly made, %d exported as usual.", precompile_stats.cached, precompile_stats.built, precompile_stats.skipped));
		for (const String &message : precompile_stats.skipped_messages) {
			print_line("  not precompiled: " + message);
		}
		print_line("  The export templates must be built from the same source as this editor, otherwise the game compiles the scripts as usual.");
		precompile = false;
	}

	virtual void _export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) override {
		if (p_path.get_extension() != "gd") {
			return;
		}

		Vector<uint8_t> file = FileAccess::get_file_as_bytes(p_path);
		if (file.is_empty()) {
			return;
		}

		String source = String::utf8(reinterpret_cast<const char *>(file.ptr()), file.size());
		bool source_changed = false;

		if (obfuscate_locals) {
			GDScriptIdentifierObfuscator::Result result;
			String skip_reason;
			GDScriptIdentifierObfuscator::obfuscate(p_path, source, result, skip_reason);
			if (!skip_reason.is_empty()) {
				_tell(vformat("local names not renamed in %s: %s.", p_path, skip_reason));
			} else {
				source = result.source;
				source_changed = result.renamed_count > 0;
				obfuscate_renamed_total += result.renamed_count;
				obfuscate_skipped_total += result.skipped_count;
				for (const String &line : result.mapping) {
					obfuscate_mapping.push_back(p_path + ": " + line);
				}
			}
		}

		bool strings_changed = false;
		if (obfuscate_strings) {
			GDScriptStringObfuscator::Result result;
			String skip_reason;
			GDScriptStringObfuscator::obfuscate(p_path, source, result, skip_reason);
			strings_files++;
			strings_total += result.total_count;
			for (const KeyValue<String, int> &kv : result.kept_by_reason) {
				strings_kept_by_reason[kv.key] += kv.value;
			}
			if (!skip_reason.is_empty()) {
				strings_files_left_alone++;
				_tell(vformat("strings not hidden in %s: %s.", p_path, skip_reason));
			} else if (result.hidden_count > 0) {
				source = result.source;
				source_changed = true;
				strings_changed = true;
				strings_files_changed++;
				strings_hidden += result.hidden_count;
			}
			for (const String &line : result.kept_report) {
				strings_report.push_back(p_path + ": " + line);
			}
		}

		if (script_mode == EditorExportPreset::MODE_SCRIPT_TEXT) {
			if (source_changed) {
				// Otherwise the file is exported unchanged by the platform itself; here we are the
				// ones replacing it, since the renamed text must reach the export, not just the hash below.
				add_file(p_path, source.to_utf8_buffer(), true);
			}
			if (precompile && _precompile_allowed(p_path, strings_changed)) {
				_precompile_script(p_path, p_path, GDScriptPrecompiled::hash_source(source, Vector<uint8_t>()));
			}
			return;
		}

		GDScriptTokenizerBuffer::CompressMode compress_mode = script_mode == EditorExportPreset::MODE_SCRIPT_BINARY_TOKENS_COMPRESSED ? GDScriptTokenizerBuffer::COMPRESS_ZSTD : GDScriptTokenizerBuffer::COMPRESS_NONE;
		file = GDScriptTokenizerBuffer::parse_code_string(source, compress_mode);
		if (file.is_empty()) {
			if (precompile && _precompile_allowed(p_path, strings_changed)) {
				_precompile_script(p_path, p_path, GDScriptPrecompiled::hash_source(source, Vector<uint8_t>()));
			}
			return;
		}

		const String exported_path = p_path.get_basename() + ".gdc";
		add_file(exported_path, file, true);
		if (precompile && _precompile_allowed(p_path, strings_changed)) {
			// The game hashes the bytes of the `.gdc` file; the data is stored next to it.
			_precompile_script(p_path, exported_path, GDScriptPrecompiled::hash_source(String(), file));
		}
	}

public:
	virtual String get_name() const override { return "GDScript"; }
};

static void _editor_init() {
	Ref<GDScriptExportPlugin> gd_export;
	gd_export.instantiate();
	EditorExport::get_singleton()->add_export_plugin(gd_export);

#ifdef TOOLS_ENABLED
	Ref<GDScriptSyntaxHighlighter> gdscript_syntax_highlighter;
	gdscript_syntax_highlighter.instantiate();
	ScriptEditor::get_singleton()->register_syntax_highlighter(gdscript_syntax_highlighter);
#endif
}

#endif // TOOLS_ENABLED

void initialize_gdscript_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SERVERS) {
		GDREGISTER_CLASS(GDScript);
		GDREGISTER_INTERNAL_CLASS(GDScriptFunctionState);

		script_language_gd = memnew(GDScriptLanguage);
		ScriptServer::register_language(script_language_gd);

		resource_loader_gd.instantiate();
		ResourceLoader::add_resource_format_loader(resource_loader_gd);

		resource_saver_gd.instantiate();
		ResourceSaver::add_resource_format_saver(resource_saver_gd);

		gdscript_cache = memnew(GDScriptCache);

		GDScriptUtilityFunctions::register_functions();
	}

#ifdef TOOLS_ENABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		EditorNode::add_init_callback(_editor_init);

		gdscript_translation_parser_plugin.instantiate();
		EditorTranslationParser::get_singleton()->add_parser(gdscript_translation_parser_plugin, EditorTranslationParser::STANDARD);

		memnew(GDScriptEditorLanguage);

		GDREGISTER_CLASS(GDScriptSyntaxHighlighter);
#ifndef GDSCRIPT_NO_LSP
		register_lsp_types();
		memnew(GDScriptLanguageProtocol);
		EditorPlugins::add_by_type<GDScriptLanguageServer>();

		Engine::Singleton singleton("GDScriptLanguageProtocol", GDScriptLanguageProtocol::get_singleton());
		singleton.editor_only = true;
		Engine::get_singleton()->add_singleton(singleton);
#endif // !GDSCRIPT_NO_LSP
	}
#endif // TOOLS_ENABLED
}

void uninitialize_gdscript_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SERVERS) {
		ScriptServer::unregister_language(script_language_gd);

		memdelete(gdscript_cache);
		gdscript_cache = nullptr;
		memdelete(script_language_gd);
		script_language_gd = nullptr;

		ResourceLoader::remove_resource_format_loader(resource_loader_gd);
		resource_loader_gd.unref();

		ResourceSaver::remove_resource_format_saver(resource_saver_gd);
		resource_saver_gd.unref();

		GDScriptParser::cleanup();
		GDScriptUtilityFunctions::unregister_functions();
	}

#ifdef TOOLS_ENABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		EditorTranslationParser::get_singleton()->remove_parser(gdscript_translation_parser_plugin, EditorTranslationParser::STANDARD);
		gdscript_translation_parser_plugin.unref();
#ifndef GDSCRIPT_NO_LSP
		memdelete(GDScriptLanguageProtocol::get_singleton());
#endif // GDSCRIPT_NO_LSP
		memdelete(GDScriptEditorLanguage::get_singleton());
	}
#endif // TOOLS_ENABLED
}

#ifdef TESTS_ENABLED
int test_tokenizer() {
	GDScriptTests::test(GDScriptTests::TestType::TEST_TOKENIZER);
	return 0;
}

int test_tokenizer_buffer() {
	GDScriptTests::test(GDScriptTests::TestType::TEST_TOKENIZER_BUFFER);
	return 0;
}

int test_parser() {
	GDScriptTests::test(GDScriptTests::TestType::TEST_PARSER);
	return 0;
}

int test_compiler() {
	GDScriptTests::test(GDScriptTests::TestType::TEST_COMPILER);
	return 0;
}

int test_bytecode() {
	GDScriptTests::test(GDScriptTests::TestType::TEST_BYTECODE);
	return 0;
}

REGISTER_TEST_COMMAND("gdscript-tokenizer", &test_tokenizer);
REGISTER_TEST_COMMAND("gdscript-tokenizer-buffer", &test_tokenizer_buffer);
REGISTER_TEST_COMMAND("gdscript-parser", &test_parser);
REGISTER_TEST_COMMAND("gdscript-compiler", &test_compiler);
REGISTER_TEST_COMMAND("gdscript-bytecode", &test_bytecode);
REGISTER_TEST_COMMAND("gdscript-generate-tests", &GDScriptTests::generate_tests);
#endif
