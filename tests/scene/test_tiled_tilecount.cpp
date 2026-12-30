/**************************************************************************/
/*  test_tiled_tilecount.cpp                                              */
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

TEST_FORCE_LINK(test_tiled_tilecount)

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_TILED_IMPORTER_ENABLED

#include "core/object/class_db.h"
#include "core/object/ref_counted.h"

namespace TestTiledTilecount {

static String _map_with_tilecount(const String &p_tilecount) {
	return "{\"height\":2,\"width\":2,\"tileheight\":16,\"tilewidth\":16,\"orientation\":\"orthogonal\",\"type\":\"map\",\"version\":\"1.10\","
		   "\"layers\":[],\"tilesets\":[{\"columns\":2,\"firstgid\":1,\"image\":\"t.png\",\"imageheight\":32,\"imagewidth\":32,\"margin\":0,\"name\":\"t\","
		   "\"spacing\":0,\"tilecount\":" +
			p_tilecount + ",\"tileheight\":16,\"tilewidth\":16}]}";
}

TEST_CASE("[TiledImporter] Tilesets with an absurd tile count do not exhaust memory") {
	for (const String tilecount : { "4", "2000000000", "-5", "99999999999" }) {
		ERR_PRINT_OFF;
		Ref<RefCounted> tileson(Object::cast_to<RefCounted>(ClassDB::instantiate("TiledTileson")));
		REQUIRE(tileson.is_valid());
		// Only has to return; the result may be an error.
		tileson->call("parse_string", _map_with_tilecount(tilecount));
		ERR_PRINT_ON;
	}
}

} // namespace TestTiledTilecount

#endif // MODULE_TILED_IMPORTER_ENABLED
