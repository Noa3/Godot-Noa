/**************************************************************************/
/*  extension_catalog_dialog.h                                            */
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

#include "core/variant/dictionary.h"
#include "scene/gui/dialogs.h"

class ConfirmationDialog;
class HTTPRequest;
class Label;
class OptionButton;
class PackageRestorer;
class LineEdit;
class RichTextLabel;
class Tree;

// Package Manager > Extensions...: lists the downloadable extensions of a catalog, shows the
// agreement text an extension asks for and installs it after the developer accepted.
class ExtensionCatalogDialog : public AcceptDialog {
	GDCLASS(ExtensionCatalogDialog, AcceptDialog);

	enum Stage {
		STAGE_IDLE,
		STAGE_INDEX,
		STAGE_ENTRY,
		STAGE_DOWNLOAD,
	};

	LineEdit *catalog_url = nullptr;
	Tree *tree = nullptr;
	Label *status = nullptr;
	HTTPRequest *http = nullptr;
	ConfirmationDialog *consent_dialog = nullptr;
	RichTextLabel *consent_text = nullptr;

	LineEdit *search = nullptr;
	OptionButton *filter = nullptr;
	PackageRestorer *restorer = nullptr;
	bool wanted_pending = false;
	PackedStringArray wanted; // Ids a project asked for, installed after one question once the catalog is loaded.
	Array pending_install; // Entries the developer is asked about (with what they need) before they are installed.
	Stage stage = STAGE_IDLE;
	String base_url;
	PackedStringArray pending_files;
	Vector<Dictionary> entries;
	Dictionary current;
	String download_path;

	void _load_pressed();
	void _next_entry();
	void _request_done(int p_result, int p_code, const PackedStringArray &p_headers, const PackedByteArray &p_body);
	void _fill_tree();
	void _install_pressed();
	void _prepare_install();
	void _apply_wanted();
	void _remove_pressed();
	void _consent_confirmed();
	void _install_finished(const Dictionary &p_result);
	void _filter_changed();
	void _start_download();
	void _set_status(const String &p_text, bool p_ok = true);

public:
	void open();
	void open_for_wanted(const PackedStringArray &p_ids);
	ExtensionCatalogDialog();
};

#endif // TOOLS_ENABLED
