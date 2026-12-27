/**************************************************************************/
/*  test_tiled_paths.cpp                                                  */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_tiled_paths)

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_TILED_IMPORTER_ENABLED

#include "core/object/class_db.h"
#include "core/object/ref_counted.h"

namespace TestTiledPaths {

TEST_CASE("[TiledImporter] Missing or unusable file paths fail without ending the program") {
	// Paths this long make std::filesystem throw, which used to terminate the whole program.
	const Vector<String> paths = { "", "res://does_not_exist.json", "/does/not/exist.tmj", String("x").repeat(5000) };

	for (const String &path : paths) {
		ERR_PRINT_OFF;
		Ref<RefCounted> tileson(Object::cast_to<RefCounted>(ClassDB::instantiate("TiledTileson")));
		REQUIRE(tileson.is_valid());
		Object *map = tileson->call("parse_file", path);
		CHECK(map == nullptr);

		Ref<RefCounted> project(Object::cast_to<RefCounted>(ClassDB::instantiate("TiledProject")));
		REQUIRE(project.is_valid());
		CHECK(project->call("parse", path) == Variant(false));

		Ref<RefCounted> world(Object::cast_to<RefCounted>(ClassDB::instantiate("TiledWorld")));
		REQUIRE(world.is_valid());
		world->call("parse", path);
		ERR_PRINT_ON;
	}
}

} // namespace TestTiledPaths

#endif // MODULE_TILED_IMPORTER_ENABLED
