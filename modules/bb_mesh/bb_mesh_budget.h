/**************************************************************************/
/*  bb_mesh_budget.h                                                      */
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

#include "bb_mesh_data.h"

#include "servers/memory_budget.h"

// Godot-Noa: BBMesh in the shared memory budget (docs/godot-noa/MEMORY_BUDGET.md). The converted vertex data of a
// BBMeshData (surface_cache) is only needed when an instance creates or recreates its GPU surface, and is built again
// from surface_arrays when needed (CACHE level, the picture does not change). Runs on the main thread only.
class BBMeshBudget : public MemoryBudget::Consumer {
	static BBMeshBudget *singleton;
	static constexpr uint64_t MIN_IDLE_MSEC = 1000; // A cache used during the last second is kept.

	Mutex mutex;
	Vector<BBMeshData *> list;

public:
	static void create();
	static void destroy();
	static void track(BBMeshData *p_data);
	static void untrack(BBMeshData *p_data);

	String get_name() const override { return "BBMesh cache"; }
	MemoryBudget::Pool get_pool() const override { return MemoryBudget::POOL_RAM; }
	uint64_t get_used_bytes() const override;
	uint64_t get_last_use_msec() const override;
	MemoryBudget::Reclaim reclaim(uint64_t p_wanted, MemoryBudget::Level p_level, uint64_t p_now_msec) override;
};
