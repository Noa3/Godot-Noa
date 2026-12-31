/**************************************************************************/
/*  test_yaml_documents.h                                                 */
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

#include "core/io/file_access.h"
#include "core/string/ustring.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

#include "modules/yaml/yaml.h"

// Longer documents of the kind games keep in YAML (bestiary, quests, settings, several documents in a file),
// read as a whole, checked value by value, and written back.
namespace TestYAMLDocuments {

static const char *BESTIARY = R"(# Creatures of the lower caves
defaults: &base
  hp: 10
  speed: 1.5
  loot: []
  tags: [cave, hostile]

creatures:
  - name: Cave rat
    <<: *base
    speed: 2.5
  - name: Stone golem
    <<: *base
    hp: 120
    speed: 0.5
    loot:
      - {item: granite, chance: 0.75}
      - {item: core, chance: 0.05}
    notes: |
      Slow, but hits hard.
      Weak to water.
  - name: "Ghost: the quiet one"
    <<: *base
    hp: 1
    tags: [cave, undead]
    flying: true
    shy: ~
    description: >
      Appears only
      when nobody looks.

      Really.
)";

static const char *QUEST = R"(---
id: find_the_key
steps:
  - say: Hello, traveller!
    choices:
      - text: "Who are you?"
        goto: 2
      - text: 'Goodbye'
        goto: end
  - say: |-
      I keep this door.
      Have you seen my key?
    set: {met_keeper: true, trust: 3}
reward: &gold 250
bonus: *gold
...
---
id: second_quest
steps: []
)";

static const char *SETTINGS = R"(window:
  size: [1280, 720]
  fullscreen: false
audio:
  master: 0.8
  music: 0.5
  mute_on_focus_loss: yes
keys:
  jump: Space
  fire: ["Mouse1", "Ctrl+F"]
version: 1.2.0
build: 0042
hex: 0xFF
big: 12345678901
negative: -17
exp: 1.5e3
)";

TEST_CASE("[YAMLDocuments] A bestiary with defaults, merge keys and block scalars") {
	Dictionary options;
	options["merge_keys"] = true;
	Ref<YAMLParseResult> result = YAML::parse_detailed(BESTIARY, options);
	INFO(result->get_error_string());
	REQUIRE(result->is_ok());
	const Dictionary root = result->get_data();
	const Array creatures = root["creatures"];
	REQUIRE(creatures.size() == 3);

	const Dictionary rat = creatures[0];
	CHECK(rat["name"] == Variant("Cave rat"));
	CHECK(rat["hp"] == Variant(int64_t(10)));
	CHECK(rat["speed"] == Variant(2.5)); // the own key wins over the merged one
	CHECK(Array(rat["tags"]).size() == 2);

	const Dictionary golem = creatures[1];
	CHECK(golem["hp"] == Variant(int64_t(120)));
	CHECK(Array(golem["loot"]).size() == 2);
	CHECK(Dictionary(Array(golem["loot"])[0])["item"] == Variant("granite"));
	CHECK(Dictionary(Array(golem["loot"])[1])["chance"] == Variant(0.05));
	CHECK(golem["notes"] == Variant("Slow, but hits hard.\nWeak to water.\n"));

	const Dictionary ghost = creatures[2];
	CHECK(ghost["name"] == Variant("Ghost: the quiet one"));
	CHECK(ghost["flying"] == Variant(true));
	CHECK(ghost.has("shy"));
	CHECK(ghost["shy"] == Variant());
	CHECK(ghost["description"] == Variant("Appears only when nobody looks.\nReally.\n"));

	// Without merge keys the "<<" entry stays what it is: a key like any other.
	const Dictionary plain = YAML::parse(BESTIARY);
	const Dictionary plain_rat = Array(plain["creatures"])[0];
	CHECK(plain_rat.has("<<"));
	CHECK_FALSE(plain_rat.has("hp"));
}

TEST_CASE("[YAMLDocuments] A quest file holds two documents") {
	const Array documents = YAML::parse_all(QUEST);
	REQUIRE(documents.size() == 2);
	const Dictionary first = documents[0];
	CHECK(first["id"] == Variant("find_the_key"));
	CHECK(first["reward"] == Variant(int64_t(250)));
	CHECK(first["bonus"] == Variant(int64_t(250)));
	const Array steps = first["steps"];
	REQUIRE(steps.size() == 2);
	const Dictionary hello = steps[0];
	CHECK(hello["say"] == Variant("Hello, traveller!"));
	const Array choices = hello["choices"];
	CHECK(Dictionary(choices[0])["text"] == Variant("Who are you?"));
	CHECK(Dictionary(choices[0])["goto"] == Variant(int64_t(2)));
	CHECK(Dictionary(choices[1])["goto"] == Variant("end"));
	CHECK(Dictionary(steps[1])["say"] == Variant("I keep this door.\nHave you seen my key?"));
	CHECK(Dictionary(Dictionary(steps[1])["set"])["trust"] == Variant(int64_t(3)));

	const Dictionary second = documents[1];
	CHECK(second["id"] == Variant("second_quest"));
	CHECK(Array(second["steps"]).is_empty());

	// parse() gives the first document only
	CHECK(Dictionary(YAML::parse(QUEST))["id"] == Variant("find_the_key"));
}

TEST_CASE("[YAMLDocuments] Settings keep their numbers as numbers and the rest as text") {
	const Dictionary settings = YAML::parse(SETTINGS);
	CHECK(Array(Dictionary(settings["window"])["size"]) == Array(Variant(Array({ 1280, 720 }))));
	CHECK(Dictionary(settings["window"])["fullscreen"] == Variant(false));
	CHECK(Dictionary(settings["audio"])["master"] == Variant(0.8));
	CHECK(Dictionary(settings["audio"])["mute_on_focus_loss"] == Variant("yes")); // YAML 1.2: only true/false
	CHECK(Dictionary(settings["keys"])["jump"] == Variant("Space"));
	CHECK(Array(Dictionary(settings["keys"])["fire"]).size() == 2);
	CHECK(settings["version"] == Variant("1.2.0"));
	CHECK(settings["build"] == Variant(int64_t(42)));
	CHECK(settings["hex"] == Variant(int64_t(255)));
	CHECK(settings["big"] == Variant(int64_t(12345678901)));
	CHECK(settings["negative"] == Variant(int64_t(-17)));
	CHECK(settings["exp"] == Variant(1500.0));
}

TEST_CASE("[YAMLDocuments] Writing a document and reading it again gives the same values") {
	Dictionary options;
	options["merge_keys"] = true;
	for (const char *text : { BESTIARY, SETTINGS }) {
		const Variant first = YAML::parse(text, options);
		const String written = YAML::stringify(first);
		Ref<YAMLParseResult> again = YAML::parse_detailed(written);
		INFO(written);
		REQUIRE(again->is_ok());
		CHECK(again->get_data() == first);
		// writing is stable: the second round gives the same text
		CHECK(YAML::stringify(again->get_data()) == written);
	}
	const Array documents = YAML::parse_all(QUEST);
	const Array back = YAML::parse_all(YAML::stringify_all(documents));
	CHECK(back == documents);
}

TEST_CASE("[YAMLDocuments] Files are read as a whole and report where they are wrong") {
	const String path = TestUtils::get_temp_path("yaml_documents_bestiary.yaml");
	{
		Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
		REQUIRE(f.is_valid());
		f->store_string(BESTIARY);
	}
	Dictionary options;
	options["merge_keys"] = true;
	Ref<YAMLParseResult> loaded = YAML::load_file_detailed(path, options);
	REQUIRE(loaded->is_ok());
	CHECK(Array(Dictionary(loaded->get_data())["creatures"]).size() == 3);

	const String broken_path = TestUtils::get_temp_path("yaml_documents_broken.yaml");
	{
		Ref<FileAccess> f = FileAccess::open(broken_path, FileAccess::WRITE);
		REQUIRE(f.is_valid());
		f->store_string("creatures:\n  - name: ok\n  - name: [unclosed\nnext: 1\n");
	}
	Ref<YAMLParseResult> broken = YAML::load_file_detailed(broken_path);
	CHECK_FALSE(broken->is_ok());
	CHECK(broken->get_error_line() >= 3);
	CHECK_FALSE(broken->get_error_string().is_empty());

	Ref<YAMLParseResult> missing = YAML::load_file_detailed(TestUtils::get_temp_path("yaml_documents_missing.yaml"));
	CHECK_FALSE(missing->is_ok());
}

TEST_CASE("[YAMLDocuments] A duplicated key is an error only when asked for") {
	const String text = "player:\n  name: A\n  hp: 5\n  hp: 6\n";
	CHECK(Dictionary(Dictionary(YAML::parse(text))["player"])["hp"] == Variant(int64_t(6))); // the last one wins
	Dictionary strict;
	strict["allow_duplicate_keys"] = false;
	Ref<YAMLParseResult> result = YAML::parse_detailed(text, strict);
	CHECK_FALSE(result->is_ok());
	CHECK(result->get_error_line() == 4);
	CHECK(result->get_error_string().contains("hp"));
}

} // namespace TestYAMLDocuments
