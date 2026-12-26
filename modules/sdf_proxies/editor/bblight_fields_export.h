/**************************************************************************/
/*  bblight_fields_export.h                                               */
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

#ifdef TOOLS_ENABLED

#include "editor/export/editor_export_plugin.h"
#include "editor/plugins/editor_plugin.h"

class Node;

// BBLight (Godot-Noa): ships the baked mesh distance fields with an exported game. Looks at every exported scene, finds the moving
// meshes that get a field (SDFAutoProxies::wants_field), bakes the ones that are not yet in the cache (res://.godot/bblight_fields)
// and adds the field files to the game. An exported game never bakes anything at first use, it only loads these files.
// Only active when BBLight, dynamic objects, automatic proxies and mesh fields are all on in the project settings.
class BBLightFieldsExportPlugin : public EditorExportPlugin {
	GDCLASS(BBLightFieldsExportPlugin, EditorExportPlugin);

	HashSet<String> handled;
	bool active = false;

	void _walk(Node *p_node);

public:
	virtual String get_name() const override { return "GodotNoaBBLightFields"; }
	virtual void _export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) override;
	virtual void _export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) override;
};

class BBLightFieldsPlugin : public EditorPlugin {
	GDCLASS(BBLightFieldsPlugin, EditorPlugin);

	Ref<BBLightFieldsExportPlugin> export_plugin;

public:
	virtual String get_plugin_name() const override { return "BBLightFields"; }
	BBLightFieldsPlugin();
	~BBLightFieldsPlugin();
};

#endif // TOOLS_ENABLED
