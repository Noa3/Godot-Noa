const Features = {
	/**
	 * Check whether WebGL is available. Optionally, specify a particular version of WebGL to check for.
	 *
	 * @param {number=} [majorVersion=1] The major WebGL version to check for.
	 * @returns {boolean} If the given major version of WebGL is available.
	 * @function Engine.isWebGLAvailable
	 */
	isWebGLAvailable: function (majorVersion = 1) {
		try {
			const canvas = /** @type {!HTMLCanvasElement} */ (document.createElement('canvas'));
			return !!canvas.getContext(['webgl', 'webgl2'][majorVersion - 1]);
		} catch (e) { /* Not available */ }
		return false;
	},

	/**
	 * Check whether the Fetch API available and supports streaming responses.
	 *
	 * @returns {boolean} If the Fetch API is available and supports streaming responses.
	 * @function Engine.isFetchAvailable
	 */
	isFetchAvailable: function () {
		return 'fetch' in window && 'Response' in window && 'body' in window.Response.prototype;
	},

	/**
	 * Check whether the engine is running in a Secure Context.
	 *
	 * @returns {boolean} If the engine is running in a Secure Context.
	 * @function Engine.isSecureContext
	 */
	isSecureContext: function () {
		return window['isSecureContext'] === true;
	},

	/**
	 * Check whether the engine is cross origin isolated.
	 * This value is dependent on Cross-Origin-Opener-Policy and Cross-Origin-Embedder-Policy headers sent by the server.
	 *
	 * @returns {boolean} If the engine is running in a Secure Context.
	 * @function Engine.isCrossOriginIsolated
	 */
	isCrossOriginIsolated: function () {
		return window['crossOriginIsolated'] === true;
	},

	/**
	 * Check whether SharedBufferArray is available.
	 *
	 * Most browsers require the page to be running in a secure context, and the
	 * the server to provide specific CORS headers for SharedArrayBuffer to be available.
	 *
	 * @returns {boolean} If SharedArrayBuffer is available.
	 * @function Engine.isSharedArrayBufferAvailable
	 */
	isSharedArrayBufferAvailable: function () {
		return 'SharedArrayBuffer' in window;
	},

	/**
	 * Check whether the AudioContext supports AudioWorkletNodes.
	 *
	 * @returns {boolean} If AudioWorkletNode is available.
	 * @function Engine.isAudioWorkletAvailable
	 */
	isAudioWorkletAvailable: function () {
		return 'AudioContext' in window && 'audioWorklet' in AudioContext.prototype;
	},

	/**
	 * Godot-Noa: list the WebAssembly features that the engine's code may use and this browser lacks.
	 * Each one is probed by validating a tiny module that uses it.
	 *
	 * @returns {!Array<string>} Human-readable names of the missing WebAssembly features.
	 * @ignore
	 */
	getMissingWasmFeatures: function () {
		const probes = {
			'SIMD': [0, 97, 115, 109, 1, 0, 0, 0, 1, 5, 1, 96, 0, 1, 123, 3, 2, 1, 0, 10, 10, 1, 8, 0, 65, 0, 253, 15, 253, 98, 11],
			'exception handling': [0, 97, 115, 109, 1, 0, 0, 0, 1, 4, 1, 96, 0, 0, 3, 2, 1, 0, 10, 8, 1, 6, 0, 6, 64, 25, 11, 11],
			'bulk memory': [0, 97, 115, 109, 1, 0, 0, 0, 1, 4, 1, 96, 0, 0, 3, 2, 1, 0, 5, 3, 1, 0, 1, 10, 14, 1, 12, 0, 65, 0, 65, 0, 65, 0, 252, 10, 0, 0, 11],
		};
		const missing = [];
		if (typeof WebAssembly !== 'object' || typeof WebAssembly.validate !== 'function') {
			return ['WebAssembly'];
		}
		Object.keys(probes).forEach(function (name) {
			let ok = false;
			try {
				ok = WebAssembly.validate(new Uint8Array(probes[name]));
			} catch (e) { /* Counts as missing */ }
			if (!ok) {
				missing.push(name);
			}
		});
		return missing;
	},

	/**
	 * Godot-Noa: turn an error from compiling or starting the engine's WebAssembly module into a message
	 * a player can act on. The raw browser messages ("section (code 10, "Code") extends past end ...") say nothing.
	 *
	 * @param {*} err The error from `WebAssembly.instantiate`.
	 * @param {?{loaded: number, total: number}=} download What arrived of the wasm file and what was expected, if known.
	 * @returns {!Error} An error with a readable message. The original error is logged to the console.
	 * @ignore
	 */
	explainWasmError: function (err, download) {
		console.error(err); // eslint-disable-line no-console
		const raw = String((err && err.message) || err);
		const name = (err && err.name) || '';
		const mb = (n) => `${(n / 1048576).toFixed(1)} MB`;
		let text;
		if (download && download.total > 0 && download.loaded < download.total) {
			// The file is shorter than the export said: a copy that was cut off. Browsers report this in many ways
			// (Firefox calls it "out of memory"), so the size is the safer hint.
			text = 'Error\nThe game file was not downloaded completely '
				+ `(${mb(download.loaded)} of ${mb(download.total)}).\n`
				+ 'Reload the page. If it happens again, copy the exported files to the server again.';
		} else if (/out of memory|cannot allocate|allocation failed|memory/i.test(raw) && !/CompileError/.test(name)) {
			// Firefox reports a damaged or cut-off module as "out of memory" as well, so both causes are named.
			text = 'Error\nThe browser could not load the game code: either there is not enough memory, '
				+ 'or the game file is damaged or incomplete.\n'
				+ 'Close other tabs and apps and reload the page. On a phone or tablet a restart of the browser can help.\n'
				+ 'If it stays like this, copy the exported files to the server again.';
		} else if (name === 'CompileError' || name === 'LinkError' || /WebAssembly\.(instantiate|compile)/.test(raw)) {
			const missing = Features.getMissingWasmFeatures();
			text = 'Error\nThis browser cannot run the game code (WebAssembly).\n';
			if (missing.length) {
				text += `It lacks: ${missing.join(', ')}.\n`;
			}
			text += 'Update the browser to a current version, or try another one (Chrome, Edge, Firefox, Safari).\n'
				+ 'If the page came from a server, check that the game files were copied completely.\n'
				+ `(${raw.substring(0, 200)})`;
		} else {
			text = `Error\nThe game engine could not be started.\n${raw.substring(0, 300)}`;
		}
		return new Error(text);
	},

	/**
	 * Godot-Noa: describe an engine abort (emscripten's `onAbort`) in words a player can act on.
	 *
	 * @param {*} what The abort message.
	 * @returns {string} The text to show.
	 * @ignore
	 */
	explainAbort: function (what) {
		const raw = String(what);
		if (/oom|out of memory|enlarge memory|cannot allocate|allocation/i.test(raw)) {
			return 'The game stopped because the device ran out of memory.\n'
				+ 'Close other tabs and apps and reload the page. On a phone or tablet, restarting the browser can help.';
		}
		return `The game stopped unexpectedly.\nReload the page to try again.\n(${raw.substring(0, 200)})`;
	},

	/**
	 * Godot-Noa: describe a lost WebGPU device in words a player can act on.
	 *
	 * @param {*} info The `GPUDeviceLostInfo` (reason and message).
	 * @returns {string} The text to show.
	 * @ignore
	 */
	explainDeviceLost: function (info) {
		const detail = String((info && info.message) || '').substring(0, 200);
		return 'The graphics device was lost (the browser took the GPU away, often because the tab was in the background, '
			+ 'the graphics driver reset or the device ran out of graphics memory).\n'
			+ 'Reload the page to continue.'
			+ (detail ? `\n(${detail})` : '');
	},

	/**
	 * Godot-Noa: show a message on top of the page. The engine owns the canvas after it started, so a crash would
	 * otherwise leave a frozen or black canvas without any hint.
	 *
	 * @param {string} text The message, lines separated with a new line.
	 * @ignore
	 */
	showFatalNotice: function (text) {
		try {
			if (document.getElementById('godotn-fatal')) {
				return;
			}
			const box = document.createElement('div');
			box.id = 'godotn-fatal';
			box.setAttribute('role', 'alert');
			box.style.cssText = 'position:fixed;left:0;right:0;bottom:0;z-index:2147483647;margin:1rem;padding:1rem;'
				+ 'background:#5b3943;border:1px solid #9b3943;border-radius:.5rem;color:#e0e0e0;text-align:center;'
				+ 'font-family:"Noto Sans","Droid Sans",Arial,sans-serif;line-height:1.3;';
			text.split('\n').forEach(function (line, i) {
				if (i > 0) {
					box.appendChild(document.createElement('br'));
				}
				box.appendChild(document.createTextNode(line));
			});
			document.body.appendChild(box);
		} catch (e) { /* Nothing more can be done */ }
	},

	/**
	 * Return an array of missing required features (as string).
	 *
	 * @returns {!Array<string>} A list of human-readable missing features.
	 * @function Engine.getMissingFeatures
	 * @param {{threads: (boolean|undefined), webgpu: (boolean|undefined)}=} supportedFeatures
	 */
	getMissingFeatures: function (supportedFeatures = {}) {
		const {
			// Quotes are needed for the Closure compiler.
			'threads': supportsThreads = true,
			'webgpu': usesWebGPU = false,
		} = supportedFeatures;

		const missing = [];
		if (typeof WebAssembly !== 'object' || typeof WebAssembly.instantiate !== 'function') {
			missing.push('WebAssembly - Check web browser version');
		}
		if (usesWebGPU) {
			if (typeof navigator === 'undefined' || !navigator.gpu) {
				missing.push('WebGPU - This game needs a browser with WebGPU (for example Chrome or Edge 113 or newer on Windows or Mac, Safari 26, Android 12 or newer). Update the browser, or try another one; WebGPU is not available on every device yet.');
			}
		} else if (!Features.isWebGLAvailable(2)) {
			missing.push('WebGL2 - Check web browser configuration and hardware support'
				+ ' (is hardware acceleration enabled, are the graphics drivers up to date, is WebGL turned off by a setting or a privacy extension?)');
		}
		if (!Features.isFetchAvailable()) {
			missing.push('Fetch - Check web browser version');
		}
		// Browsers only offer WebGPU and SharedArrayBuffer in a secure context.
		if ((supportsThreads || usesWebGPU) && !Features.isSecureContext()) {
			missing.push('Secure Context - Check web server configuration (use HTTPS)');
		}
		if (supportsThreads) {
			if (!Features.isCrossOriginIsolated()) {
				missing.push('Cross-Origin Isolation - Check that the web server configuration sends the correct headers.');
			}
			if (!Features.isSharedArrayBufferAvailable()) {
				missing.push('SharedArrayBuffer - Check that the web server configuration sends the correct headers.');
			}
		}

		if (supportsThreads && missing.length > 0 && missing.some(function (m) {
			return m.startsWith('Cross-Origin') || m.startsWith('SharedArrayBuffer') || m.startsWith('Secure Context');
		})) {
			missing.push('This game was exported with thread support, which needs a page served over HTTPS (or localhost) with the'
				+ ' Cross-Origin-Opener-Policy and Cross-Origin-Embedder-Policy headers. If the server cannot send them,'
				+ ' export again with "Thread Support" turned off.');
		}

		// Audio is normally optional since we have a dummy fallback.
		return missing;
	},
};
