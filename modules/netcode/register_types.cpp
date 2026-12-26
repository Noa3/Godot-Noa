/**************************************************************************/
/*  register_types.cpp                                                    */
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

#include "register_types.h"

#include "net_bit_stream.h"
#include "net_clock.h"
#include "net_interpolator.h"
#include "net_lag_compensator.h"
#include "net_predictor.h"
#include "net_replicator.h"
#include "net_rollback.h"
#include "net_simulated_peer.h"
#include "net_snapshot_buffer.h"
#include "net_state_schema.h"

#include "core/config/project_settings.h"
#include "core/object/class_db.h"

void initialize_netcode_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	GDREGISTER_CLASS(NetSnapshotBuffer);
	GDREGISTER_CLASS(NetClock);
	GDREGISTER_CLASS(NetInterpolator);
	GDREGISTER_CLASS(NetSimulatedPeer);
	GDREGISTER_CLASS(NetBitWriter);
	GDREGISTER_CLASS(NetBitReader);
	GDREGISTER_CLASS(NetStateSchema);
	GDREGISTER_CLASS(NetReplicator);
	GDREGISTER_CLASS(NetPredictor);
	GDREGISTER_CLASS(NetLagCompensator);
	GDREGISTER_CLASS(NetRollback);

	// Test a bad connection without writing code: set these, and wrap the peer with
	// NetSimulatedPeer.wrap_with_project_settings(). Only debug builds and the editor obey them.
	GLOBAL_DEF("netcode/simulation/enabled", false);
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "netcode/simulation/latency_ms", PROPERTY_HINT_RANGE, "0,2000,1,suffix:ms"), 0.0);
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "netcode/simulation/jitter_ms", PROPERTY_HINT_RANGE, "0,1000,1,suffix:ms"), 0.0);
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "netcode/simulation/loss_percent", PROPERTY_HINT_RANGE, "0,50,0.1,suffix:%"), 0.0);
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "netcode/simulation/duplicate_percent", PROPERTY_HINT_RANGE, "0,50,0.1,suffix:%"), 0.0);
}

void uninitialize_netcode_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
