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

#include "input_actions.h"
#include "input_actions_format.h"
#include "input_glyphs.h"
#include "input_manager.h"
#include "input_player.h"
#include "input_rebinding.h"

#ifdef TOOLS_ENABLED
#include "editor/input_actions_editor_plugin.h"
#endif

#include "core/config/engine.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_db.h"

static InputManager *input_manager = nullptr;
static Ref<ResourceFormatLoaderInputActions> actions_loader;
static Ref<ResourceFormatSaverInputActions> actions_saver;

void initialize_input_system_module(ModuleInitializationLevel p_level) {
#ifdef TOOLS_ENABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		GDREGISTER_VIRTUAL_CLASS(InputActionsEditorPlugin);
		EditorPlugins::add_by_type<InputActionsEditorPlugin>();
	}
#endif
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	InputManager::register_settings();
	GDREGISTER_CLASS(InputManager);
	GDREGISTER_CLASS(InputActionContext);
	GDREGISTER_CLASS(InputBinding);
	GDREGISTER_CLASS(InputAction);
	GDREGISTER_CLASS(InputActionMap);
	GDREGISTER_CLASS(InputControlScheme);
	GDREGISTER_CLASS(InputActionSet);
	GDREGISTER_CLASS(InputPlayer);
	GDREGISTER_CLASS(InputPlayerManager);
	GDREGISTER_CLASS(InputRebindOperation);
	GDREGISTER_ABSTRACT_CLASS(InputGlyphs);
	GDREGISTER_CLASS(InputGlyphSet);
	actions_loader.instantiate();
	ResourceLoader::add_resource_format_loader(actions_loader);
	actions_saver.instantiate();
	ResourceSaver::add_resource_format_saver(actions_saver);
	input_manager = memnew(InputManager);
	Engine::get_singleton()->add_singleton(Engine::Singleton("InputManager", InputManager::get_singleton()));
	InputManager::install_runtime_hook();
}

void uninitialize_input_system_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	if (actions_loader.is_valid()) {
		ResourceLoader::remove_resource_format_loader(actions_loader);
		actions_loader.unref();
	}
	if (actions_saver.is_valid()) {
		ResourceSaver::remove_resource_format_saver(actions_saver);
		actions_saver.unref();
	}
	if (input_manager) {
		Engine::get_singleton()->remove_singleton("InputManager");
		memdelete(input_manager);
		input_manager = nullptr;
	}
}
