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

#include "animation_events.h"
#include "animation_node_unity_motion.h"
#include "animator_variables.h"
#include "animators.h"
#include "components.h"
#include "layer_matrix.h"
#include "mathf.h"
#include "node_tags.h"
#include "physics_queries.h"
#include "layer_filter.h"
#include "collision_ignore.h"
#include "render_texture_link.h"
#include "physics_queries_2d.h"
#include "skin_bone_driver.h"
#include "text_fit.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"

#ifdef TOOLS_ENABLED
#include "editor/animator_parameters.h"
#include "editor/asset_labels.h"
#include "editor/build_profiles.h"
#include "editor/component_blocks.h"
#include "editor/error_pause.h"
#include "editor/extension_catalog.h"
#include "editor/itch_export.h"
#include "editor/itch_upload_dialog.h"
#include "editor/layer_matrix_editor.h"
#include "editor/light_overview_panel.h"
#include "editor/lighting_window.h"
#include "editor/package_lock.h"
#include "editor/package_manager.h"
#include "editor/package_manager_dialog.h"
#include "editor/package_restorer.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/prefab_tools.h"
#include "editor/project_share.h"
#include "editor/steam_export.h"
#endif

void initialize_unity_api_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		GDREGISTER_CLASS(AnimatorVariables);
		GDREGISTER_ABSTRACT_CLASS(Animators);
		Animators::register_helper_classes();
		GDREGISTER_ABSTRACT_CLASS(Mathf);
		GDREGISTER_ABSTRACT_CLASS(Components);
		GDREGISTER_ABSTRACT_CLASS(NodeTags);
		GDREGISTER_CLASS(TextFit);
		GDREGISTER_CLASS(AnimationNodeUnityMotion);
		GDREGISTER_CLASS(UnityRenderTextureLink);
		GDREGISTER_CLASS(UnityCollisionIgnore);
		GDREGISTER_CLASS(UnityLayerFilter);
#ifndef _3D_DISABLED
		GDREGISTER_CLASS(SkinBoneDriver);
		GDREGISTER_CLASS(UnityAnimationEvents);
#endif
#ifndef PHYSICS_3D_DISABLED
		GDREGISTER_ABSTRACT_CLASS(PhysicsQueries);
#endif
#ifndef PHYSICS_2D_DISABLED
		GDREGISTER_ABSTRACT_CLASS(PhysicsQueries2D);
#endif
#ifdef TOOLS_ENABLED
		BuildProfiles::register_settings();
#endif
		LayerMatrix::register_settings();
		LayerMatrix::install_runtime_hook();
	}

#ifdef TOOLS_ENABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		GDREGISTER_ABSTRACT_CLASS(PackageManager);
		GDREGISTER_ABSTRACT_CLASS(ExtensionCatalog);
		GDREGISTER_ABSTRACT_CLASS(PackageLock);
		GDREGISTER_ABSTRACT_CLASS(ProjectShare);
		GDREGISTER_CLASS(PackageRestorer);
		GDREGISTER_CLASS(AssetLabels);
		Engine::get_singleton()->add_singleton(Engine::Singleton("AssetLabels", memnew(AssetLabels)));
		GDREGISTER_CLASS(BuildProfilesExportPlugin);
		GDREGISTER_ABSTRACT_CLASS(SteamExport);
		GDREGISTER_ABSTRACT_CLASS(ItchExport);
		GDREGISTER_CLASS(ItchUploadDialog);
		GDREGISTER_CLASS(BuildProfilesDialog);
		GDREGISTER_CLASS(LayerMatrixDialog);
		AnimatorParametersPlugin::register_classes();
		LightOverviewPlugin::register_classes();
		ComponentBlocksPlugin::register_classes();
		LightingPlugin::register_classes();
		EditorPlugins::add_by_type<AnimatorParametersPlugin>();
		EditorPlugins::add_by_type<LightOverviewPlugin>();
		EditorPlugins::add_by_type<BuildProfilesPlugin>();
		EditorPlugins::add_by_type<ComponentBlocksPlugin>();
		EditorPlugins::add_by_type<ErrorPausePlugin>();
		EditorPlugins::add_by_type<LayerMatrixPlugin>();
		EditorPlugins::add_by_type<LightingPlugin>();
		EditorPlugins::add_by_type<PackageManagerPlugin>();
		EditorPlugins::add_by_type<PrefabToolsPlugin>();
	}
#endif
}

void uninitialize_unity_api_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		LayerMatrix::remove_runtime_hook();
	}
#ifdef TOOLS_ENABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR && AssetLabels::get_singleton()) {
		AssetLabels *labels = AssetLabels::get_singleton();
		Engine::get_singleton()->remove_singleton("AssetLabels");
		memdelete(labels);
	}
#endif
}
