/**************************************************************************/
/*  test_sqlite_access.cpp                                                */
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

TEST_FORCE_LINK(test_sqlite_access)

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_SQLITE3_ENABLED

#include "modules/sqlite3/godot_sqlite.h"

namespace TestSQLiteAccess {

TEST_CASE("[SQLiteAccess] open_buffered rejects a size that does not match the buffer") {
	Ref<SQLiteAccess> sqlite;
	sqlite.instantiate();

	PackedByteArray buffer;
	buffer.resize(8);
	buffer.fill(0);

	for (int64_t size : { (int64_t)-1, (int64_t)9, (int64_t)64, (int64_t)INT32_MAX }) {
		ERR_PRINT_OFF;
		const bool opened = sqlite->open_buffered("test.db", buffer, size);
		ERR_PRINT_ON;
		CHECK_FALSE(opened);
	}
}

} // namespace TestSQLiteAccess

#endif // MODULE_SQLITE3_ENABLED
