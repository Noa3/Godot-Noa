/**************************************************************************/
/*  sprite_editor.h                                                       */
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

#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/plugins/editor_plugin.h"

// Right-click an image in the FileSystem dock and choose "Sprite Editor..." to cut it into
// named sprites, set pivots and 9-slice borders and generate outlines. The result is stored
// next to the image as "<name>.sheet.tres" (a SpriteSheet). Editor only.
class SpriteEditorContextMenu : public EditorContextMenuPlugin {
	GDCLASS(SpriteEditorContextMenu, EditorContextMenuPlugin);

	void _open_editor(const Dictionary &p_data);

protected:
	static void _bind_methods();

public:
	using EditorContextMenuPlugin::get_options;
	virtual void get_options(const OptionsData &p_data) override;
};

class SpriteEditorPlugin : public EditorPlugin {
	GDCLASS(SpriteEditorPlugin, EditorPlugin);

	Ref<SpriteEditorContextMenu> context_menu;

public:
	static void register_classes();
	virtual String get_plugin_name() const override { return "GodotNoaSpriteEditor"; }
	SpriteEditorPlugin();
	~SpriteEditorPlugin();
};

#endif // TOOLS_ENABLED
