/**************************************************************************/
/*  package_manager_dialog.h                                              */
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

#include "editor/plugins/editor_plugin.h"

class AcceptDialog;
class ConfirmationDialog;
class EditorFileDialog;
class ExtensionCatalogDialog;
class CheckBox;
class Label;
class PackageRestorer;
class LineEdit;
class Tree;

// Project > Tools > Package Manager...: lists the packages of the project (res://packages.json and the
// plugins in res://addons) and adds, updates and removes them.
class PackageManagerPlugin : public EditorPlugin {
	GDCLASS(PackageManagerPlugin, EditorPlugin);

	AcceptDialog *dialog = nullptr;
	Tree *tree = nullptr;
	Label *status = nullptr;
	ConfirmationDialog *git_dialog = nullptr;
	LineEdit *git_url = nullptr;
	LineEdit *git_ref = nullptr;
	EditorFileDialog *folder_dialog = nullptr;
	ConfirmationDialog *remove_dialog = nullptr;
	String remove_name;
	ExtensionCatalogDialog *extensions_dialog = nullptr;
	ConfirmationDialog *share_dialog = nullptr;
	CheckBox *share_packages = nullptr;
	Label *share_summary = nullptr;
	EditorFileDialog *share_file_dialog = nullptr;
	ConfirmationDialog *version_dialog = nullptr;
	ConfirmationDialog *restore_dialog = nullptr;
	PackageRestorer *restorer = nullptr;

	void _share_open();
	void _share_update_summary();
	void _share_confirmed();
	void _share_file_selected(const String &p_path);
	void _version_check();
	void _version_quit();
	void _version_confirmed();
	void _startup_check();
	void _ask_restore();
	void _restore_confirmed();
	void _restore_finished(const Dictionary &p_result);
	void _headless_finished(const Dictionary &p_result);

	void _open();
	void _refresh();
	void _show_result(const Dictionary &p_result);
	String _selected_name() const;
	void _add_git_pressed();
	void _git_confirmed();
	void _add_folder_pressed();
	void _folder_selected(const String &p_dir);
	void _update_pressed();
	void _update_all_pressed();
	void _remove_pressed();
	void _remove_confirmed();
	void _restore_pressed();
	void _take_over_pressed();
	void _extensions_pressed();

public:
	virtual String get_plugin_name() const override { return "GodotNoaPackageManager"; }
	PackageManagerPlugin();
	~PackageManagerPlugin();
};

#endif // TOOLS_ENABLED
