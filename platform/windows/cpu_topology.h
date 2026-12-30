/**************************************************************************/
/*  cpu_topology.h                                                        */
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

#include "core/typedefs.h"

#include <string.h>

// Reading the buffer that GetLogicalProcessorInformationEx() fills in. It holds variable sized records that all start
// with the same two 32 bit values: the relationship (RelationProcessorCore is 0) and the size of the whole record. This
// file has no Windows includes, so the walk can be tested on every platform with a made up buffer.
namespace WindowsCpuTopology {

static constexpr uint32_t RELATION_PROCESSOR_CORE = 0;

// Number of records with the given relationship. A record that is too small or reaches past the end of the buffer ends
// the walk (the part that was read is still counted).
inline int count_records(const uint8_t *p_buffer, uint32_t p_length, uint32_t p_relationship) {
	int count = 0;
	uint32_t offset = 0;
	while (p_length - offset >= 8) {
		uint32_t relationship;
		uint32_t size;
		memcpy(&relationship, p_buffer + offset, sizeof(uint32_t));
		memcpy(&size, p_buffer + offset + 4, sizeof(uint32_t));
		if (size < 8 || size > p_length - offset) {
			break;
		}
		if (relationship == p_relationship) {
			count++;
		}
		offset += size;
	}
	return count;
}

} // namespace WindowsCpuTopology
