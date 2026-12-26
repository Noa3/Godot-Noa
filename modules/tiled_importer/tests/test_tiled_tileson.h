/**************************************************************************/
/*  test_tiled_tileson.h                                                  */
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

#include "core/object/class_db.h"
#include "core/object/ref_counted.h"
#include "core/io/json.h"
#include "tests/test_macros.h"

#include "modules/tiled_importer/tiled_dictionary_builder.h"

// Defined in tiled_tilemap_creator.cpp (the header needs the Tileson include path, which tests do not have).
void tiled_fill_tileson_defaults(Dictionary &p_dict);

namespace TestTiledTileson {

static String map_with(const String &p_layer_fields, const String &p_layer_tail = "\"data\":[1,1,1,1]", int p_columns = 2, bool p_infinite = false) {
	return vformat(R"({"type":"map","version":"1.10","tiledversion":"1.10.2","orientation":"orthogonal","renderorder":"right-down","width":2,"height":2,"tilewidth":16,"tileheight":16,"infinite":%s,"nextlayerid":2,"nextobjectid":1,"compressionlevel":-1,)", p_infinite ? "true" : "false") +
			vformat(R"("tilesets":[{"firstgid":1,"name":"t","tilewidth":16,"tileheight":16,"tilecount":4,"columns":%d,"spacing":0,"margin":0,"image":"t.png","imagewidth":32,"imageheight":32}],)", p_columns) +
			R"("layers":[{"type":"tilelayer","id":1,"name":"Ground","opacity":1,"visible":true,"x":0,"y":0,"width":2,"height":2,)" + p_layer_fields + p_layer_tail + "}]}";
}

static Ref<RefCounted> &parser_holder() {
	static Ref<RefCounted> holder;
	return holder;
}

static Ref<RefCounted> parse(const String &p_json) {
	// The parsed map points into the parser's data, so keep the parser alive until the next call.
	Ref<RefCounted> &parser = parser_holder();
	parser = Ref<RefCounted>(Object::cast_to<RefCounted>(ClassDB::instantiate("TiledTileson")));
	REQUIRE(parser.is_valid());
	ERR_PRINT_OFF;
	Ref<RefCounted> map = parser->call("parse_string", p_json);
	ERR_PRINT_ON;
	return map;
}

TEST_CASE("[Modules][TiledImporter] Maps with tiles that no tileset has still load") {
	CHECK(parse(map_with("")).is_valid());
	CHECK_MESSAGE(parse(map_with("", "\"data\":[1,99,2147483748,1]")).is_valid(), "Unknown tile numbers, plain and flipped.");
	CHECK_MESSAGE(parse(map_with("", "\"data\":[1,2147483649,1,1]")).is_valid(), "A flipped tile of the tileset.");
	CHECK_MESSAGE(parse(map_with("", "\"data\":[1,2147483649,1,1]", 0)).is_valid(), "A tileset without columns.");
}

TEST_CASE("[Modules][TiledImporter] Layers that cannot be read refuse the map") {
	// Four cells with the value 1: plain, and compressed with zlib.
	CHECK(parse(map_with("\"encoding\":\"base64\",\"compression\":\"\",", "\"data\":\"AQAAAAEAAAABAAAAAQAAAA==\"")).is_valid());
	CHECK_FALSE(parse(map_with("\"encoding\":\"base64\",\"compression\":\"zlib\",", "\"data\":\"eJxjZGBgYETCAAA4AAU=\"")).is_valid());

	const String chunks = R"("startx":0,"starty":0,"chunks":[{"x":0,"y":0,"width":2,"height":2,"data":%s}])";
	CHECK(parse(map_with("", vformat(chunks, "[1,1,1,1]"), 2, true)).is_valid());
	CHECK_FALSE(parse(map_with("\"encoding\":\"base64\",", vformat(chunks, "\"AQAAAAEAAAABAAAAAQAAAA==\""), 2, true)).is_valid());
}

// A map with one embedded tileset of 3 tiles: tile 0 and tile 2 carry collision/properties and tile 0 is animated.
static const char *TMJ_ANIMATED = R"({"type":"map","version":"1.10","tiledversion":"1.10.2","orientation":"orthogonal","renderorder":"right-down","width":3,"height":1,"tilewidth":16,"tileheight":16,"infinite":false,"nextlayerid":2,"nextobjectid":1,
"layers":[{"type":"tilelayer","id":1,"name":"L","opacity":1,"visible":true,"x":0,"y":0,"width":3,"height":1,"data":[1,2,3]}],
"tilesets":[{"firstgid":1,"name":"ts","tilewidth":16,"tileheight":16,"tilecount":3,"columns":3,"spacing":0,"margin":0,"image":"t.png","imagewidth":48,"imageheight":16,
"tiles":[{"id":0,"animation":[{"tileid":0,"duration":100},{"tileid":1,"duration":100}],"properties":[{"name":"p","type":"string","value":"hello"}]},
{"id":2,"properties":[{"name":"q","type":"string","value":"last"}]}]}]})";

static const char *TMX_ANIMATED = R"(<?xml version="1.0" encoding="UTF-8"?>
<map version="1.10" tiledversion="1.10.2" orientation="orthogonal" renderorder="right-down" width="3" height="1" tilewidth="16" tileheight="16" infinite="0" nextlayerid="2" nextobjectid="1">
 <tileset firstgid="1" name="ts" tilewidth="16" tileheight="16" tilecount="3" columns="3">
  <image source="t.png" width="48" height="16"/>
  <tile id="0">
   <properties><property name="p" value="hello"/></properties>
   <animation><frame tileid="0" duration="100"/><frame tileid="1" duration="100"/></animation>
  </tile>
  <tile id="2">
   <properties><property name="q" value="last"/></properties>
  </tile>
 </tileset>
 <layer id="1" name="L" width="3" height="1"><data encoding="csv">1,2,3</data></layer>
</map>)";

// Tileson lists every tile of the tileset (also those without data), so look tiles up by their id.
static Object *find_tile(const Array &p_tiles, int p_id) {
	for (int i = 0; i < p_tiles.size(); i++) {
		Object *tile = p_tiles[i];
		if (tile && int(tile->call("get_id")) == p_id) {
			return tile;
		}
	}
	return nullptr;
}

static void check_animated_map(const Ref<RefCounted> &p_map) {
	REQUIRE(p_map.is_valid());
	Array tilesets = p_map->call("get_tilesets");
	REQUIRE(tilesets.size() == 1);
	Object *tileset = tilesets[0];
	REQUIRE(tileset != nullptr);
	Array tiles = tileset->call("get_tiles");
	CHECK_MESSAGE(tiles.size() == 3, "One tile per tileset cell.");

	Object *first = find_tile(tiles, 0);
	Object *last = find_tile(tiles, 2);
	REQUIRE_MESSAGE(first != nullptr, "Tile ids are 0-based (first tile).");
	REQUIRE_MESSAGE(last != nullptr, "Tile ids are 0-based (last tile).");

	// Keep the returned reference alive while it is used.
	Ref<RefCounted> animation = first->call("get_animation");
	REQUIRE(animation.is_valid());
	Array frames = animation->call("get_frames");
	REQUIRE(frames.size() == 2);
	Object *frame0 = frames[0];
	Object *frame1 = frames[1];
	REQUIRE(frame0 != nullptr);
	REQUIRE(frame1 != nullptr);
	CHECK_MESSAGE(int(frame0->call("get_tile_id")) == 0, "First frame is the tile itself.");
	CHECK(int(frame1->call("get_tile_id")) == 1);

	Array first_props = first->call("get_properties");
	REQUIRE(first_props.size() == 1);
	Object *first_prop = first_props[0];
	REQUIRE(first_prop != nullptr);
	CHECK_MESSAGE(String(first_prop->call("get_value")) == "hello", "A property without type is a string.");
	Array last_props = last->call("get_properties");
	REQUIRE(last_props.size() == 1);
	Object *last_prop = last_props[0];
	REQUIRE(last_prop != nullptr);
	CHECK(String(last_prop->call("get_value")) == "last");
}

TEST_CASE("[Modules][TiledImporter] tmj: tile ids, animation frames and properties") {
	check_animated_map(parse(String(TMJ_ANIMATED)));
	parser_holder().unref();
}

TEST_CASE("[Modules][TiledImporter] tmx: tile ids, animation frames and properties without type") {
	const CharString xml = String(TMX_ANIMATED).utf8();
	PackedByteArray bytes;
	bytes.resize(xml.length());
	memcpy(bytes.ptrw(), xml.get_data(), xml.length());
	ERR_PRINT_OFF;
	Dictionary dict = TiledDictionaryBuilder::get_dictionary(bytes, "res://test.tmx");
	ERR_PRINT_ON;
	REQUIRE(!dict.is_empty());
	tiled_fill_tileson_defaults(dict);
	check_animated_map(parse(JSON::stringify(dict)));
	parser_holder().unref();
}

} // namespace TestTiledTileson
