/**************************************************************************/
/*  content_groups.h                                                      */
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

#include "core/io/resource.h"
#include "core/templates/vector.h"
#include "core/variant/typed_array.h"

// Godot-Noa: which files of a project belong to which content group, and under which address a game asks for them.
// The resources are small and also work at run time (when the game runs from the editor, addresses are resolved from them).

class ContentEntry : public Resource {
	GDCLASS(ContentEntry, Resource);

	String asset_path;
	String address;
	PackedStringArray labels;

protected:
	static void _bind_methods();

public:
	void set_asset_path(const String &p_path);
	String get_asset_path() const { return asset_path; }
	void set_address(const String &p_address);
	String get_address() const { return address; }
	void set_labels(const PackedStringArray &p_labels);
	PackedStringArray get_labels() const { return labels; }
};

class ContentGroup : public Resource {
	GDCLASS(ContentGroup, Resource);

public:
	enum Delivery {
		DELIVERY_BUNDLED, // In the main pack of the game (the group only gives its files addresses).
		DELIVERY_LOCAL_PACK, // Own pack file, shipped in the folder "content" next to the game.
		DELIVERY_REMOTE_PACK, // Own pack file that is put on a server and downloaded when needed.
	};

private:
	String group_name;
	Delivery delivery = DELIVERY_BUNDLED;
	TypedArray<ContentEntry> entries;

protected:
	static void _bind_methods();

public:
	void set_group_name(const String &p_name);
	String get_group_name() const { return group_name; }
	void set_delivery(Delivery p_delivery);
	Delivery get_delivery() const { return delivery; }
	void set_entries(const TypedArray<ContentEntry> &p_entries);
	TypedArray<ContentEntry> get_entries() const { return entries; }
};

VARIANT_ENUM_CAST(ContentGroup::Delivery);

class ContentGroups : public Resource {
	GDCLASS(ContentGroups, Resource);

	TypedArray<ContentGroup> groups;
	PackedStringArray keep_in_main_pack;

protected:
	static void _bind_methods();

public:
	// One file with its address, after folders are expanded.
	struct Item {
		String address;
		String path;
		String group;
		PackedStringArray labels;
	};

	static constexpr const char *SETTING_PATH = "godot_noa/content_packs/groups_file";
	static constexpr const char *DEFAULT_PATH = "res://content_groups.tres";

	static String get_default_path();
	static Ref<ContentGroups> load_default();

	void set_groups(const TypedArray<ContentGroup> &p_groups);
	TypedArray<ContentGroup> get_groups() const { return groups; }
	void set_keep_in_main_pack(const PackedStringArray &p_paths);
	PackedStringArray get_keep_in_main_pack() const { return keep_in_main_pack; }

	Ref<ContentGroup> find_group(const String &p_name) const;
	// Expands folders. r_problems gets one line per mistake (duplicate address or group name, missing file, bad name).
	Vector<Item> collect_items(Vector<String> *r_problems = nullptr) const;
	static bool is_valid_group_name(const String &p_name);
	// All files below a folder, without hidden and import side files.
	static void list_files(const String &p_dir, Vector<String> &r_files);
};
