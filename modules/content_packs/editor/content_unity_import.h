/**************************************************************************/
/*  content_unity_import.h                                                */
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

#include "../content_groups.h"

#include "core/object/object.h"

// Godot-Noa: reads the Addressables setup of a Unity project that was opened in the editor (the Unity project folder is
// the Godot project) and makes content groups from it: group names, delivery (Remote or Local), addresses and labels.
// Unity's own asset bundles are not read, only the setup files in Assets/AddressableAssetsData.
class ContentUnityImport : public Object {
	GDCLASS(ContentUnityImport, Object);

protected:
	static void _bind_methods();

public:
	// True if the project has Unity Addressables settings.
	static bool has_addressables();
	// Returns a Dictionary: "ok" (bool), "groups" (int), "entries" (int), "report" (String), "saved_path" (String).
	// Saves the groups in save_path (a .tres), unless that file exists and overwrite is false.
	static Dictionary import_addressables(const String &p_save_path = String(), bool p_overwrite = false);

	// Used by the editor menu.
	static Ref<ContentGroups> read_addressables(String &r_report, int &r_entries);
};
