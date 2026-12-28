/**************************************************************************/
/*  test_savegame.h                                                       */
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

#include "../player_prefs.h"
#include "../save_container.h"
#include "../save_marker.h"
#include "../save_storage.h"
#include "../save_system.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/marshalls.h"
#include "core/object/callable_mp.h"
#include "scene/2d/node_2d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestSaveGame {

static String fresh_dir(const String &p_name) {
	const String dir = TestUtils::get_temp_path("savegame_test_" + p_name);
	DirAccess::make_dir_recursive_absolute(dir);
	Ref<DirAccess> da = DirAccess::open(dir);
	if (da.is_valid()) {
		da->erase_contents_recursive();
	}
	return dir;
}

static Dictionary sample_data() {
	Dictionary d;
	d["gold"] = 1250;
	d["name"] = "Ayla";
	d["position"] = Vector3(1, 2, 3);
	Array items;
	items.push_back("sword");
	items.push_back(Dictionary());
	d["items"] = items;
	return d;
}

static Vector<uint8_t> read_all(const String &p_path) {
	return FileAccess::get_file_as_bytes(p_path);
}

static void write_all(const String &p_path, const Vector<uint8_t> &p_bytes) {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
	REQUIRE(f.is_valid());
	f->store_buffer(p_bytes);
}

static void reset_system(const String &p_dir) {
	SaveSystem *s = SaveSystem::get_singleton();
	s->flush();
	s->clear_migrations();
	s->set_current_version(1);
	s->set_save_directory(p_dir);
}

TEST_CASE("[SaveGame] container round trip, compression and damage detection") {
	SaveContainerHeader header;
	header.display_name = "Slot A";
	header.saved_at = 1700000000;
	header.play_time = 12.5;
	header.version = 3;
	header.sequence = 7;
	Dictionary meta;
	meta["level"] = "forest";
	header.metadata = meta;

	Dictionary data = sample_data();
	for (int i = 0; i < 300; i++) {
		data["filler_" + itos(i)] = "the same text again and again";
	}
	Vector<uint8_t> raw;
	String message;
	REQUIRE(SaveContainer::encode_payload(data, 1 << 24, raw, message) == OK);

	Vector<uint8_t> file;
	REQUIRE(SaveContainer::build(header, raw, true, file, message) == OK);
	CHECK(file.size() < raw.size()); // Compressed.

	SaveContainerHeader parsed;
	Vector<uint8_t> raw_back;
	REQUIRE(SaveContainer::parse_file(file, 1 << 24, parsed, raw_back, message) == OK);
	CHECK(parsed.display_name == "Slot A");
	CHECK(parsed.version == 3);
	CHECK(parsed.sequence == 7);
	CHECK(parsed.play_time == 12.5);
	CHECK(String(parsed.metadata["level"]) == "forest");
	CHECK(raw_back == raw);
	Dictionary data_back;
	REQUIRE(SaveContainer::decode_payload(raw_back, data_back, message) == OK);
	CHECK(data_back == data);

	SUBCASE("a cut off file is refused") {
		Vector<uint8_t> cut = file;
		cut.resize(file.size() - 10);
		SaveContainerHeader h;
		Vector<uint8_t> r;
		CHECK(SaveContainer::parse_file(cut, 1 << 24, h, r, message) == ERR_FILE_CORRUPT);
	}
	SUBCASE("one changed byte is refused") {
		for (int at : { 3, 25, (int)file.size() / 2, (int)file.size() - 40 }) {
			Vector<uint8_t> bad = file;
			bad.write[at] ^= 0x40;
			SaveContainerHeader h;
			Vector<uint8_t> r;
			ERR_PRINT_OFF;
			CHECK(SaveContainer::parse_file(bad, 1 << 24, h, r, message) != OK);
			ERR_PRINT_ON;
		}
	}
	SUBCASE("a file that claims more data than allowed is refused before it is unpacked") {
		SaveContainerHeader h;
		Vector<uint8_t> r;
		CHECK(SaveContainer::parse_file(file, 100, h, r, message) == ERR_OUT_OF_MEMORY);
	}
	SUBCASE("a file of another format is not recognized") {
		Vector<uint8_t> other;
		other.resize(200);
		other.fill(0x41);
		SaveContainerHeader h;
		Vector<uint8_t> r;
		CHECK(SaveContainer::parse_file(other, 1 << 24, h, r, message) == ERR_FILE_UNRECOGNIZED);
	}
}

TEST_CASE("[SaveGame] objects and other unsafe values never enter or leave a save") {
	String message;
	Vector<uint8_t> raw;

	Node *node = memnew(Node);
	Dictionary with_object;
	with_object["a"] = Dictionary();
	Dictionary inner = with_object["a"];
	inner["thing"] = node;
	CHECK(SaveContainer::encode_payload(with_object, 1 << 20, raw, message) == ERR_INVALID_DATA);
	CHECK(message.contains("[a][thing]"));

	Dictionary with_callable;
	with_callable["f"] = callable_mp_static(&TestSaveGame::fresh_dir).bind(String());
	CHECK(SaveContainer::encode_payload(with_callable, 1 << 20, raw, message) == ERR_INVALID_DATA);

	Dictionary with_rid;
	with_rid["r"] = RID::from_uint64(5);
	CHECK(SaveContainer::encode_payload(with_rid, 1 << 20, raw, message) == ERR_INVALID_DATA);

	Array typed;
	typed.set_typed(Variant::OBJECT, StringName("Node"), Variant());
	Dictionary with_typed;
	with_typed["t"] = typed;
	CHECK(SaveContainer::encode_payload(with_typed, 1 << 20, raw, message) == ERR_INVALID_DATA);

	// A forged file whose payload holds an "object by id" entry: the check sum is valid but the data is still refused.
	{
		Dictionary forged = with_object;
		int len = 0;
		REQUIRE(encode_variant(Variant(forged), nullptr, len, false) == OK);
		Vector<uint8_t> bytes;
		bytes.resize(len);
		REQUIRE(encode_variant(Variant(forged), bytes.ptrw(), len, false) == OK);
		Dictionary decoded;
		ERR_PRINT_OFF;
		CHECK(SaveContainer::decode_payload(bytes, decoded, message) == ERR_FILE_CORRUPT);
		ERR_PRINT_ON;
		CHECK(decoded.is_empty());
	}
	memdelete(node);

	// Itself nested in itself.
	Dictionary loop;
	loop["self"] = loop;
	CHECK(SaveContainer::encode_payload(loop, 1 << 20, raw, message) == ERR_INVALID_DATA);
	loop.clear(); // Break the reference cycle, otherwise the dictionary leaks.
}

TEST_CASE("[SaveGame] slot ids are safe file names") {
	CHECK(SaveSystem::is_valid_slot_id("slot1"));
	CHECK(SaveSystem::is_valid_slot_id("auto-save_2"));
	CHECK_FALSE(SaveSystem::is_valid_slot_id(""));
	CHECK_FALSE(SaveSystem::is_valid_slot_id("../escape"));
	CHECK_FALSE(SaveSystem::is_valid_slot_id("a/b"));
	CHECK_FALSE(SaveSystem::is_valid_slot_id("Slot1")); // Upper case would collide on Windows and macOS.
	CHECK_FALSE(SaveSystem::is_valid_slot_id("con"));
	CHECK_FALSE(SaveSystem::is_valid_slot_id("a.b"));
	CHECK_FALSE(SaveSystem::is_valid_slot_id(String("x").repeat(65)));
}

TEST_CASE("[SaveGame] save, list, load, copy and delete slots") {
	const String dir = fresh_dir("slots");
	reset_system(dir);
	SaveSystem *s = SaveSystem::get_singleton();

	Dictionary options;
	options["display_name"] = "Chapter 1: Arrival";
	options["play_time"] = 3600.0;
	Dictionary meta;
	meta["level"] = 3;
	options["metadata"] = meta;
	Ref<Image> thumb = Image::create_empty(640, 360, false, Image::FORMAT_RGB8);
	thumb->fill(Color(0.2, 0.4, 0.8));
	options["thumbnail"] = thumb;

	REQUIRE(s->save_slot("slot1", sample_data(), options) == OK);
	REQUIRE(s->save_slot("slot2", sample_data()) == OK);
	CHECK(s->save_slot("Bad Name", sample_data()) == ERR_INVALID_PARAMETER);

	CHECK(s->has_slot("slot1"));
	CHECK_FALSE(s->has_slot("slot3"));

	TypedArray<SaveSlotInfo> list = s->list_slots();
	REQUIRE(list.size() == 2);

	Ref<SaveSlotInfo> info = s->get_slot_info("slot1");
	REQUIRE(info.is_valid());
	CHECK(info->get_display_name() == "Chapter 1: Arrival");
	CHECK(info->get_play_time() == 3600.0);
	CHECK(int(info->get_metadata()["level"]) == 3);
	CHECK(info->has_thumbnail());
	Ref<Image> thumb_back = info->get_thumbnail();
	REQUIRE(thumb_back.is_valid());
	CHECK(thumb_back->get_width() == 256); // Shrunk to the project setting.
	CHECK(info->get_save_version() == 1);

	Ref<SaveLoadResult> result = s->load_slot("slot1");
	REQUIRE(result->is_ok());
	CHECK(result->get_data() == sample_data());
	CHECK(result->get_source() == "main");
	CHECK(result->get_migrated_from() == -1);

	CHECK(s->load_slot("nothing")->get_error() == ERR_FILE_NOT_FOUND);

	REQUIRE(s->copy_slot("slot1", "slot3") == OK);
	Ref<SaveLoadResult> copy = s->load_slot("slot3");
	REQUIRE(copy->is_ok());
	CHECK(copy->get_data() == sample_data());
	CHECK(copy->get_info()->get_display_name() == "Chapter 1: Arrival");

	CHECK(s->delete_slot("slot2") == OK);
	CHECK(s->delete_slot("slot2") == ERR_FILE_NOT_FOUND);
	CHECK(s->list_slots().size() == 2);
}

TEST_CASE("[SaveGame] a damaged or half written file falls back to the last good one") {
	const String dir = fresh_dir("recovery");
	reset_system(dir);
	SaveSystem *s = SaveSystem::get_singleton();
	const String base = s->get_slot_path("hero");

	Dictionary first;
	first["turn"] = 1;
	Dictionary second;
	second["turn"] = 2;
	Dictionary third;
	third["turn"] = 3;
	REQUIRE(s->save_slot("hero", first) == OK);
	REQUIRE(s->save_slot("hero", second) == OK);
	REQUIRE(FileAccess::exists(SaveStorage::backup_path(base, 1)));

	SUBCASE("main file is cut off") {
		Vector<uint8_t> bytes = read_all(base);
		bytes.resize(bytes.size() / 2);
		write_all(base, bytes);
		Ref<SaveLoadResult> r = s->load_slot("hero");
		REQUIRE(r->is_ok());
		CHECK(int(r->get_data()["turn"]) == 1);
		CHECK(r->get_source() == "backup");
		CHECK(r->get_damaged_files() == 1);
		CHECK(s->get_slot_info("hero")->is_recovered());

		// The next save does not let the damaged file replace the good backup.
		REQUIRE(s->save_slot("hero", third) == OK);
		CHECK(int(s->load_slot("hero")->get_data()["turn"]) == 3);
		CHECK(FileAccess::exists(SaveStorage::corrupt_path(base)));
		Ref<SaveLoadResult> b = s->load_slot("hero");
		CHECK(b->get_source() == "main");
		CHECK(b->get_damaged_files() == 0);
	}
	SUBCASE("main file is missing and a complete temporary file is left (crash while swapping)") {
		// Simulate: the new file was written and checked, the old one already moved away, the rename never happened.
		DirAccess::rename_absolute(base, SaveStorage::temp_path(base));
		Ref<SaveLoadResult> r = s->load_slot("hero");
		REQUIRE(r->is_ok());
		CHECK(int(r->get_data()["turn"]) == 2);
		CHECK(r->get_source() == "temporary");
	}
	SUBCASE("a half written temporary file is ignored") {
		Vector<uint8_t> bytes = read_all(base);
		bytes.resize(bytes.size() - 5);
		write_all(SaveStorage::temp_path(base), bytes);
		Ref<SaveLoadResult> r = s->load_slot("hero");
		REQUIRE(r->is_ok());
		CHECK(int(r->get_data()["turn"]) == 2);
		CHECK(r->get_source() == "main");
		CHECK(r->get_damaged_files() == 1);
	}
	SUBCASE("every file is damaged") {
		write_all(base, Vector<uint8_t>({ 1, 2, 3 }));
		write_all(SaveStorage::backup_path(base, 1), Vector<uint8_t>({ 4, 5, 6 }));
		Ref<SaveLoadResult> r = s->load_slot("hero");
		CHECK_FALSE(r->is_ok());
		CHECK(r->get_data().is_empty());
		CHECK(r->get_damaged_files() == 2);
		TypedArray<SaveSlotInfo> list = s->list_slots();
		REQUIRE(list.size() == 1);
		CHECK(Ref<SaveSlotInfo>(list[0])->is_damaged());
	}
}

static Variant migrate_one_to_two(Dictionary p_data) {
	Dictionary out = p_data.duplicate(true);
	out["gold"] = p_data["coins"];
	out.erase("coins");
	return out;
}

static Variant migrate_two_to_three(Dictionary p_data) {
	Dictionary out = p_data.duplicate(true);
	out["inventory"] = Array();
	return out;
}

TEST_CASE("[SaveGame] old saves are upgraded when loaded") {
	const String dir = fresh_dir("migration");
	reset_system(dir);
	SaveSystem *s = SaveSystem::get_singleton();

	Dictionary old_data;
	old_data["coins"] = 40;
	REQUIRE(s->save_slot("old", old_data) == OK); // Version 1.

	s->set_current_version(3);
	SUBCASE("missing step") {
		s->add_migration(1, callable_mp_static(&migrate_one_to_two));
		Ref<SaveLoadResult> r = s->load_slot("old");
		CHECK(r->get_error() == ERR_UNAVAILABLE);
		CHECK(r->get_message().contains("2 to 3"));
		// The raw data can still be read on request.
		Dictionary raw_options;
		raw_options["migrate"] = false;
		CHECK(s->load_slot("old", raw_options)->is_ok());
	}
	SUBCASE("complete chain") {
		s->add_migration(1, callable_mp_static(&migrate_one_to_two));
		s->add_migration(2, callable_mp_static(&migrate_two_to_three));
		Ref<SaveLoadResult> r = s->load_slot("old");
		REQUIRE(r->is_ok());
		CHECK(r->get_migrated_from() == 1);
		CHECK(int(r->get_data()["gold"]) == 40);
		CHECK_FALSE(r->get_data().has("coins"));
		CHECK(r->get_data().has("inventory"));
		// Loading does not rewrite the file: the old version is still on disk.
		CHECK(s->get_slot_info("old")->get_save_version() == 1);
		// Saving again stores the new version.
		REQUIRE(s->save_slot("old", r->get_data()) == OK);
		CHECK(s->get_slot_info("old")->get_save_version() == 3);
		CHECK(s->load_slot("old")->get_migrated_from() == -1);
	}
	SUBCASE("a save from a newer game is not touched") {
		s->set_current_version(1);
		Dictionary options;
		options["version"] = 5;
		REQUIRE(s->save_slot("future", old_data, options) == OK);
		Ref<SaveLoadResult> r = s->load_slot("future");
		CHECK(r->get_error() == ERR_FILE_UNRECOGNIZED);
		CHECK(r->get_info().is_valid());
	}
	s->clear_migrations();
	s->set_current_version(1);
}

TEST_CASE("[SaveGame] background saves are written in order and the last one wins") {
	const String dir = fresh_dir("async");
	reset_system(dir);
	SaveSystem *s = SaveSystem::get_singleton();

	for (int i = 1; i <= 20; i++) {
		Dictionary d;
		d["n"] = i;
		d["padding"] = String("x").repeat(20000);
		REQUIRE(s->save_slot_async("auto", d) == OK);
	}
	CHECK(s->flush(10000));
	CHECK(s->get_pending_count() == 0);
	Ref<SaveLoadResult> r = s->load_slot("auto");
	REQUIRE(r->is_ok());
	CHECK(int(r->get_data()["n"]) == 20);

	// Asking for a load right after a queued save sees that save.
	Dictionary d;
	d["n"] = 99;
	REQUIRE(s->save_slot_async("auto", d) == OK);
	CHECK(int(s->load_slot("auto")->get_data()["n"]) == 99);
}

TEST_CASE("[SaveGame] exporting and importing slot data checks the file") {
	const String dir = fresh_dir("exchange");
	reset_system(dir);
	SaveSystem *s = SaveSystem::get_singleton();
	REQUIRE(s->save_slot("a", sample_data()) == OK);
	PackedByteArray bytes = s->export_slot_data("a");
	REQUIRE_FALSE(bytes.is_empty());
	CHECK(s->import_slot_data("b", bytes) == OK);
	CHECK(s->load_slot("b")->get_data() == sample_data());

	bytes.write[bytes.size() / 2] ^= 1;
	ERR_PRINT_OFF;
	CHECK(s->import_slot_data("c", bytes) != OK);
	ERR_PRINT_ON;
	CHECK_FALSE(s->has_slot("c"));
}

TEST_CASE("[SaveGame][SceneTree] markers save listed properties only") {
	const String dir = fresh_dir("markers");
	reset_system(dir);
	SaveSystem *s = SaveSystem::get_singleton();

	Node2D *player = memnew(Node2D);
	player->set_name("Player");
	SaveMarker *marker = memnew(SaveMarker);
	marker->set_save_id("player");
	PackedStringArray props;
	props.push_back("position");
	props.push_back("scale:x");
	marker->set_properties(props);
	player->add_child(marker);
	SceneTree::get_singleton()->get_root()->add_child(player);

	player->set_position(Vector2(10, 20));
	player->set_scale(Vector2(2, 3));
	player->set_rotation(1.0);

	Dictionary state = s->collect_state();
	REQUIRE(state.has("player"));
	REQUIRE(s->save_slot("scene", state) == OK);

	player->set_position(Vector2());
	player->set_scale(Vector2(1, 1));
	player->set_rotation(0.0);

	Ref<SaveLoadResult> r = s->load_slot("scene");
	REQUIRE(r->is_ok());
	Dictionary loaded = r->get_data();
	// A forged entry for a property the scene did not list is ignored.
	Dictionary entry = loaded["player"];
	Dictionary values = entry["p"];
	values["rotation"] = 3.0;
	values["scale:x"] = "not a number";
	Dictionary report = s->apply_state(loaded);

	CHECK(player->get_position() == Vector2(10, 20));
	CHECK(player->get_rotation() == 0.0);
	CHECK(player->get_scale() == Vector2(1, 1)); // Wrong type: skipped.
	CHECK(PackedStringArray(report["applied"]).size() == 1);
	CHECK(PackedStringArray(report["skipped"]).size() == 1);

	loaded["ghost"] = Dictionary();
	report = s->apply_state(loaded);
	CHECK(PackedStringArray(report["missing_in_scene"]).size() == 1);

	SceneTree::get_singleton()->get_root()->remove_child(player);
	memdelete(player);
}

TEST_CASE("[SaveGame] PlayerPrefs keep typed values between runs") {
	const String dir = fresh_dir("prefs");
	PlayerPrefs *prefs = PlayerPrefs::get_singleton();
	SaveSystem::get_singleton()->flush();
	prefs->set_file_path(dir.path_join("prefs.save"));

	CHECK(prefs->get_int("volume", 7) == 7);
	CHECK_FALSE(prefs->has_key("volume"));
	prefs->set_int("volume", 3);
	prefs->set_float("sensitivity", 0.5);
	prefs->set_string("player", "Ayla");
	prefs->set_bool("tutorial_done", true);
	CHECK(prefs->is_dirty());
	prefs->save(true);
	CHECK_FALSE(prefs->is_dirty());

	// Forget everything in memory and read the file again.
	prefs->set_file_path(dir.path_join("other.save"));
	CHECK_FALSE(prefs->has_key("volume"));
	prefs->set_file_path(dir.path_join("prefs.save"));
	CHECK(prefs->get_int("volume") == 3);
	CHECK(prefs->get_float("sensitivity") == 0.5);
	CHECK(prefs->get_string("player") == "Ayla");
	CHECK(prefs->get_bool("tutorial_done"));
	CHECK(prefs->get_keys().size() == 4);

	// A value of another type counts as not set.
	CHECK(prefs->get_string("volume", "none") == "none");
	CHECK(prefs->get_int("player", -1) == -1);

	prefs->delete_key("volume");
	CHECK_FALSE(prefs->has_key("volume"));
	prefs->delete_all();
	prefs->save(true);
	prefs->set_file_path(dir.path_join("prefs.save"));
	CHECK(prefs->get_keys().is_empty());
	prefs->set_file_path(String());
}

} // namespace TestSaveGame
