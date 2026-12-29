/**************************************************************************/
/*  gdextension_export_plugin.h                                           */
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

#pragma once

#include "core/config/project_settings.h"
#include "core/extension/gdextension_library_loader.h"
#include "core/extension/gdextension_manager.h"
#include "core/os/time.h"
#include "editor/export/editor_export_plugin.h"
#include "editor/export/gdextension_symbol_stripper.h"
#include "editor/file_system/editor_paths.h"

class GDExtensionExportPlugin : public EditorExportPlugin {
	GDSOFTCLASS(GDExtensionExportPlugin, EditorExportPlugin);

	// Godot-Noa: build protection step 5, off by default. Strips debug symbols from the
	// developer's own GDExtension native libraries (Rust/C++) at export time, keeping the
	// removed symbols in a sidecar file next to the export for crash reports. See
	// gdextension_symbol_stripper.h for the safety rules (never touches the project's own copy,
	// never removes the public ABI, always falls back to the original library on any doubt).
	static constexpr const char *OPTION_STRIP_SYMBOLS = "binary_format/strip_extension_symbols";
	bool strip_symbols = false;
	String export_output_dir;
	int strip_stripped_count = 0;
	int strip_skipped_count = 0;

	void _strip_if_enabled(String &r_library_path, const String &p_entry_symbol) {
		if (!strip_symbols) {
			return;
		}
		// Static archives and Apple frameworks are not standalone shared libraries; their symbol
		// handling belongs to the platform's own linking/signing step, not to this one.
		if (r_library_path.ends_with(".a") || r_library_path.ends_with(".xcframework") || r_library_path.ends_with(".framework")) {
			return;
		}
		const String real_path = ProjectSettings::get_singleton()->globalize_path(r_library_path);
		GDExtensionSymbolStripper::Result result;
		String skip_reason;
		GDExtensionSymbolStripper::strip(real_path, p_entry_symbol, export_output_dir, result, skip_reason);
		if (!skip_reason.is_empty()) {
			strip_skipped_count++;
			print_line(vformat("GDExtension symbol stripping skipped for %s: %s.", real_path, skip_reason));
			return;
		}
		strip_stripped_count++;
		r_library_path = result.output_library_path;
	}

protected:
	virtual void _get_export_options(const Ref<EditorExportPlatform> &p_export_platform, List<EditorExportPlatform::ExportOption> *r_options) const override {
		r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, OPTION_STRIP_SYMBOLS), false));
	}
	virtual String _get_export_option_warning(const Ref<EditorExportPlatform> &p_export_platform, const String &p_option_name) const override {
		if (p_option_name == OPTION_STRIP_SYMBOLS) {
			return TTR("Strips debug symbols from your own GDExtension native libraries (Rust/C++) to make them smaller and harder to read, keeping the removed symbols in a separate \".debug\" file for your own crash reports. That file is written to the editor's own data folder, never into the export folder itself, so it cannot be shipped by accident; its exact path is printed in the export log. Only applies to your own extension libraries, not to the game's engine binary. This only strips local/debug information; it never changes what the library does, and the export keeps the original library untouched if anything about this step cannot be confirmed to be safe.");
		}
		return String();
	}
	virtual void _export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) override {
		strip_symbols = bool(get_option(OPTION_STRIP_SYMBOLS));
		// Godot-Noa: deliberately NOT in the export folder (p_path's folder), so a developer
		// zipping or uploading that folder can never accidentally ship these debug symbols along
		// with the stripped library. Uses the editor's DATA folder (not the cache folder, which can
		// be cleared at any time, while a developer may need these symbols months later to read a
		// crash report from a shipped version), one subfolder per project (hashed in, since two
		// projects can share a name) and one further subfolder per export (preset, project version,
		// export time), so an earlier export's symbols are never overwritten by a later export.
		// Shares the same project subfolder as the step 3/level 1 local-name mapping file.
		const String project_name = String(GLOBAL_GET("application/config/name")).validate_filename();
		const String project_key = vformat("%s_%016x", project_name.is_empty() ? "project" : project_name, ProjectSettings::get_singleton()->get_resource_path().hash64());
		const Ref<EditorExportPreset> &preset = get_export_preset();
		const String preset_name = preset.is_valid() ? preset->get_name() : String("export");
		const String project_version = String(GLOBAL_GET("application/config/version"));
		String export_key = preset_name.validate_filename();
		if (!project_version.is_empty()) {
			export_key += "_" + project_version.validate_filename();
		}
		export_key += "_" + Time::get_singleton()->get_datetime_string_from_system(true).replace(":", "-").replace(" ", "_");
		export_output_dir = EditorPaths::get_singleton()->get_data_dir().path_join("build_protection_reports").path_join(project_key).path_join(export_key);
		strip_stripped_count = 0;
		strip_skipped_count = 0;
	}
	virtual void _export_end() override {
		if (strip_symbols && (strip_stripped_count > 0 || strip_skipped_count > 0)) {
			print_line(vformat("GDExtension symbol stripping: %d librar%s stripped, %d kept unmodified. Debug symbol files (if any) are under %s (outside the export folder on purpose, do not copy them next to the game).", strip_stripped_count, strip_stripped_count == 1 ? "y" : "ies", strip_skipped_count, export_output_dir));
		}
	}
	virtual void _export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) override;
	virtual String get_name() const override { return "GDExtension"; }
};

void GDExtensionExportPlugin::_export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) {
	if (p_type != "GDExtension") {
		return;
	}

	Ref<ConfigFile> config;
	config.instantiate();

	Error err = config->load(p_path);
	ERR_FAIL_COND_MSG(err, "Failed to load GDExtension file: " + p_path);

	// Extensions disabled in the project settings are never exported (they aren't loaded either).
	if (GDExtensionManager::is_extension_disabled(p_path)) {
		return; // We can't skip() since the .gdextension file is referenced in the project settings.
	}

	// Check whether this GDExtension should be exported.
	bool android_aar_plugin = config->get_value("configuration", "android_aar_plugin", false);
	if (android_aar_plugin && p_features.has("android")) {
		// The gdextension configuration and Android .so files will be provided by the Android aar
		// plugin it's part of, so we abort here.
		skip();
		return;
	}

	PackedStringArray include_tags = config->get_value("configuration", "include_tags", PackedStringArray());
	PackedStringArray exclude_tags = config->get_value("configuration", "exclude_tags", PackedStringArray());
	std::function<bool(String)> has_tag = [p_features](const String &p_feature) {
		return p_features.has(p_feature);
	};
	if (include_tags.size()) {
		bool matches = false;
		for (const String &tag : include_tags) {
			if (!GDExtensionLibraryLoader::match_all_tags(tag.split(".", false), has_tag)) {
				continue;
			}
			matches = true;
			break;
		}
		if (!matches) {
			return; // We can't skip() since the .gdextension file is referenced in the project settings.
		}
	}
	if (exclude_tags.size()) {
		for (const String &tag : exclude_tags) {
			if (GDExtensionLibraryLoader::match_all_tags(tag.split(".", false), has_tag)) {
				return; // We can't skip() since the .gdextension file is referenced in the project settings.
			}
		}
	}

	ERR_FAIL_COND_MSG(!config->has_section_key("configuration", "entry_symbol"), "Failed to export GDExtension file, missing entry symbol: " + p_path);

	String entry_symbol = config->get_value("configuration", "entry_symbol");

	HashSet<String> all_archs;
	all_archs.insert("x86_32");
	all_archs.insert("x86_64");
	all_archs.insert("arm32");
	all_archs.insert("arm64");
	all_archs.insert("rv64");
	all_archs.insert("ppc64");
	all_archs.insert("wasm32");
	all_archs.insert("loongarch64");
	all_archs.insert("universal");

	HashSet<String> archs;
	HashSet<String> features_wo_arch;
	Vector<String> features_vector;
	for (const String &tag : p_features) {
		if (all_archs.has(tag)) {
			archs.insert(tag);
		} else {
			features_wo_arch.insert(tag);
		}
		features_vector.append(tag);
	}

	if (archs.is_empty()) {
		archs.insert("unknown_arch"); // Not archs specified, still try to match.
	}

	HashSet<String> libs_added;
	struct FoundLibInfo {
		int count = 0;
		Vector<String> libs;
	};
	HashMap<String, FoundLibInfo> libs_found;
	for (const String &arch_tag : archs) {
		if (arch_tag != "universal") {
			libs_found[arch_tag] = FoundLibInfo();
		}
	}

	for (const String &arch_tag : archs) {
		PackedStringArray tags;
		String library_path = GDExtensionLibraryLoader::find_extension_library(
				p_path, config, [features_wo_arch, arch_tag](const String &p_feature) { return features_wo_arch.has(p_feature) || (p_feature == arch_tag); }, &tags);

		if (libs_added.has(library_path)) {
			continue; // Universal library, already added for another arch, do not duplicate.
		}
		if (!library_path.is_empty()) {
			libs_added.insert(library_path);
			// library_path itself is kept as-is below (warnings, Apple embedded handling, ...);
			// only the copy handed to add_shared_object() may become a stripped temporary copy.
			String shared_object_path = library_path;
			_strip_if_enabled(shared_object_path, entry_symbol);
			add_shared_object(shared_object_path, tags);

			if (p_features.has("apple_embedded") && (library_path.ends_with(".a") || library_path.ends_with(".xcframework"))) {
				String additional_code = "extern void register_dynamic_symbol(char *name, void *address);\n"
										 "extern void add_apple_embedded_platform_init_callback(void (*cb)());\n"
										 "\n"
										 "extern \"C\" void $ENTRY();\n"
										 "void $ENTRY_init() {\n"
										 "  if (&$ENTRY) register_dynamic_symbol((char *)\"$ENTRY\", (void *)$ENTRY);\n"
										 "}\n"
										 "struct $ENTRY_struct {\n"
										 "  $ENTRY_struct() {\n"
										 "    add_apple_embedded_platform_init_callback($ENTRY_init);\n"
										 "  }\n"
										 "};\n"
										 "$ENTRY_struct $ENTRY_struct_instance;\n\n";
				additional_code = additional_code.replace("$ENTRY", entry_symbol);
				add_apple_embedded_platform_cpp_code(additional_code);

				String linker_flags = "-Wl,-U,_" + entry_symbol;
				add_apple_embedded_platform_linker_flags(linker_flags);
			}

			// Update found library info.
			if (arch_tag == "universal") {
				for (const String &sub_arch_tag : archs) {
					if (sub_arch_tag != "universal") {
						libs_found[sub_arch_tag].count++;
						libs_found[sub_arch_tag].libs.push_back(library_path);
					}
				}
			} else {
				libs_found[arch_tag].count++;
				libs_found[arch_tag].libs.push_back(library_path);
			}
		}

		Vector<SharedObject> dependencies_shared_objects = GDExtensionLibraryLoader::find_extension_dependencies(
				p_path, config, [features_wo_arch, arch_tag](String p_feature) { return features_wo_arch.has(p_feature) || (p_feature == arch_tag); });
		for (const SharedObject &shared_object : dependencies_shared_objects) {
			_add_shared_object(shared_object);
		}
	}

	for (const KeyValue<String, FoundLibInfo> &E : libs_found) {
		if (E.value.count == 0) {
			if (get_export_platform().is_valid()) {
				get_export_platform()->add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("GDExtension"), vformat(TTR("No \"%s\" library found for GDExtension: \"%s\". Possible feature flags for your platform: %s"), E.key, p_path, String(", ").join(features_vector)));
			}
		} else if (E.value.count > 1) {
			if (get_export_platform().is_valid()) {
				get_export_platform()->add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("GDExtension"), vformat(TTR("Multiple \"%s\" libraries found for GDExtension: \"%s\": \"%s\"."), E.key, p_path, String(", ").join(E.value.libs)));
			}
		}
	}
}
