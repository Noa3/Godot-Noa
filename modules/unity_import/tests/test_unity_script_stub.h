/**************************************************************************/
/*  test_unity_script_stub.h                                              */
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

#include "../unity_script_stub.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "tests/test_macros.h"

namespace TestUnityScriptStub {

TEST_CASE("[UnityScriptStub] types and signatures stay, bodies and initializers go") {
	const String src =
			"using System;\n"
			"using UnityEngine;\n"
			"#if UNITY_EDITOR\n"
			"using UnityEditor;\n"
			"#endif\n"
			"namespace Game.Core {\n"
			"  public enum Mode { A, [Tooltip(\"x\")] B = 2 }\n"
			"  public interface IThing { int Value { get; } void Go(); }\n"
			"  [Serializable] public class Settings { public float volume = 0.5f; public const string Key = \"k;{\"; }\n"
			"  [RequireComponent(typeof(Rigidbody))]\n"
			"  public class Hero : MonoBehaviour, IThing {\n"
			"    [SerializeField] private int hp = 10, mana;\n"
			"    public static readonly Vector3 Up = new Vector3(0, 1, 0);\n"
			"    public event Action<int> Died;\n"
			"    public int Value { get { return hp; } set { hp = value; } }\n"
			"    public float Speed => Mathf.Sqrt(2f); // a comment with a { brace\n"
			"    public string Name { get; private set; } = \"hero\";\n"
			"    public Hero() : base() { hp = 1; }\n"
			"    void Awake() { if (hp > 0) { Debug.Log(\"}\"); } }\n"
			"    public bool TryFind(string key, out Settings found, int n = 3) { found = null; return false; }\n"
			"    public IEnumerator<float> Tick() { yield return 1f; }\n"
			"    public async Task<int> LoadAsync() { await Task.Delay(1); return 3; }\n"
			"    public (int a, int b) Pair() { return (1, 2); }\n"
			"    public static Hero operator +(Hero a, Hero b) { return a; }\n"
			"    public T Make<T>(T seed) where T : class, new() { return seed; }\n"
			"    public void Go() { }\n"
			"    public class Nested { public int X; }\n"
			"  }\n"
			"}\n";
	const String stub = UnityScriptStub::make(src);
	REQUIRE_FALSE(stub.is_empty());
	CHECK(stub.contains("using UnityEngine;"));
	CHECK_FALSE(stub.contains("UnityEditor"));
	CHECK(stub.contains("namespace Game.Core {"));
	CHECK(stub.contains("public enum Mode { A, B = 2 }"));
	CHECK(stub.contains("public interface IThing { int Value { get; } void Go(); }"));
	CHECK(stub.contains("[Serializable] public class Settings {"));
	CHECK(stub.contains("public float volume;"));
	CHECK(stub.contains("public const string Key = \"k;{\";"));
	CHECK_FALSE(stub.contains("RequireComponent"));
	CHECK(stub.contains("public class Hero : MonoBehaviour, IThing {"));
	CHECK(stub.contains("private int hp;"));
	CHECK(stub.contains("public static readonly Vector3 Up;"));
	CHECK(stub.contains("public event Action<int> Died;"));
	CHECK(stub.contains("public int Value { get => default; set { } }"));
	CHECK(stub.contains("public float Speed { get => default; }"));
	CHECK(stub.contains("public string Name { get; private set; }"));
	CHECK(stub.contains("public Hero() { }"));
	CHECK(stub.contains("void Awake() { UnityEngine.UnityStub.Called(\"Hero.Awake\"); }"));
	CHECK(stub.contains("public bool TryFind(string key, out Settings found, int n = 3) { UnityEngine.UnityStub.Called(\"Hero.TryFind\"); found = default; return default; }"));
	CHECK(stub.contains("public IEnumerator<float> Tick() { UnityEngine.UnityStub.Called(\"Hero.Tick\"); yield break; }"));
	CHECK(stub.contains("public Task<int> LoadAsync() { UnityEngine.UnityStub.Called(\"Hero.LoadAsync\"); return System.Threading.Tasks.Task.FromResult<int>(default); }"));
	CHECK(stub.contains("public (int a, int b) Pair() {"));
	CHECK(stub.contains("public static Hero operator +(Hero a, Hero b) {"));
	CHECK(stub.contains("public T Make<T>(T seed) where T : class, new() {"));
	CHECK(stub.contains("public class Nested {"));
	CHECK(stub.contains("public int X;"));
	// Nothing of the bodies is left.
	CHECK_FALSE(stub.contains("Debug.Log"));
	CHECK_FALSE(stub.contains("Mathf.Sqrt"));
	CHECK_FALSE(stub.contains("new Vector3"));
	CHECK_FALSE(stub.contains("Task.Delay"));
}

TEST_CASE("[UnityScriptStub] a file without a type gives no stub") {
	CHECK(UnityScriptStub::make("using System;\n// nothing here\n").is_empty());
}

// A manual check on real source: UNITY_STUB_DUMP=in_dir:out_dir writes the stub of every .cs file of in_dir to out_dir.
TEST_CASE("[UnityScriptStub] dump (manual)") {
	const String spec = OS::get_singleton()->get_environment("UNITY_STUB_DUMP");
	if (spec.is_empty()) {
		return;
	}
	const Vector<String> parts = spec.split("::");
	REQUIRE(parts.size() == 2);
	Vector<String> todo;
	todo.push_back(parts[0]);
	int count = 0;
	while (!todo.is_empty()) {
		const String dir = todo[todo.size() - 1];
		todo.resize(todo.size() - 1);
		Ref<DirAccess> d = DirAccess::open(dir);
		if (d.is_null()) {
			continue;
		}
		d->list_dir_begin();
		for (String f = d->get_next(); !f.is_empty(); f = d->get_next()) {
			if (f.begins_with(".")) {
				continue;
			}
			if (d->current_is_dir()) {
				todo.push_back(dir.path_join(f));
			} else if (f.ends_with(".cs")) {
				const String stub = UnityScriptStub::make(FileAccess::get_file_as_string(dir.path_join(f)));
				if (stub.is_empty()) {
					continue;
				}
				const String dest = parts[1].path_join(itos(count++) + "_" + f);
				DirAccess::make_dir_recursive_absolute(parts[1]);
				Ref<FileAccess> o = FileAccess::open(dest, FileAccess::WRITE);
				if (o.is_valid()) {
					o->store_string(stub);
				}
			}
		}
		d->list_dir_end();
	}
	print_line(vformat("stubs written: %d", count));
}

} // namespace TestUnityScriptStub
