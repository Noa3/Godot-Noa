/**************************************************************************/
/*  library_godot_mono.js                                                 */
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

/*
 * JavaScript side of the statically linked Mono WebAssembly runtime.
 *
 * The runtime pack of .NET expects its own JavaScript runtime (dotnet.js, dotnet.runtime.js) to provide the functions
 * that the native runtime imports. Godot doesn't use it: there's no JavaScript interop for C# code and the loader is
 * replaced by the engine's own. This library implements what the runtime needs to run managed code: the timers that
 * drive `System.Threading.Timer`, `Task.Delay` and the thread pool (single threaded), logging, and entropy.
 * Everything else (JavaScript interop, the jiterpreter, the debugger, diagnostics) is unsupported and stubbed.
 *
 * The list of imported functions comes from the runtime pack (`dotnet.es6.lib.js`), it changes with the .NET version.
 * The link fails with undefined symbols if a function is missing here.
 */

const GodotMono = {
	$GodotMono__deps: ['$GodotRuntime'],
	$GodotMono: {
		timer: 0,
		background: 0,

		log: function (p_level, p_message) {
			switch (p_level) {
				case 'critical':
				case 'error':
					console.error(p_message); // eslint-disable-line no-console
					break;
				case 'warning':
					console.warn(p_message); // eslint-disable-line no-console
					break;
				default:
					console.log(p_message); // eslint-disable-line no-console
			}
		},

		unsupported: function (p_what) {
			throw new Error(`${p_what} is not supported when C# runs in the browser with Godot.`);
		},
	},

	// Timers and scheduling (single threaded runtime, driven from the JavaScript event loop).

	mono_wasm_schedule_timer: function (p_shortest_due_time_ms) {
		if (GodotMono.timer) {
			clearTimeout(GodotMono.timer);
		}
		GodotMono.timer = setTimeout(() => {
			GodotMono.timer = 0;
			wasmExports['mono_wasm_execute_timer']();
		}, p_shortest_due_time_ms);
	},

	schedule_background_exec: function () {
		if (GodotMono.background) {
			return;
		}
		GodotMono.background = setTimeout(() => {
			GodotMono.background = 0;
			wasmExports['mono_background_exec']();
		}, 0);
	},

	// Logging and environment.

	mono_wasm_trace_logger: function (p_domain, p_level, p_message, p_fatal, p_user_data) {
		const level = GodotRuntime.parseString(p_level);
		const message = GodotRuntime.parseString(p_message);
		GodotMono.log(p_fatal ? 'critical' : level, message);
	},

	mono_wasm_console_clear: function () {},

	mono_wasm_process_current_pid: function () {
		return 42;
	},

	mono_wasm_browser_entropy: function (p_buffer, p_bytes) {
		if (typeof crypto === 'undefined' || !crypto.getRandomValues) {
			return -1;
		}
		// Browsers limit a single call to 65536 bytes.
		let offset = 0;
		while (offset < p_bytes) {
			const length = Math.min(65536, p_bytes - offset);
			crypto.getRandomValues(HEAPU8.subarray(p_buffer + offset, p_buffer + offset + length));
			offset += length;
		}
		return 0;
	},

	mono_wasm_get_locale_info: function () {
		// Only the invariant culture is supported.
		return -1;
	},

	// Profiling.

	mono_wasm_profiler_now: function () {
		return performance.now();
	},
	mono_wasm_profiler_record: function () {},

	// Debugger (not available in exported games).

	mono_wasm_asm_loaded: function () {},
	mono_wasm_debugger_log: function () {},
	mono_wasm_add_dbg_command_received: function () {},
	mono_wasm_fire_debugger_agent_message_with_data: function () {},
	mono_wasm_fire_debugger_agent_message_with_data_to_pause: function () {},
	mono_wasm_set_entrypoint_breakpoint: function () {},

	// Jiterpreter (JIT compiling of interpreter traces in JavaScript): disabled, the interpreter runs everything.

	mono_interp_tier_prepare_jiterpreter: function () {
		// JITERPRETER_NOT_JITTED, the interpreter turns the trace entry point into a nop.
		return 1;
	},
	mono_interp_record_interp_entry: function () {},
	mono_interp_jit_wasm_entry_trampoline: function () {
		// No trampoline: the interpreter uses the default implementation.
		return 0;
	},
	mono_interp_jit_wasm_jit_call_trampoline: function () {},
	mono_interp_invoke_wasm_jit_call_trampoline: function () {},
	mono_interp_flush_jitcall_queue: function () {},
	mono_wasm_free_method_data: function () {},

	// JavaScript interop (`System.Runtime.InteropServices.JavaScript`) and diagnostics: not supported.

	mono_wasm_release_cs_owned_object: function () {},
	mono_wasm_bind_js_import_ST: function () {
		GodotMono.unsupported('JavaScript interop');
	},
	mono_wasm_invoke_js_function: function () {
		GodotMono.unsupported('JavaScript interop');
	},
	mono_wasm_invoke_jsimport_ST: function () {
		GodotMono.unsupported('JavaScript interop');
	},
	mono_wasm_resolve_or_reject_promise: function () {},
	mono_wasm_cancel_promise: function () {},
	ds_rt_websocket_create: function () {
		return 0;
	},
	ds_rt_websocket_send: function () {
		return 0;
	},
	ds_rt_websocket_poll: function () {
		return 0;
	},
	ds_rt_websocket_recv: function () {
		return 0;
	},
	ds_rt_websocket_close: function () {
		return 0;
	},

	// Symbol referenced by the ICU shim, it's not used in invariant globalization mode.
	icudt68_dat: function () {
		return 0;
	},
};

autoAddDeps(GodotMono, '$GodotMono');
mergeInto(LibraryManager.library, GodotMono);
