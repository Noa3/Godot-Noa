/**************************************************************************/
/*  content_editor_plugin.h                                               */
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

#include "content_export_plugin.h"

#include "editor/plugins/editor_plugin.h"

class AcceptDialog;
class ConfirmationDialog;
class EditorFileDialog;
class TextEdit;

// Godot-Noa: Project > Tools entries for the content groups, and the export plugin.
class ContentPacksEditorPlugin : public EditorPlugin {
	GDCLASS(ContentPacksEditorPlugin, EditorPlugin);

	Ref<ContentExportPlugin> export_plugin;
	AcceptDialog *report_dialog = nullptr;
	TextEdit *report_text = nullptr;

	ConfirmationDialog *keys_dialog = nullptr;
	EditorFileDialog *keys_target_dialog = nullptr;
	String keys_dir;

	void _edit_groups();
	void _analyze();
	void _import_unity();
	void _keys_created(const String &p_dir);
	void _save_key_copy();
	void _choose_key_copy_target();
	void _key_copy_target_selected(const String &p_dir);

protected:
	static void _bind_methods() {}

public:
	virtual String get_plugin_name() const override { return "ContentPacks"; }

	ContentPacksEditorPlugin();
	~ContentPacksEditorPlugin();
};
