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

#include "image_loader_psd.h"
#include "resource_importer_unity.h"
#include "unity_humanoid.h"
#include "unity_import_hint.h"
#include "unity_import_report.h"
#include "unity_meta_settings.h"
#include "unity_project.h"
#include "unity_script_builder.h"
#include "unity_ugui_converter.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/class_db.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/import/3d/resource_importer_scene.h"
#include "editor/project_manager/project_operations.h"

static Ref<UnityHumanoidPostImport> humanoid_plugin;
static Ref<ImageLoaderPSD> psd_loader;

// Does what the project manager's import does for a Unity folder (copy it, then create project.godot and the C# project),
// for scripts and tests that run without the window.
class UnityProjectImport : public Object {
	GDCLASS(UnityProjectImport, Object);

protected:
	static void _bind_methods() {
		ClassDB::bind_static_method("UnityProjectImport", D_METHOD("import_folder", "source", "destination"), &UnityProjectImport::import_folder);
	}

public:
	static int import_folder(const String &p_source, const String &p_destination) {
		ERR_FAIL_COND_V(!UnityProject::is_unity_project(p_source), ERR_FILE_NOT_FOUND);
		Error err = ProjectOperations::duplicate_project(p_source, p_destination);
		if (err != OK) {
			return err;
		}
		return UnityProject::prepare_godot_project(p_destination);
	}
};

static void _editor_init() {
	Ref<ResourceImporterUnityScene> scene_importer;
	scene_importer.instantiate();
	ResourceFormatImporter::get_singleton()->add_importer(scene_importer);

	Ref<ResourceImporterUnityMaterial> material_importer;
	material_importer.instantiate();
	ResourceFormatImporter::get_singleton()->add_importer(material_importer);

	Ref<ResourceImporterUnityAsset> asset_importer;
	asset_importer.instantiate();
	ResourceFormatImporter::get_singleton()->add_importer(asset_importer);

	Ref<ResourceImporterUnityAudioMixer> mixer_importer;
	mixer_importer.instantiate();
	ResourceFormatImporter::get_singleton()->add_importer(mixer_importer);

	// Models whose .meta says Humanoid get Godot's humanoid Bone Map from the Unity avatar.
	humanoid_plugin.instantiate();
	ResourceImporterScene::add_post_importer_plugin(humanoid_plugin, true);

	// Unity files in a project that was not converted from Unity: say so once, offer to turn the import on.
	UnityImportHint::start();
}

void initialize_unity_import_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_EDITOR) {
		return;
	}
	GLOBAL_DEF("unity_import/report/summary_only", false);
	GDREGISTER_CLASS(ResourceImporterUnityScene);
	GDREGISTER_CLASS(ResourceImporterUnityMaterial);
	GDREGISTER_CLASS(ResourceImporterUnityAsset);
	GDREGISTER_CLASS(ResourceImporterUnityAudioMixer);
	GDREGISTER_CLASS(UnityProjectImport);
	psd_loader.instantiate();
	ImageLoader::add_image_format_loader(psd_loader);
	EditorNode::add_init_callback(_editor_init);

	// "<asset>.meta" files follow their asset (move, rename, delete) and give the first import its settings.
	EditorFileSystem::add_companion_extension(".meta");
	EditorFileSystem::first_import_hook = &UnityMetaSettings::apply_first_import;

	// Lets the project manager import a plain Unity project folder.
	ProjectOperations::unity_project_detect = &UnityProject::is_unity_project;
	ProjectOperations::unity_project_prepare = &UnityProject::prepare_godot_project;
}

void uninitialize_unity_import_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_EDITOR) {
		return;
	}
	UnityImportReport::flush(true);
	if (psd_loader.is_valid()) {
		ImageLoader::remove_image_format_loader(psd_loader);
		psd_loader.unref();
	}
	UnityUGUIConverter::release_statics();
	UnityScriptBuilder::release_statics();
	if (humanoid_plugin.is_valid()) {
		ResourceImporterScene::remove_post_importer_plugin(humanoid_plugin);
		humanoid_plugin.unref();
	}
	ProjectOperations::unity_project_detect = nullptr;
	ProjectOperations::unity_project_prepare = nullptr;
	EditorFileSystem::first_import_hook = nullptr;
}
