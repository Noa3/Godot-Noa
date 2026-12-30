/**************************************************************************/
/*  test_unity_yaml.h                                                     */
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

#include "../unity_yaml.h"

#include "tests/test_macros.h"

namespace TestUnityYAML {

static const char *SCENE_TEXT =
		"%YAML 1.1\n"
		"%TAG !u! tag:unity3d.com,2011:\n"
		"--- !u!1 &100\n"
		"GameObject:\n"
		"  m_ObjectHideFlags: 0\n"
		"  serializedVersion: 6\n"
		"  m_Component:\n"
		"  - component: {fileID: 101}\n"
		"  - component: {fileID: 102}\n"
		"  m_Name: Main Camera\n"
		"  m_IsActive: 1\n"
		"--- !u!4 &101\n"
		"Transform:\n"
		"  m_GameObject: {fileID: 100}\n"
		"  m_LocalRotation: {x: 0, y: 0.7071068, z: 0, w: 0.7071068}\n"
		"  m_LocalPosition: {x: 1.5, y: -2, z: 1e-05}\n"
		"  m_LocalScale: {x: 1, y: 1, z: 1}\n"
		"  m_Children: []\n"
		"  m_Father: {fileID: 0}\n"
		"--- !u!1001 &103 stripped\n"
		"PrefabInstance:\n"
		"  m_Modification:\n"
		"    m_Modifications:\n"
		"    - target: {fileID: 4300000, guid: 0000000000000000e000000000000000, type: 0}\n"
		"      propertyPath: m_Name\n"
		"      value: 007\n"
		"      objectReference: {fileID: 0}\n"
		"    - target: {fileID: 5, guid: abcdef0123456789abcdef0123456789, type: 3}\n"
		"      propertyPath: m_LocalPosition.x\n"
		"      value: -3.25\n"
		"      objectReference: {fileID: 0}\n"
		"    m_RemovedComponents: []\n"
		"  m_Text: \"line one \\\"quoted\\\" \\u00e9\"\n";

TEST_CASE("[UnityYAML] Multi-document parsing") {
	Vector<UnityYAML::Document> docs;
	CHECK(UnityYAML::parse_documents(SCENE_TEXT, docs) == OK);
	REQUIRE(docs.size() == 3);

	CHECK(docs[0].class_id == 1);
	CHECK(docs[0].file_id == 100);
	CHECK(docs[0].type_name == "GameObject");
	CHECK(String(docs[0].data["m_Name"]) == "Main Camera");
	Array components = docs[0].data["m_Component"];
	REQUIRE(components.size() == 2);
	Dictionary first = components[0];
	CHECK(UnityYAML::to_int(Dictionary(first["component"])["fileID"]) == 101);

	CHECK(docs[1].class_id == 4);
	Vector3 pos = UnityYAML::to_vector3(docs[1].data["m_LocalPosition"]);
	CHECK(pos.x == doctest::Approx(1.5));
	CHECK(pos.y == doctest::Approx(-2.0));
	CHECK(pos.z == doctest::Approx(1e-05));
	Quaternion rot = UnityYAML::to_quaternion(docs[1].data["m_LocalRotation"]);
	CHECK(rot.y == doctest::Approx(0.7071068));
	CHECK(Array(docs[1].data["m_Children"]).is_empty());

	CHECK(docs[2].class_id == 1001);
	CHECK(docs[2].stripped);
}

TEST_CASE("[UnityYAML] Block sequences with inline maps, GUIDs and numeric-looking strings") {
	Vector<UnityYAML::Document> docs;
	CHECK(UnityYAML::parse_documents(SCENE_TEXT, docs) == OK);
	REQUIRE(docs.size() == 3);

	Dictionary mod = docs[2].data["m_Modification"];
	Array mods = mod["m_Modifications"];
	REQUIRE(mods.size() == 2);
	Dictionary m0 = mods[0];
	Dictionary target = m0["target"];
	CHECK(target["guid"].get_type() == Variant::STRING);
	CHECK(String(target["guid"]) == "0000000000000000e000000000000000");
	CHECK(UnityYAML::to_int(target["fileID"]) == 4300000);
	CHECK(m0["value"].get_type() == Variant::STRING);
	CHECK(String(m0["value"]) == "007");
	CHECK(String(m0["propertyPath"]) == "m_Name");
	Dictionary m1 = mods[1];
	CHECK(UnityYAML::to_float(m1["value"]) == doctest::Approx(-3.25));
	CHECK(String(Dictionary(m1["target"])["guid"]) == "abcdef0123456789abcdef0123456789");

	CHECK(String(docs[2].data["m_Text"]) == String::utf8("line one \"quoted\" é"));
}

TEST_CASE("[UnityYAML] Wrapped scalars and flow collections do not end the enclosing blocks") {
	// Unity wraps long strings over several indented lines; the parser used to stop at the first continuation line and lose
	// everything after it (a dialogue database imported without its conversations).
	const String text =
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!114 &11400000\nMonoBehaviour:\n"
			"  m_Name: Database\n  version: 1\n"
			"  actors:\n"
			"  - id: 1\n    description: A long plain description that Unity wraps onto\n      a second line and then\n      a third line: with a colon\n    name: Hero\n"
			"  - id: 2\n    fields:\n    - {title: Pictures, value: first,\n      type: 4, typeString: CustomFieldType_Files}\n    name: Villain\n"
			"  items: []\n"
			"  conversations:\n  - id: 1\n    title: Area 1/Shirt\n";
	Vector<UnityYAML::Document> docs;
	REQUIRE(UnityYAML::parse_documents(text, docs) == OK);
	REQUIRE(docs.size() == 1);
	CHECK(docs[0].unparsed_lines == 0);
	Dictionary data = docs[0].data;
	Array actors = data["actors"];
	REQUIRE(actors.size() == 2);
	CHECK(String(Dictionary(actors[0])["description"]) == "A long plain description that Unity wraps onto a second line and then a third line: with a colon");
	CHECK(String(Dictionary(actors[0])["name"]) == "Hero");
	Array fields = Dictionary(actors[1])["fields"];
	REQUIRE(fields.size() == 1);
	CHECK(int(Dictionary(fields[0])["type"]) == 4);
	CHECK(String(Dictionary(actors[1])["name"]) == "Villain");
	CHECK(data.has("items"));
	Array conversations = data["conversations"];
	REQUIRE(conversations.size() == 1);
	CHECK(String(Dictionary(conversations[0])["title"]) == "Area 1/Shirt");
}

TEST_CASE("[UnityYAML] Meta files without document header") {
	const String meta =
			"fileFormatVersion: 2\n"
			"guid: 1a2b3c4d5e6f708192a3b4c5d6e7f801\n"
			"ModelImporter:\n"
			"  serializedVersion: 19301\n"
			"  fileIDToRecycleName:\n"
			"    100000: Cube\n"
			"    4300000: Cube\n"
			"  internalIDToNameTable:\n"
			"  - first:\n"
			"      74: 7400000\n"
			"    second: Idle\n";
	Dictionary d = UnityYAML::parse_map(meta);
	CHECK(String(d["guid"]) == "1a2b3c4d5e6f708192a3b4c5d6e7f801");
	Dictionary importer = d["ModelImporter"];
	Dictionary names = importer["fileIDToRecycleName"];
	CHECK(String(names["4300000"]) == "Cube");
	Array table = importer["internalIDToNameTable"];
	REQUIRE(table.size() == 1);
	CHECK(String(Dictionary(table[0])["second"]) == "Idle");
}

TEST_CASE("[UnityYAML] Mismatched flow brackets end instead of looping forever") {
	const char *texts[] = {
		"--- !u!1 &1\nGameObject:\n  m_List: [1, }\n",
		"--- !u!1 &1\nGameObject:\n  m_List: [1, 2, }, 3]\n",
		"--- !u!1 &1\nGameObject:\n  m_List: [{a: [}], b]\n",
		"--- !u!1 &1\nGameObject:\n  m_Map: {a: [1, }\n",
	};
	for (const char *text : texts) {
		Vector<UnityYAML::Document> docs;
		ERR_PRINT_OFF;
		UnityYAML::parse_documents(String(text), docs);
		ERR_PRINT_ON;
		// Only has to return.
		CHECK(docs.size() <= 1);
	}
}

} // namespace TestUnityYAML
