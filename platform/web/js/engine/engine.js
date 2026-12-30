/**
 * Projects exported for the Web expose the :js:class:`Engine` class to the JavaScript environment, that allows
 * fine control over the engine's start-up process.
 *
 * This API is built in an asynchronous manner and requires basic understanding
 * of `Promises <https://developer.mozilla.org/en-US/docs/Web/JavaScript/Guide/Using_promises>`__.
 *
 * @module Engine
 * @header Web export JavaScript reference
 */
const Engine = (function () {
	const preloader = new Preloader();

	let loadPromise = null;
	let loadPath = '';
	let initPromise = null;

	/**
	 * @classdesc The ``Engine`` class provides methods for loading and starting exported projects on the Web. For default export
	 * settings, this is already part of the exported HTML page. To understand practical use of the ``Engine`` class,
	 * see :ref:`Custom HTML page for Web export <doc_customizing_html5_shell>`.
	 *
	 * @description Create a new Engine instance with the given configuration.
	 *
	 * @global
	 * @constructor
	 * @param {?EngineConfig} initConfig The initial config for this instance.
	 */
	function Engine(initConfig) { // eslint-disable-line no-shadow
		this.config = new InternalConfig(initConfig);
		this.rtenv = null;
	}

	/**
	 * Load the engine from the specified base path.
	 *
	 * @export
	 * @param {string} basePath Base path of the engine to load.
	 * @param {number=} [size=0] The file size if known.
	 * @return {!Promise} A Promise that resolves once the engine is loaded.
	 *
	 * @function Engine.load
	 */
	Engine.load = function (basePath, size) {
		if (loadPromise == null) {
			loadPath = basePath;
			loadPromise = preloader.loadPromise(`${loadPath}.wasm`, size, true);
			requestAnimationFrame(preloader.animateProgress);
		}
		return loadPromise;
	};

	/**
	 * Unload the engine to free memory.
	 *
	 * This method will be called automatically depending on the configuration. See :js:attr:`unloadAfterInit`.
	 *
	 * @export
	 * @function Engine.unload
	 */
	Engine.unload = function () {
		loadPromise = null;
	};

	/**
	 * Safe Engine constructor, creates a new prototype for every new instance to avoid prototype pollution.
	 * @ignore
	 * @constructor
	 */
	function SafeEngine(initConfig) {
		// Godot-Noa: start-up stages for `EngineConfig.onStage`. A stage is reported once and never goes back.
		const STAGES = ['download', 'compile', 'prepare', 'start', 'ready'];
		let currentStage = -1;
		function reportStage(engine, stage) {
			const index = STAGES.indexOf(stage);
			if (index <= currentStage) {
				return;
			}
			currentStage = index;
			if (typeof (engine.config.onStage) === 'function') {
				try {
					engine.config.onStage(stage);
				} catch (e) {
					console.error(e); // eslint-disable-line no-console
				}
			}
		}

		// Resolves after the browser had a chance to paint (or after a short time in a hidden tab, where it never paints).
		function afterPaint() {
			return new Promise(function (resolve) {
				const timer = setTimeout(resolve, 100);
				requestAnimationFrame(function () {
					setTimeout(function () {
						clearTimeout(timer);
						resolve();
					}, 0);
				});
			});
		}

		const proto = /** @lends Engine.prototype */ {
			/**
			 * Initialize the engine instance. Optionally, pass the base path to the engine to load it,
			 * if it hasn't been loaded yet. See :js:meth:`Engine.load`.
			 *
			 * @export
			 * @param {string=} basePath Base path of the engine to load.
			 * @return {!Promise} A Promise that resolves once the engine is loaded and initialized.
			 */
			init: function (basePath) {
				if (initPromise) {
					return initPromise;
				}
				if (loadPromise == null) {
					if (!basePath) {
						initPromise = Promise.reject(new Error('A base path must be provided when calling `init` and the engine is not loaded.'));
						return initPromise;
					}
					Engine.load(basePath, this.config.fileSizes[`${basePath}.wasm`]);
				}
				const me = this;
				// Godot-Noa: report the start-up stage (see EngineConfig.onStage). A stage never goes back.
				const progress = { download: false, module: false, fs: false };
				function stageUpdate() {
					if (!progress.download) {
						reportStage(me, 'download');
					} else if (!progress.module) {
						reportStage(me, 'compile');
					} else if (!progress.fs) {
						reportStage(me, 'prepare');
					}
				}
				function doInit(promise) {
					// Care! Promise chaining is bogus with old emscripten versions.
					// This caused a regression with the Mono build (which uses an older emscripten version).
					// Make sure to test that when refactoring.
					return new Promise(function (resolve, reject) {
						promise.then(function (response) {
							const cloned = new Response(response.clone().body, { 'headers': [['content-type', 'application/wasm']] });
							// Godot-Noa: a module the browser cannot compile or start must reject, or the page hangs.
							const wasmStat = function () {
								return preloader.getFileStat(`${loadPath}.wasm`);
							};
							Godot(me.config.getModuleConfig(loadPath, cloned, function (err) {
								reject(Features.explainWasmError(err, wasmStat()));
							})).then(function (module) {
								const paths = me.config.persistentPaths;
								progress.module = true;
								stageUpdate();
								module['initFS'](paths).then(function (err) {
									progress.fs = true;
									me.rtenv = module;
									if (me.config.unloadAfterInit) {
										Engine.unload();
									}
									resolve();
								}, reject);
							}, function (err) {
								reject(Features.explainWasmError(err, wasmStat()));
							});
						}, reject);
					});
				}
				preloader.setProgressFunc(this.config.onProgress);
				preloader.setDownloadsDoneFunc(function () {
					progress.download = true;
					stageUpdate();
				});
				stageUpdate();
				initPromise = doInit(loadPromise);
				return initPromise;
			},

			/**
			 * Load a file so it is available in the instance's file system once it runs. Must be called **before** starting the
			 * instance.
			 *
			 * If not provided, the ``path`` is derived from the URL of the loaded file.
			 *
			 * @param {string|!ArrayBuffer} file The file to preload.
			 *
			 * If a ``string`` the file will be loaded from that path.
			 *
			 * If an ``ArrayBuffer`` or a view on one, the buffer will used as the content of the file.
			 *
			 * @export
			 * @param {string=} path Path by which the file will be accessible. Required, if ``file`` is not a string.
			 * @return {!Promise} A Promise that resolves once the file is loaded.
			 */
			preloadFile: function (file, path) {
				const size = typeof (file) == 'string' ? this.config.fileSizes[file] : 0;
				return preloader.preload(file, path, size);
			},

			/**
			 * Start the engine instance using the given override configuration (if any).
			 * :js:meth:`startGame <Engine.prototype.startGame>` can be used in typical cases instead.
			 *
			 * This will initialize the instance if it is not initialized. For manual initialization, see :js:meth:`init <Engine.prototype.init>`.
			 * The engine must be loaded beforehand.
			 *
			 * Fails if a canvas cannot be found on the page, or not specified in the configuration.
			 *
			 * @export
			 * @param {?EngineConfig} override An optional configuration override.
			 * @return {!Promise} A Promise that resolves once the engine started.
			 */
			start: function (override) {
				this.config.update(override);
				const me = this;
				return me.init().then(function () {
					if (!me.rtenv) {
						return Promise.reject(new Error('The engine must be initialized before it can be started'));
					}

					let config = {};
					try {
						config = me.config.getGodotConfig(function () {
							me.rtenv = null;
							reportStage(me, 'ready'); // The engine quit, there will be no first frame.
						}, function () {
							reportStage(me, 'ready');
						});
					} catch (e) {
						return Promise.reject(e);
					}
					// Godot configuration.
					me.rtenv['initConfig'](config);

					// Preload GDExtension libraries.
					if (me.config.gdextensionLibs.length > 0 && !me.rtenv['loadDynamicLibrary']) {
						return Promise.reject(new Error('GDExtension libraries are not supported by this engine version. '
							+ 'Enable "Extensions Support" for your export preset and/or build your custom template with "dlink_enabled=yes".'));
					}
					reportStage(me, 'start');
					// The engine boots in the page's main thread, so the page cannot repaint while it runs.
					// Let the browser paint the 'start' stage first (only if a page asked to be told about stages).
					const painted = typeof (me.config.onStage) === 'function' ? afterPaint() : Promise.resolve();
					return painted.then(function () {
						return new Promise(function (resolve, reject) {
							for (const file of preloader.preloadedFiles) {
								me.rtenv['copyToFS'](file.path, file.buffer);
							}
							preloader.preloadedFiles.length = 0; // Clear memory
							// Godot-Noa: a crash after start (a WebAssembly trap, e.g. out of memory on a small device) leaves a frozen
							// canvas. Say so on the page instead of failing silently.
							window.addEventListener('error', function (event) {
								const e = event['error'];
								const msg = String((e && e.message) || event['message'] || '');
								if ((typeof WebAssembly === 'object' && e instanceof WebAssembly.RuntimeError)
									|| /^(unreachable|memory access out of bounds|aborted)/i.test(msg)) {
									if (typeof (me.config.onAbort) === 'function') {
										me.config.onAbort(msg);
									} else {
										Features.showFatalNotice(Features.explainAbort(msg));
									}
								}
							});
							me.rtenv['callMain'](me.config.args);
							initPromise = null;
							me.installServiceWorker();
							resolve();
						});
					});
				});
			},

			/**
			 * Start the game instance using the given configuration override (if any).
			 *
			 * This will initialize the instance if it is not initialized. For manual initialization, see :js:meth:`init <Engine.prototype.init>`.
			 *
			 * This will load the engine if it is not loaded, and preload the main pck.
			 *
			 * This method expects the initial config (or the override) to have both the :js:attr:`executable` and :js:attr:`mainPack`
			 * properties set (normally done by the editor during export).
			 *
			 * @export
			 * @param {?EngineConfig} override An optional configuration override.
			 * @return {!Promise} A Promise that resolves once the game started.
			 */
			startGame: function (override) {
				this.config.update(override);
				// Add main-pack argument.
				const exe = this.config.executable;
				const pack = this.config.mainPack || `${exe}.pck`;
				this.config.args = ['--main-pack', pack].concat(this.config.args);
				// Start and init with execName as loadPath if not inited.
				const me = this;
				return Promise.all([
					this.init(exe),
					this.preloadFile(pack, pack),
				]).then(function () {
					return me.start.apply(me);
				});
			},

			/**
			 * Create a file at the specified ``path`` with the passed as ``buffer`` in the instance's file system.
			 *
			 * @export
			 * @param {string} path The location where the file will be created.
			 * @param {!ArrayBuffer} buffer The content of the file.
			 */
			copyToFS: function (path, buffer) {
				if (this.rtenv == null) {
					throw new Error('Engine must be inited before copying files');
				}
				this.rtenv['copyToFS'](path, buffer);
			},

			/**
			 * Request that the current instance quit.
			 *
			 * This is akin the user pressing the close button in the window manager, and will
			 * have no effect if the engine has crashed, or is stuck in a loop.
			 *
			 * @export
			 */
			requestQuit: function () {
				if (this.rtenv) {
					this.rtenv['request_quit']();
				}
			},

			/**
			 * Forcibly exit the current instance.
			 *
			 * This is akin to terminating the process on a regular OS, and *may* be able to terminate
			 * the engine and free resources even if the engine has crashed, or is stuck in a loop.
			 *
			 * @export
			 */
			forceQuit: function () {
				if (this.rtenv) {
					this.rtenv['force_quit']();
				}
			},

			/**
			 * Editor-Only.
			 *
			 * Adds a new EditorDebuggerSession connected via the given port.
			 *
			 * @export
			 * @param {!MessagePort} port The port used for the debugger session.
			 */
			addDebuggerSession: function (port) {
				if (this.rtenv) {
					this.rtenv['add_debugger_session'](port);
				}
			},

			/**
			 * Install the progressive-web app service worker.
			 *
			 * @export
			 * @return {!Promise} The service worker registration promise.
			 */
			installServiceWorker: function () {
				if (this.config.serviceWorker && 'serviceWorker' in navigator) {
					try {
						return navigator.serviceWorker.register(this.config.serviceWorker);
					} catch (e) {
						return Promise.reject(e);
					}
				}
				return Promise.resolve();
			},
		};

		Engine.prototype = proto;
		return new Engine(initConfig);
	}

	// Closure compiler exported static methods.
	SafeEngine['load'] = Engine.load;
	SafeEngine['unload'] = Engine.unload;

	// Feature-detection utilities.
	SafeEngine['isWebGLAvailable'] = Features.isWebGLAvailable;
	SafeEngine['isFetchAvailable'] = Features.isFetchAvailable;
	SafeEngine['isSecureContext'] = Features.isSecureContext;
	SafeEngine['isCrossOriginIsolated'] = Features.isCrossOriginIsolated;
	SafeEngine['isSharedArrayBufferAvailable'] = Features.isSharedArrayBufferAvailable;
	SafeEngine['isAudioWorkletAvailable'] = Features.isAudioWorkletAvailable;
	SafeEngine['getMissingFeatures'] = Features.getMissingFeatures;

	return SafeEngine;
}());
if (typeof window !== 'undefined') {
	window['Engine'] = Engine;
}
