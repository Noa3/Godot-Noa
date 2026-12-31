/**************************************************************************/
/*  save_marker.h                                                         */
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

#include "scene/main/node.h"

// Put this node under any node to mark what of it is saved. The marker lists the properties of its parent to save. The
// parent can add more by having the methods `_get_save_data() -> Dictionary` and `_apply_save_data(data: Dictionary)`.
// SaveSystem.collect_state() gathers all markers of the running scene, SaveSystem.apply_state() puts the values back.
//
// What is restored is decided by the marker in the scene, never by the save file: a file can only change the
// properties the developer listed.
class SaveMarker : public Node {
	GDCLASS(SaveMarker, Node);

	String save_id;
	PackedStringArray properties;
	bool enabled = true;

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	static const char *GROUP_NAME;

	void set_save_id(const String &p_id) { save_id = p_id; }
	String get_save_id() const { return save_id; }
	void set_properties(const PackedStringArray &p_properties);
	PackedStringArray get_properties() const { return properties; }
	void set_enabled(bool p_enabled) { enabled = p_enabled; }
	bool is_enabled() const { return enabled; }

	// The id used in the save data: save_id, or the path of the parent in the scene tree when empty.
	String get_effective_id() const;

	Dictionary collect() const;
	// Returns the names of entries that were not applied, with the reason.
	PackedStringArray apply(const Dictionary &p_data);

#ifdef TOOLS_ENABLED
	PackedStringArray get_configuration_warnings() const override;
#endif
};
