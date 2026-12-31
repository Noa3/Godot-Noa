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

#include "player_prefs.h"
#include "save_cloud_provider.h"
#include "save_marker.h"
#include "save_system.h"
#include "save_types.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"

static SaveSystem *save_system = nullptr;
static PlayerPrefs *player_prefs = nullptr;

void initialize_savegame_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	GDREGISTER_CLASS(SaveSlotInfo);
	GDREGISTER_CLASS(SaveLoadResult);
	GDREGISTER_CLASS(SaveCloudProvider);
	GDREGISTER_CLASS(SaveMarker);
	GDREGISTER_ABSTRACT_CLASS(SaveSystem);
	GDREGISTER_ABSTRACT_CLASS(PlayerPrefs);
	SaveSystem::register_internal_classes();
	SaveSystem::register_settings();

	save_system = memnew(SaveSystem);
	player_prefs = memnew(PlayerPrefs);
	Engine::get_singleton()->add_singleton(Engine::Singleton("SaveSystem", save_system));
	Engine::get_singleton()->add_singleton(Engine::Singleton("PlayerPrefs", player_prefs));
}

void uninitialize_savegame_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	Engine::get_singleton()->remove_singleton("PlayerPrefs");
	Engine::get_singleton()->remove_singleton("SaveSystem");
	// Unsent preferences are written first, then the writer thread finishes its queue.
	memdelete(player_prefs);
	player_prefs = nullptr;
	memdelete(save_system);
	save_system = nullptr;
}
