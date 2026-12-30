const Preloader = /** @constructor */ function () { // eslint-disable-line no-unused-vars
	const loadingFiles = {};
	// Godot-Noa: called once, as soon as every file that is being downloaded has arrived (before it
	// is unpacked, if it is gzip-compressed). Used to tell the page that the download stage is over.
	let downloadsDoneFunc = null;
	let downloadsDoneSent = false;

	function notifyIfDownloadsDone() {
		if (downloadsDoneSent || typeof downloadsDoneFunc !== 'function') {
			return;
		}
		const names = Object.keys(loadingFiles);
		if (names.length === 0 || !names.every(function (file) {
			return loadingFiles[file].done;
		})) {
			return;
		}
		downloadsDoneSent = true;
		downloadsDoneFunc();
	}

	function getTrackedResponse(response, load_status, raw) {
		function onloadprogress(reader, controller) {
			return reader.read().then(function (result) {
				if (load_status.done) {
					return Promise.resolve();
				}
				if (result.value) {
					controller.enqueue(result.value);
					load_status.loaded += result.value.length;
				}
				if (!result.done) {
					return onloadprogress(reader, controller);
				}
				load_status.done = true;
				notifyIfDownloadsDone();
				return Promise.resolve();
			});
		}
		const reader = response.body.getReader();
		return new Response(new ReadableStream({
			start: function (controller) {
				return onloadprogress(reader, controller).then(function () {
					controller.close();
				}, function (err) {
					// A raw Response already belongs to its consumer. Buffered loads
					// can still retry, so keep their progress animation alive.
					if (raw) {
						load_status.done = true;
						notifyIfDownloadsDone();
					}
					controller.error(err);
				});
			},
		}), { headers: response.headers });
	}

	// Godot-Noa: the editor can store the wasm and pck files gzip-compressed under their normal names
	// (export option "Godot Noa > Compress Download"). Files are recognized by the gzip magic bytes
	// (0x1f 0x8b), which neither a wasm module nor a pck starts with, so no extra configuration is needed
	// and plain files, or files a server already decompressed, keep working. Download progress counts the
	// bytes that really travel over the network.
	function decompressIfGzip(response) {
		if (!response.body) {
			return Promise.resolve(response);
		}
		const reader = response.body.getReader();
		const head = [];
		let headLength = 0;
		let finished = false;
		function readHead() {
			if (headLength >= 2 || finished) {
				return Promise.resolve();
			}
			return reader.read().then(function (result) {
				if (result.value) {
					head.push(result.value);
					headLength += result.value.length;
				}
				finished = result.done;
				return readHead();
			});
		}
		return readHead().then(function () {
			const first = head.length ? head[0] : new Uint8Array(0);
			const isGzip = headLength >= 2 && first[0] === 0x1f && first[1] === 0x8b;
			const source = new ReadableStream({
				start: function (controller) {
					head.forEach(function (chunk) {
						controller.enqueue(chunk);
					});
					if (finished) {
						controller.close();
					}
				},
				pull: function (controller) {
					return reader.read().then(function (result) {
						if (result.done) {
							controller.close();
						} else {
							controller.enqueue(result.value);
						}
					});
				},
				cancel: function (reason) {
					return reader.cancel(reason);
				},
			});
			const headers = new Headers(response.headers);
			if (!isGzip) {
				return new Response(source, { headers: headers });
			}
			if (typeof DecompressionStream === 'undefined') {
				return Promise.reject(new Error('This file is gzip-compressed, but this browser has no DecompressionStream. Export again without "Compress Download", or use a current browser.'));
			}
			headers.delete('content-length');
			headers.delete('content-encoding');
			return new Response(source.pipeThrough(new DecompressionStream('gzip')), { headers: headers });
		});
	}

	function loadFetch(file, status, raw) {
		status.loaded = 0;
		return fetch(file).then(function (response) {
			if (!response.ok) {
				return Promise.reject(new Error(`Failed loading file '${file}'`));
			}
			// Godot-Noa: progress counts the bytes on the wire, a gzip-compressed file is unpacked afterwards.
			return decompressIfGzip(getTrackedResponse(response, status, raw));
		}).then(function (tr) {
			if (raw) {
				return Promise.resolve(tr);
			}
			return tr.arrayBuffer();
		});
	}

	function retry(func, attempts = 1) {
		function onerror(err) {
			if (attempts <= 1) {
				return Promise.reject(err);
			}
			return new Promise(function (resolve, reject) {
				setTimeout(function () {
					retry(func, attempts - 1).then(resolve).catch(reject);
				}, 1000);
			});
		}
		return func().catch(onerror);
	}

	const DOWNLOAD_ATTEMPTS_MAX = 4;
	const lastProgress = { loaded: 0, total: 0 };
	let progressFunc = null;

	const animateProgress = function () {
		let loaded = 0;
		let total = 0;
		let totalIsValid = true;
		let progressIsFinal = true;

		Object.keys(loadingFiles).forEach(function (file) {
			const stat = loadingFiles[file];
			if (!stat.done) {
				progressIsFinal = false;
			}
			if (!totalIsValid || stat.total === 0) {
				totalIsValid = false;
				total = 0;
			} else {
				total += stat.total;
			}
			loaded += stat.loaded;
		});
		if (loaded !== lastProgress.loaded || total !== lastProgress.total) {
			lastProgress.loaded = loaded;
			lastProgress.total = total;
			if (typeof progressFunc === 'function') {
				progressFunc(loaded, total);
			}
		}
		if (!progressIsFinal) {
			requestAnimationFrame(animateProgress);
		}
	};

	this.animateProgress = animateProgress;

	/**
	 * Godot-Noa: how much of a file has arrived and how much was expected (for the message when it cannot be started).
	 */
	this.getFileStat = function (file) {
		const stat = loadingFiles[file];
		return stat ? { loaded: stat.loaded, total: stat.total } : null;
	};

	this.setProgressFunc = function (callback) {
		progressFunc = callback;
	};

	this.setDownloadsDoneFunc = function (callback) {
		downloadsDoneFunc = callback;
		// The files may already be here (the engine can be loaded before the instance is initialized).
		notifyIfDownloadsDone();
	};

	this.loadPromise = function (file, fileSize, raw = false) {
		const status = { total: fileSize || 0, loaded: 0, done: false };
		loadingFiles[file] = status;
		return retry(loadFetch.bind(null, file, status, raw), DOWNLOAD_ATTEMPTS_MAX).catch(function (err) {
			status.done = true;
			throw err;
		});
	};

	this.preloadedFiles = [];
	this.preload = function (pathOrBuffer, destPath, fileSize) {
		let buffer = null;
		if (typeof pathOrBuffer === 'string') {
			const me = this;
			return this.loadPromise(pathOrBuffer, fileSize).then(function (buf) {
				me.preloadedFiles.push({
					path: destPath || pathOrBuffer,
					buffer: buf,
				});
				return Promise.resolve();
			});
		} else if (pathOrBuffer instanceof ArrayBuffer) {
			buffer = new Uint8Array(pathOrBuffer);
		} else if (ArrayBuffer.isView(pathOrBuffer)) {
			buffer = new Uint8Array(pathOrBuffer.buffer);
		}
		if (buffer) {
			this.preloadedFiles.push({
				path: destPath,
				buffer: pathOrBuffer,
			});
			return Promise.resolve();
		}
		return Promise.reject(new Error('Invalid object for preloading'));
	};
};
