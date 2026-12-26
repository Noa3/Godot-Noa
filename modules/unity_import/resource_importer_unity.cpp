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

#include "unity_import_report.h"
#include "unity_scene_converter.h"

#include "core/io/resource_saver.h"
#include "scene/resources/packed_scene.h"

String ResourceImporterUnityScene::get_importer_name() const {
	return "unity_scene";
}

String ResourceImporterUnityScene::get_visible_name() const {
	return "Unity Scene/Prefab";
}

void ResourceImporterUnityScene::get_recognized_extensions(List<String> *p_extensions) const {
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
