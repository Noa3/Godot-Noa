/**************************************************************************/
/*  test_import_memory_estimate.cpp                                       */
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

TEST_FORCE_LINK(test_import_memory_estimate)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "editor/import/3d/resource_importer_scene.h"
#include "tests/test_utils.h"

namespace TestImportMemoryEstimate {

static void _write_file(const String &p_path, const String &p_text) {
	Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::WRITE);
	REQUIRE(file.is_valid());
	file->store_string(p_text);
}

TEST_CASE("[Editor][ImportMemory] A .gltf estimate counts its .bin and picture files") {
	const String dir = TestUtils::get_temp_path("import_memory_estimate");
	DirAccess::make_dir_recursive_absolute(dir);

	const String json = R"({"asset":{"version":"2.0"},"buffers":[{"uri":"data.bin","byteLength":1000},{"uri":"data:application/octet-stream;base64,AAAA","byteLength":3}],"images":[{"uri":"pic%201.png"}]})";
	_write_file(dir.path_join("scene.gltf"), json);
	_write_file(dir.path_join("data.bin"), String("x").repeat(1000));
	_write_file(dir.path_join("pic 1.png"), String("y").repeat(500));

	Ref<ResourceImporterScene> importer;
	importer.instantiate();
	const uint64_t gltf_size = FileAccess::open(dir.path_join("scene.gltf"), FileAccess::READ)->get_length();
	CHECK(importer->get_import_memory_estimate(dir.path_join("scene.gltf")) == (gltf_size + 1000 + 500) * 30);
	CHECK(importer->get_import_memory_estimate(dir.path_join("missing.gltf")) == 0);
}

} // namespace TestImportMemoryEstimate

#endif // TOOLS_ENABLED
