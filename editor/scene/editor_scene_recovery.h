/**************************************************************************/
/*  editor_scene_recovery.h                                               */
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

#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "scene/main/node.h"

class ConfirmationDialog;
class Timer;

// Godot-Noa: Keeps a copy of every scene with unsaved changes in `.godot/editor/scene_recovery`, so that the work
// can be restored after the editor crashed or was killed. The copies are removed when the scene is saved or closed
// and when the editor quits normally. After a crash, the next start offers to restore them.
class EditorSceneRecovery : public Node {
	GDCLASS(EditorSceneRecovery, Node);

	struct Entry {
		String key;
		String scene_path; // Empty for a scene that was never saved.
		uint64_t time = 0;
	};

	Timer *timer = nullptr;
	ConfirmationDialog *dialog = nullptr;

	Vector<Entry> pending;
	// Backups of an earlier session that the user did not decide about yet. They are kept until the next start.
	HashSet<String> protected_keys;
	// Undo history version at the time of the last backup, to skip scenes that did not change.
	HashMap<String, uint64_t> saved_versions;
	bool offered = false;

	static String _get_dir();
	static String _get_scene_file(const String &p_key);
	static String _get_info_file(const String &p_key);
	static void _remove_file(const String &p_path);
	static void _remove_files(const String &p_key);

	Vector<Entry> _read_entries() const;
	void _update_timer();
	void _backup_now();
	void _recover();
	void _discard();
	void _dialog_custom_action(const String &p_action);

protected:
	void _notification(int p_what);

public:
	// Shows the restore dialog if the previous session left backups behind.
	void offer_recovery();
	// Deletes all backups. Called when the editor quits normally.
	void clear_all();

	EditorSceneRecovery();
};
