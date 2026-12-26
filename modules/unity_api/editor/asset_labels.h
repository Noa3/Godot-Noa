/**************************************************************************/
/*  asset_labels.h                                                        */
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

#include "core/object/object.h"
#include "core/templates/hash_map.h"

class AcceptDialog;
class LineEdit;
class Label;

// Unity-style asset labels. Labels are stored in the plain-text file res://asset_labels.json,
// keyed by the resource UID where the file has one (so labels survive moving and renaming)
// and by path otherwise. The FileSystem dock finds them with "l:<label>" and offers
// "Labels..." in its context menu through the "AssetLabels" engine singleton.
class AssetLabels : public Object {
	GDCLASS(AssetLabels, Object);

	static AssetLabels *singleton;

	Dictionary stored; // key (uid:// or res:// path) -> Array of labels
	HashMap<String, Vector<String>> by_path; // resolved paths -> labels
	bool loaded = false;

	AcceptDialog *dialog = nullptr;
	LineEdit *edit = nullptr;
	Label *hint = nullptr;
	Vector<String> dialog_paths;

	String _key_for_path(const String &p_path) const;
	void _load();
	void _save() const;
	void _resolve();
	void _ensure_loaded();
	void _dialog_confirmed();

	static Vector<String> _parse_labels(const String &p_text);

protected:
	static void _bind_methods();

public:
	static AssetLabels *get_singleton() { return singleton; }

	bool path_has_label(const String &p_path, const String &p_label);
	Vector<String> get_labels(const String &p_path);
	void set_labels(const Vector<String> &p_paths, const Vector<String> &p_labels);
	Vector<String> get_all_labels();
	void edit_labels(const Vector<String> &p_paths);
	void refresh();

	AssetLabels();
	~AssetLabels();
};

#endif // TOOLS_ENABLED
