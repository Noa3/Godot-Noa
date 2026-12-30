/**************************************************************************/
/*  library_godot_webgpu.js                                               */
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

const GodotWebGPU = {
	$GodotWebGPU__deps: ['$Asyncify', '$GodotRuntime', 'emwgpuOnCreateComputePipelineCompleted', 'emwgpuOnCreateRenderPipelineCompleted',
		'emwgpuOnMapAsyncCompleted', 'emwgpuOnPopErrorScopeCompleted', 'emwgpuOnWorkDoneCompleted'],
	$GodotWebGPU__postset: function () {
		// A pipeline can still be compiling when the game quits. Exiting the
		// runtime destroys emdawnwebgpu's event table, so a completion that
		// arrives later must not enter the module: it reads out of bounds.
		addAtExit('_emwgpuOnCreateComputePipelineCompleted = _emwgpuOnCreateRenderPipelineCompleted = '
			+ '_emwgpuOnMapAsyncCompleted = _emwgpuOnPopErrorScopeCompleted = _emwgpuOnWorkDoneCompleted = () => {};'
			+ 'GodotWebGPU.exited = true;');
		return 'GodotWebGPU.detectJSPI(); GodotWebGPU.wrapCallbacks();';
	},
	$GodotWebGPU: {
		jspi: false,
		holds: 0, // The loop starts no frame while the GPU owes something to the last one.
		heldFrame: null, // Starts with the last release: its animation frame came during a hold.
		running: false,
		idlePending: false,
		iterate: null,
		active: true, // main() already runs under WebAssembly.promising.
		suspended: false,
		nested: 0,
		returned: undefined,
		getRawFunc: null,
		exited: false,

		// Runs before createWasm(), in threads too. Safari 26 has WebGPU but no JSPI: nothing suspends
		// there, so imports stay as they are and exports only have to return a promise.
		detectJSPI: function () {
			this.jspi = 'Suspending' in WebAssembly && 'promising' in WebAssembly;
			if (!this.jspi) {
				Asyncify.instrumentWasmImports = (imports) => imports;
				Asyncify.makeAsyncFunction = this.promising;
			}
		},

		promising: (p_fn) => (GodotWebGPU.jspi
			? WebAssembly.promising(p_fn)
			: (...args) => new Promise((resolve) => {
				resolve(p_fn(...args));
			})),

		enter: function (p_promising, p_args) {
			this.active = true;
			const leave = () => {
				this.active = false;
			};
			try {
				const promise = p_promising(...p_args);
				if (this.suspended) {
					promise.then(leave, leave);
				} else {
					leave();
				}
				return promise;
			} catch (err) {
				leave();
				throw err;
			}
		},

		// An error in a promise only reaches 'unhandledrejection'. Throw it where window.onerror sees it,
		// as without JSPI. emscripten_force_exit() throws an ExitStatus, which is no error.
		rethrow: function (p_err) {
			if (p_err?.name !== 'ExitStatus') { // A promise can also be rejected without a reason.
				queueMicrotask(() => {
					throw p_err;
				});
			}
		},

		wrapCallbacks: function () {
			this.getRawFunc = GodotRuntime.get_func;
			GodotRuntime.get_func = (ptr) => {
				const raw = this.getRawFunc(ptr);
				let promising;
				return (...args) => {
					if (this.active) {
						this.nested++;
						const prev = this.returned;
						try {
							return raw(...args);
						} finally {
							this.returned = prev;
							this.nested--;
						}
					}
					if (!promising) {
						promising = this.promising(raw);
					}
					this.returned = undefined;
					const promise = this.enter(promising, args);
					const returned = this.returned;
					this.returned = undefined;
					promise.catch(this.rethrow);
					return returned !== undefined ? returned : promise;
				};
			};
		},

		// Optional frame trace for benchmarks: the page sets globalThis.godotWebGPUTrace = { frames: [], gpu: [] }
		// before the engine starts. Nothing is recorded without it. A frame row is
		// [rAF time, start, end, execute, submit, fence wait, pipeline wait, read-back wait, number of suspensions]
		// (milliseconds, performance.now() clock); a gpu row is [generation, submitted, work done reported].
		traceBegin: function (p_frame_time) {
			const trace = globalThis.godotWebGPUTrace;
			if (!trace) {
				return null;
			}
			trace.acc = trace.acc || new Float64Array(8);
			trace.acc.fill(0);
			trace.starts = trace.starts || new Float64Array(16);
			trace.submitted = trace.submitted || new Map();
			trace.rafTime = p_frame_time;
			trace.start = performance.now();
			return trace;
		},

		traceEnd: function (p_trace) {
			if (!p_trace || p_trace.frames.length >= (p_trace.limit || 60000)) {
				return;
			}
			const a = p_trace.acc;
			p_trace.frames.push([p_trace.rafTime, p_trace.start, performance.now(), a[0], a[1], a[2], a[3], a[4], a[5]]);
		},

		wait: function (p_start) {
			if (this.nested > 0) {
				console.error('A script called from JavaScript inside the engine cannot wait for the GPU.'); // eslint-disable-line no-console
				return 0;
			}
			this.suspended = true;
			const trace = globalThis.godotWebGPUTrace;
			const promise = Asyncify.handleAsync(p_start);
			const clear = () => {
				this.suspended = false;
				if (trace && trace.acc) {
					trace.acc[5]++;
				}
			};
			// Register before JSPI resumes the wasm stack.
			promise.then(clear, clear);
			return promise;
		},

		resume: null,

		hdrCanvas: null, // Null until godot_js_webgpu_has_hdr_canvas() ran.

		reader: null,
		readerExact: null, // Null until testReader() ran.

		// Without JSPI, only a canvas gives GPU data back synchronously. A browser can change what a page
		// reads from it by small amounts (Safari does, against fingerprinting), so a channel carries only
		// four bits, in the middle of their 16 values. That takes 3 pixels per 32-bit word.
		createReader: function (p_device) {
			const width = 1536;
			const module = p_device.createShaderModule({ code: `
				@group(0) @binding(0) var<storage, read> words : array<u32>;
				struct Varying { @builtin(position) position : vec4f, @location(0) @interpolate(flat) first : u32 }
				@vertex fn vertex(@builtin(vertex_index) i : u32, @builtin(instance_index) first : u32) -> Varying {
					return Varying(vec4f(f32(i & 1u) * 4.0 - 1.0, f32(i >> 1u) * 4.0 - 1.0, 0.0, 1.0), first);
				}
				@fragment fn fragment(in : Varying) -> @location(0) vec4f {
					let i = u32(in.position.y) * ${width}u + u32(in.position.x);
					let bits = words[in.first + i / 3u] >> (i % 3u * 12u);
					return vec4f(vec3f((vec3u(bits) >> vec3u(0u, 4u, 8u)) & vec3u(15u)) * 16.0 + 8.0, 255.0) / 255.0;
				}` });
			const reader = {
				device: p_device,
				source: document.createElement('canvas').getContext('webgpu'),
				host: document.createElement('canvas').getContext('2d', { willReadFrequently: true, colorSpace: 'srgb' }),
				pipeline: p_device.createRenderPipeline({
					layout: 'auto', vertex: { module }, fragment: { module, targets: [{ format: 'rgba8unorm' }] },
				}),
			};
			reader.source.configure({ device: p_device, format: 'rgba8unorm', alphaMode: 'opaque' });
			for (const { canvas } of [reader.source, reader.host]) {
				canvas.width = width;
				canvas.height = 1;
			}
			return reader;
		},

		readWords: function (p_device, p_buffer, p_first, p_count, p_get_dst) {
			if (!this.reader || this.reader.device !== p_device) {
				this.reader = this.createReader(p_device);
			}
			const { source, host, pipeline } = this.reader;
			const width = source.canvas.width;
			const resources = p_device.createBindGroup({
				layout: pipeline.getBindGroupLayout(0), entries: [{ binding: 0, resource: { buffer: p_buffer } }],
			});
			for (let done = 0; done < p_count;) {
				const count = Math.min(p_count - done, width / 3 * 2048);
				const rows = Math.ceil(count * 3 / width);
				if (rows > source.canvas.height) {
					source.canvas.height = rows;
					host.canvas.height = rows;
				}
				const encoder = p_device.createCommandEncoder();
				const pass = encoder.beginRenderPass({
					colorAttachments: [{ view: source.getCurrentTexture().createView(), loadOp: 'clear', storeOp: 'store' }],
				});
				pass.setPipeline(pipeline);
				pass.setBindGroup(0, resources);
				pass.setScissorRect(0, 0, width, rows);
				pass.draw(3, 1, 0, p_first + done);
				pass.end();
				p_device.queue.submit([encoder.finish()]);

				host.globalCompositeOperation = 'copy'; // Resizing resets it.
				host.drawImage(source.canvas, 0, 0, width, rows, 0, 0, width, rows);
				const { data } = host.getImageData(0, 0, width, rows);
				const dst = p_get_dst(); // Taken late, the heap can grow.
				for (let i = 0, j = 0; i < count; i++, j += 12) {
					dst[done + i] = (data[j] >> 4) | (data[j + 1] & 0xf0) | ((data[j + 2] & 0xf0) << 4)
					| ((data[j + 4] & 0xf0) << 8) | ((data[j + 5] & 0xf0) << 12) | ((data[j + 6] & 0xf0) << 16)
					| ((data[j + 8] & 0xf0) << 20) | ((data[j + 9] & 0xf0) << 24);
				}
				done += count;
			}
		},

		// Some browsers and extensions return something else altogether.
		testReader: function (p_device) {
			const sent = Uint32Array.from({ length: 4096 }, (_, i) => Math.imul(i, 0x9e3779b1));
			const buffer = p_device.createBuffer({ size: sent.byteLength, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST });
			p_device.queue.writeBuffer(buffer, 0, sent);
			const read = new Uint32Array(sent.length);
			this.readWords(p_device, buffer, 0, sent.length, () => read);
			buffer.destroy();
			if (read.some((word, i) => word !== sent[i])) {
				throw new Error('The browser changes what is read from a canvas.');
			}
		},
	},

	godot_js_webgpu_run_idle__proxy: 'async',
	godot_js_webgpu_run_idle__sig: 'vi',
	godot_js_webgpu_run_idle: function (p_callback) {
		if (GodotWebGPU.idlePending) {
			return;
		}
		function retry() {
			// Emscripten can run proxies while the engine waits for a lock.
			GodotWebGPU.idlePending = GodotWebGPU.active;
			if (GodotWebGPU.active) {
				setTimeout(retry, 50);
			} else if (GodotWebGPU.running) {
				GodotRuntime.get_func(p_callback)();
			}
		}
		// A thread can hold a lock while it waits for its own call to this thread. No such call runs
		// until this one has returned, so the engine must not take the lock before that.
		GodotWebGPU.idlePending = true;
		queueMicrotask(retry);
	},

	godot_js_webgpu_has_feature__deps: ['$WebGPU'],
	godot_js_webgpu_has_feature__sig: 'ipp',
	godot_js_webgpu_has_feature: function (p_device, p_name) {
		return WebGPU.getJsObject(p_device).features.has(GodotRuntime.parseString(p_name)) ? 1 : 0;
	},

	// emdawnwebgpu can't report the loss of a device that the page created. As with its own completions,
	// p_callback may run during a wait: it can end the wait, but must not run scripts.
	godot_js_webgpu_on_device_lost__deps: ['$WebGPU'],
	godot_js_webgpu_on_device_lost__sig: 'vppp',
	godot_js_webgpu_on_device_lost: function (p_device, p_callback, p_userdata) {
		WebGPU.getJsObject(p_device).lost.then(() => {
			if (!GodotWebGPU.exited) {
				GodotWebGPU.getRawFunc(p_callback)(p_userdata);
			}
		});
	},

	// Browsers without extended tone mapping ignore the member and would clip HDR to SDR.
	// The configuration that a canvas outside the page reports back tells them apart.
	godot_js_webgpu_has_hdr_canvas__proxy: 'sync',
	godot_js_webgpu_has_hdr_canvas__sig: 'i',
	godot_js_webgpu_has_hdr_canvas: function () {
		if (GodotWebGPU.hdrCanvas === null) {
			GodotWebGPU.hdrCanvas = false;
			try {
				const context = document.createElement('canvas').getContext('webgpu');
				context.configure({
					device: Module['preinitializedWebGPUDevice'], format: 'rgba16float', toneMapping: { mode: 'extended' },
				});
				GodotWebGPU.hdrCanvas = context.getConfiguration().toneMapping.mode === 'extended';
				context.unconfigure();
			} catch (err) {
				// No getConfiguration() or no tone mapping.
			}
		}
		return GodotWebGPU.hdrCanvas ? 1 : 0;
	},

	godot_js_webgpu_is_suspended__sig: 'i',
	godot_js_webgpu_is_suspended: () => (GodotWebGPU.suspended ? 1 : 0),

	godot_js_webgpu_callback_return__proxy: 'sync',
	godot_js_webgpu_callback_return__sig: 'vi',
	godot_js_webgpu_callback_return: function (p_value) {
		GodotWebGPU.returned = p_value;
	},

	// False in a WebGPU callback or another task that did not enter the engine.
	godot_js_webgpu_is_active__sig: 'i',
	godot_js_webgpu_is_active: () => (GodotWebGPU.active ? 1 : 0),

	godot_js_webgpu_has_jspi__sig: 'i',
	godot_js_webgpu_has_jspi: () => (GodotWebGPU.jspi ? 1 : 0),

	godot_js_webgpu_can_suspend__sig: 'i',
	godot_js_webgpu_can_suspend: () => (GodotWebGPU.jspi && GodotWebGPU.nested === 0 ? 1 : 0),

	// Where a frame can't suspend, the loop waits before the next one instead.
	godot_js_webgpu_hold__sig: 'v',
	godot_js_webgpu_hold: function () {
		GodotWebGPU.holds++;
	},

	godot_js_webgpu_release__sig: 'v',
	godot_js_webgpu_release: function () {
		GodotWebGPU.holds--;
		if (GodotWebGPU.holds === 0 && GodotWebGPU.heldFrame) {
			queueMicrotask(GodotWebGPU.heldFrame); // Not here, C++ is on the stack.
			GodotWebGPU.heldFrame = null;
		}
	},

	// p_offset and p_size are multiples of 4. Returns 0 if this browser can't do it.
	godot_js_webgpu_buffer_read_sync__deps: ['$WebGPU'],
	godot_js_webgpu_buffer_read_sync__sig: 'ippiip',
	godot_js_webgpu_buffer_read_sync: function (p_device, p_buffer, p_offset, p_size, p_dst) {
		if (GodotWebGPU.readerExact === false) {
			return 0;
		}
		try {
			const device = WebGPU.getJsObject(p_device);
			if (!GodotWebGPU.readerExact) {
				GodotWebGPU.testReader(device);
				GodotWebGPU.readerExact = true;
			}
			GodotWebGPU.readWords(device, WebGPU.getJsObject(p_buffer), p_offset / 4, p_size / 4, () => HEAPU32.subarray(p_dst >>> 2));
			return 1;
		} catch (err) {
			GodotWebGPU.readerExact = false;
			console.error('Reading GPU data back through a canvas failed.', err); // eslint-disable-line no-console
			return 0;
		}
	},

	// Events of the frame trace (see traceBegin). p_value is a generation for 3..4 and 9.
	// 1/2 execute, 3/4 submit, 5/6 fence wait, 7/8 pipeline wait, 9 queue work done.
	godot_js_webgpu_trace__sig: 'vii',
	godot_js_webgpu_trace: function (p_event, p_value) {
		const trace = globalThis.godotWebGPUTrace;
		if (!trace || !trace.acc) {
			return;
		}
		const now = performance.now();
		const a = trace.acc;
		const s = trace.starts;
		switch (p_event) {
			case 1: s[0] = now; break;
			case 2: a[0] += now - s[0]; break;
			case 3: s[1] = now; break;
			case 4:
				a[1] += now - s[1];
				trace.submitted.set(p_value, now);
				break;
			case 5: s[2] = now; break;
			case 6: a[2] += now - s[2]; break;
			case 7: s[3] = now; break;
			case 8: a[3] += now - s[3]; break;
			case 9: {
				const submitted = trace.submitted.get(p_value);
				if (submitted !== undefined && trace.gpu.length < (trace.limit || 60000)) {
					trace.gpu.push([p_value, submitted, now]);
				}
				trace.submitted.delete(p_value);
			} break;
		}
	},

	// Experiment: how many submissions may be unfinished before fence_wait() suspends the frame.
	// 0 (default) waits for the fence RD asks for. The page sets globalThis.godotWebGPUMaxInFlight.
	godot_js_webgpu_max_in_flight__sig: 'i',
	godot_js_webgpu_max_in_flight: () => (globalThis.godotWebGPUMaxInFlight | 0),

	// The frame suspends here through JSPI for a fence or for pipelines still
	// compiling; the WebGPU callback that completes them calls
	// godot_js_webgpu_resume(). Replaces wgpuInstanceWaitAny, whose i64 future id
	// and C++ state did not survive the suspension (std::overflow_error from a
	// corrupted local unordered_map).
	godot_js_webgpu_suspend__sig: 'i',
	godot_js_webgpu_suspend__async: true,
	godot_js_webgpu_suspend: () => GodotWebGPU.wait(() => new Promise((resolve) => {
		GodotWebGPU.resume = resolve;
	})),

	godot_js_webgpu_resume__sig: 'v',
	godot_js_webgpu_resume: function () {
		const resolve = GodotWebGPU.resume;
		GodotWebGPU.resume = null;
		resolve(1);
	},

	// fence_wait() copies what the GPU wrote into download buffers back to their
	// CPU shadows: map every range at once, copy, unmap. p_ranges holds
	// (offset, size) pairs; p_dsts the matching HEAPU8 destinations.
	godot_js_webgpu_buffers_read__deps: ['$WebGPU'],
	godot_js_webgpu_buffers_read__sig: 'iippp',
	godot_js_webgpu_buffers_read__async: true,
	godot_js_webgpu_buffers_read: (p_count, p_buffers, p_ranges, p_dsts) => GodotWebGPU.wait(async () => {
		const trace = globalThis.godotWebGPUTrace;
		const began = trace && trace.acc ? performance.now() : 0;
		const jobs = [];
		for (let i = 0; i < p_count; i++) {
			const buffer = WebGPU.getJsObject(HEAPU32[(p_buffers >> 2) + i]);
			const offset = HEAPU32[(p_ranges >> 2) + i * 2];
			const size = HEAPU32[(p_ranges >> 2) + i * 2 + 1];
			const dst = HEAPU32[(p_dsts >> 2) + i];
			jobs.push(buffer.mapAsync(GPUMapMode.READ, offset, size).then(() => {
				try {
					HEAPU8.set(new Uint8Array(buffer.getMappedRange(offset, size)), dst);
				} finally {
					buffer.unmap();
				}
			}));
		}
		// Wait for every job, even after one fails: returning early would let the others
		// write into wasm memory later and leave their buffers mapped.
		const results = await Promise.allSettled(jobs);
		if (began) {
			trace.acc[4] += performance.now() - began;
		}
		let ok = 1;
		for (const result of results) {
			if (result.status === 'rejected') {
				console.error(result.reason); // eslint-disable-line no-console
				ok = 0;
			}
		}
		return ok;
	}),

	// The loop replaces emscripten_set_main_loop, so it must hold the runtime
	// alive itself: otherwise returning from main exits the runtime.
	godot_js_webgpu_loop_start__deps: ['$runtimeKeepalivePush'],
	godot_js_webgpu_loop_start__sig: 'vi',
	godot_js_webgpu_loop_start: function (p_fn) {
		GodotWebGPU.iterate = GodotWebGPU.promising(GodotWebGPU.getRawFunc(p_fn));
		if (GodotWebGPU.running) {
			return; // The running loop goes on with the new function.
		}
		GodotWebGPU.active = false;
		GodotWebGPU.running = true;
		runtimeKeepalivePush();
		// Read once: changing it while the loop runs could leave two chains of frames.
		const armFirst = globalThis.godotWebGPUArmFirst === true;
		function frame(p_time) {
			// The page can force the runtime to exit between two frames.
			if (!GodotWebGPU.running || GodotWebGPU.exited) {
				return;
			}
			// Experiment: globalThis.godotWebGPUArmFirst = true (set before the engine starts) asks for the next animation frame before the
			// engine iteration starts, not after its promise resolved. An iteration that waits for the GPU then
			// resolves in a completion task, and a request made there can miss the next rendering opportunity.
			// An iteration that is still running makes the next callback return at once, so two never overlap.
			if (armFirst) {
				requestAnimationFrame(frame);
				if (GodotWebGPU.active || GodotWebGPU.holds > 0) {
					return; // Goes on with the next animation frame.
				}
			} else {
				if (GodotWebGPU.active) {
					requestAnimationFrame(frame);
					return;
				}
				if (GodotWebGPU.holds > 0) {
					GodotWebGPU.heldFrame = frame; // As a frame that suspends: goes on once the GPU is done.
					return;
				}
			}
			const trace = GodotWebGPU.traceBegin(typeof p_time === 'number' ? p_time : performance.now());
			GodotWebGPU.enter(GodotWebGPU.iterate, []).then(function () {
				GodotWebGPU.traceEnd(trace);
				if (GodotWebGPU.running && !armFirst) {
					requestAnimationFrame(frame);
				}
			}, function (err) {
				GodotWebGPU.running = false;
				GodotWebGPU.rethrow(err);
			});
		}
		requestAnimationFrame(frame);
	},

	// With JSPI, emscripten makes these two suspend. Threads call them where
	// they can't suspend (each one loads the GDExtensions again), so keep the
	// versions of a build without JSPI. The libraries are already compiled.
	_dlopen_js__deps: ['$dlopenInternal'],
	_dlopen_js__async: false,
	_dlopen_js: (p_handle) => dlopenInternal(p_handle, { loadAsync: false }),

	fd_sync__deps: [],
	fd_sync__async: false,
	fd_sync: (p_fd) => 0,
};

autoAddDeps(GodotWebGPU, '$GodotWebGPU');
mergeInto(LibraryManager.library, GodotWebGPU);

// Emscripten starts a thread through WebAssembly.promising() itself, not through Asyncify.
const startThread = LibraryManager.library.$invokeEntryPoint;
if (startThread) { // Only with threads.
	LibraryManager.library.$invokeEntryPoint = `=${String(startThread).replace('WebAssembly.promising', 'GodotWebGPU.promising')}`;
	LibraryManager.library.$invokeEntryPoint__deps.push('$GodotWebGPU');
}
