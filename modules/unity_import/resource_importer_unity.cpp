/**************************************************************************/
/*  resource_importer_unity.cpp                                           */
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

#include "resource_importer_unity.h"

#include "unity_asset.h"
#include "unity_audio_mixer.h"
#include "unity_import_report.h"
#include "unity_scene_converter.h"
#include "unity_script_builder.h"

#include "core/io/file_access.h"
#include "core/io/resource_saver.h"
#include "core/object/class_db.h"
#include "scene/resources/font.h"
#include "scene/resources/packed_scene.h"

String ResourceImporterUnityScene::get_importer_name() const {
	return "unity_scene";
}

String ResourceImporterUnityScene::get_visible_name() const {
	return "Unity Scene/Prefab";
}

void ResourceImporterUnityScene::get_recognized_extensions(List<String> *p_extensions) const {
	if (!UnityImportReport::is_active()) {
		return; // Ordinary Godot projects are left alone.
	}
	p_extensions->push_back("unity");
	p_extensions->push_back("prefab");
}

String ResourceImporterUnityScene::get_save_extension() const {
	return "scn";
}

String ResourceImporterUnityScene::get_resource_type() const {
	return "PackedScene";
}

void ResourceImporterUnityScene::get_import_options(const String &p_path, List<ImportOption> *r_options, int p_preset) const {
}

Error ResourceImporterUnityScene::import(ResourceUID::ID p_source_id, const String &p_source_file, const String &p_save_path, const HashMap<StringName, Variant> &p_options, List<String> *r_platform_variants, List<String> *r_gen_files, Variant *r_metadata) {
	UnityScriptBuilder::maybe_start();
	Vector<String> warnings;
	UnityImportReport::begin_file(p_source_file);
	Node *root = UnitySceneConverter::convert_file(p_source_file, warnings);
	UnityImportReport::end_file();
	if (!UnityImportReport::is_summary_only()) {
		for (const String &w : warnings) {
			WARN_PRINT(vformat("[Unity import] %s: %s", p_source_file.get_file(), w));
		}
	}
	ERR_FAIL_NULL_V_MSG(root, ERR_PARSE_ERROR, vformat("Could not convert Unity file '%s'.", p_source_file));

	Ref<PackedScene> packed;
	packed.instantiate();
	Error err = packed->pack(root);
	memdelete(root);
	ERR_FAIL_COND_V_MSG(err != OK, err, "Could not pack the converted Unity scene.");

	return ResourceSaver::save(packed, p_save_path + ".scn");
}

String ResourceImporterUnityMaterial::get_importer_name() const {
	return "unity_material";
}

String ResourceImporterUnityMaterial::get_visible_name() const {
	return "Unity Material";
}

void ResourceImporterUnityMaterial::get_recognized_extensions(List<String> *p_extensions) const {
	if (!UnityImportReport::is_active()) {
		return;
	}
	p_extensions->push_back("mat");
}

String ResourceImporterUnityMaterial::get_save_extension() const {
	return "res";
}

String ResourceImporterUnityMaterial::get_resource_type() const {
	return "Material";
}

void ResourceImporterUnityMaterial::get_import_options(const String &p_path, List<ImportOption> *r_options, int p_preset) const {
}

Error ResourceImporterUnityMaterial::import(ResourceUID::ID p_source_id, const String &p_source_file, const String &p_save_path, const HashMap<StringName, Variant> &p_options, List<String> *r_platform_variants, List<String> *r_gen_files, Variant *r_metadata) {
	HashSet<String> warnings;
	UnityImportReport::begin_file(p_source_file);
	Ref<Material> mat = UnitySceneConverter::convert_material_file(p_source_file, &warnings);
	UnityImportReport::end_file();
	if (!UnityImportReport::is_summary_only()) {
		for (const String &w : warnings) {
			WARN_PRINT(vformat("[Unity import] %s: %s", p_source_file.get_file(), w));
		}
	}
	ERR_FAIL_COND_V_MSG(mat.is_null(), ERR_PARSE_ERROR, vformat("Could not convert Unity material '%s'.", p_source_file));
	return ResourceSaver::save(mat, p_save_path + ".res");
}

String ResourceImporterUnityAsset::get_importer_name() const {
	return "unity_asset";
}

String ResourceImporterUnityAsset::get_visible_name() const {
	return "Unity Asset";
}

void ResourceImporterUnityAsset::get_recognized_extensions(List<String> *p_extensions) const {
	if (!UnityImportReport::is_active()) {
		return;
	}
	p_extensions->push_back("asset");
}

String ResourceImporterUnityAsset::get_save_extension() const {
	return "res";
}

String ResourceImporterUnityAsset::get_resource_type() const {
	return "Resource";
}

void ResourceImporterUnityAsset::get_import_options(const String &p_path, List<ImportOption> *r_options, int p_preset) const {
}

Error ResourceImporterUnityAsset::import(ResourceUID::ID p_source_id, const String &p_source_file, const String &p_save_path, const HashMap<StringName, Variant> &p_options, List<String> *r_platform_variants, List<String> *r_gen_files, Variant *r_metadata) {
	UnityImportReport::begin_file(p_source_file);
	Dictionary asset;
	const Error err = UnityAsset::read(p_source_file, asset);
	if (err == ERR_UNAVAILABLE) {
		UnityImportReport::count("asset:binary serialization (not readable, kept as an empty resource)");
	} else if (err == ERR_OUT_OF_MEMORY) {
		UnityImportReport::count("asset:larger than 16 MB (not read, kept as an empty resource)");
	} else if (err != OK) {
		UnityImportReport::count("asset:could not be parsed (kept as an empty resource)");
	} else if (!String(asset["script"]).is_empty()) {
		UnityImportReport::count("asset:ScriptableObject with script");
	} else {
		UnityImportReport::count("asset:" + String(asset["type"]));
	}
	UnityImportReport::end_file();
	if (err != OK) {
		asset["type"] = "Unreadable";
		asset["script"] = "";
		asset["fields"] = Dictionary();
	}
	// A font asset becomes the font it is made from, so that style sheets and components can use it as a Font.
	const String font_source = asset.get("font_source", "");
	if (!font_source.is_empty() && FileAccess::exists(font_source)) {
		Ref<FontFile> font;
		font.instantiate();
		if (font->load_dynamic_font(font_source) == OK) {
			font->set_meta("unity_asset", asset);
			return ResourceSaver::save(font, p_save_path + ".res");
		}
	}
	return ResourceSaver::save(UnityAsset::make_resource(asset), p_save_path + ".res");
}

String ResourceImporterUnityAudioMixer::get_importer_name() const {
	return "unity_audio_mixer";
}

String ResourceImporterUnityAudioMixer::get_visible_name() const {
	return "Unity Audio Mixer";
}

void ResourceImporterUnityAudioMixer::get_recognized_extensions(List<String> *p_extensions) const {
	if (!UnityImportReport::is_active()) {
		return;
	}
	p_extensions->push_back("mixer");
}

String ResourceImporterUnityAudioMixer::get_save_extension() const {
	return "res";
}

String ResourceImporterUnityAudioMixer::get_resource_type() const {
	return "AudioBusLayout";
}

void ResourceImporterUnityAudioMixer::get_import_options(const String &p_path, List<ImportOption> *r_options, int p_preset) const {
}

Error ResourceImporterUnityAudioMixer::import(ResourceUID::ID p_source_id, const String &p_source_file, const String &p_save_path, const HashMap<StringName, Variant> &p_options, List<String> *r_platform_variants, List<String> *r_gen_files, Variant *r_metadata) {
	UnityAudioMixer::Result result;
	Error err = UnityAudioMixer::convert_file(p_source_file, result);
	for (const String &w : result.warnings) {
		WARN_PRINT(vformat("[Unity import] %s: %s", p_source_file.get_file(), w));
	}
	ERR_FAIL_COND_V_MSG(err != OK, err, vformat("Could not convert Unity mixer '%s'.", p_source_file));

	// The named parameters. The audio_mixer module reads them from project setting audio/mixer/exposed_parameters;
	// they are kept here so that they can be copied there.
	result.layout->set_meta("exposed_parameters", result.exposed_parameters);
	if (r_metadata) {
		*r_metadata = result.exposed_parameters;
	}

	if (ClassDB::class_exists("AudioMixerSnapshot")) {
		for (const UnityAudioMixer::Snapshot &snapshot : result.snapshots) {
			Ref<Resource> resource = Ref<Resource>(Object::cast_to<Resource>(ClassDB::instantiate("AudioMixerSnapshot")));
			if (resource.is_null()) {
				continue;
			}
			resource->call("set_values", snapshot.values);
			const String path = p_source_file.get_basename() + "_" + snapshot.name.validate_filename() + ".tres";
			Error save_err = ResourceSaver::save(resource, path);
			if (save_err != OK) {
				WARN_PRINT(vformat("[Unity import] Could not save the snapshot '%s' as '%s'.", snapshot.name, path));
				continue;
			}
			if (r_gen_files) {
				r_gen_files->push_back(path);
			}
		}
	} else if (!result.snapshots.is_empty()) {
		WARN_PRINT(vformat("[Unity import] %s has %d snapshots, which need the audio_mixer module. They were not imported.", p_source_file.get_file(), result.snapshots.size()));
	}

	return ResourceSaver::save(result.layout, p_save_path + ".res");
}
