/**************************************************************************/
/*  shader_gles3.h                                                        */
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

#ifdef GLES3_ENABLED

#include "core/templates/a_hash_map.h"
#include "core/templates/hash_map.h"
#include "core/templates/local_vector.h"
#include "core/templates/rid_owner.h"
#include "servers/rendering/rendering_server_types.h"

#include <platform_gl.h>

class StringBuilder;

// GL_KHR_parallel_shader_compile (also exposed by WebGL 2 and ANGLE). Not part of the generated loader, only the token is needed.
#ifndef GL_COMPLETION_STATUS_KHR
#define GL_COMPLETION_STATUS_KHR 0x91B1
#endif

class ShaderGLES3 {
public:
	struct TextureUniformData {
		StringName name;
		int array_size;
	};

protected:
	struct TexUnitPair {
		const char *name;
		int index;
	};

	struct UBOPair {
		const char *name;
		int index;
	};

	struct Specialization {
		const char *name;
		bool default_value = false;
	};

	struct Feedback {
		const char *name;
		uint64_t specialization;
	};

private:
	//versions
	CharString general_defines;

	// A version is a high-level construct which is a combination of built-in and user-defined shader code, Each user-created Shader makes one version
	// Variants use #ifdefs to toggle behavior on and off to change behavior of the shader
	// All variants are compiled each time a new version is created
	// Specializations use #ifdefs to toggle behavior on and off for performance, on supporting hardware, they will compile a version with everything enabled, and then compile more copies to improve performance
	// Use specializations to enable and disabled advanced features, use variants to toggle behavior when different data may be used (e.g. using a samplerArray vs a sampler, or doing a depth prepass vs a color pass)
	struct Version {
		LocalVector<TextureUniformData> texture_uniforms;
		CharString uniforms;
		CharString vertex_globals;
		CharString fragment_globals;
		HashMap<StringName, CharString> code_sections;
		Vector<CharString> custom_defines;

		struct Specialization {
			GLuint id;
			GLuint vert_id;
			GLuint frag_id;
			LocalVector<GLint> uniform_location;
			LocalVector<GLint> texture_uniform_locations;
			bool build_queued = false;
			bool ok = false;
			// Compilation was started but the result has not been collected yet (see `_compile_specialization_start()`).
			bool pending = false;
			Specialization() {
				id = 0;
				vert_id = 0;
				frag_id = 0;
			}
		};

		LocalVector<AHashMap<uint64_t, Specialization>> variants;

		// Specializations that are still compiling in the background (asynchronous compilation only).
		struct PendingSpecialization {
			uint32_t variant;
			uint64_t specialization;
			bool started = false; // Handed to the driver. Not-started ones are started a few per frame.
		};
		LocalVector<PendingSpecialization> pending;
	};

	void _get_uniform_locations(Version::Specialization &spec, Version *p_version);
	void _compile_specialization(Version::Specialization &spec, uint32_t p_variant, Version *p_version, uint64_t p_specialization);
	void _compile_specialization_start(Version::Specialization &spec, uint32_t p_variant, Version *p_version, uint64_t p_specialization);
	void _compile_specialization_finish(Version::Specialization &spec, uint32_t p_variant, Version *p_version, uint64_t p_specialization);
	static bool _specialization_is_complete(const Version::Specialization &p_spec);

	// Collects the specializations of the version that the driver has finished. Returns true when none is left.
	bool _poll_version(Version *p_version);
	// Blocks until the specialization is usable (it may have been started in the background).
	void _finish_pending_specialization(Version *p_version, uint32_t p_variant, uint64_t p_specialization);
	void _remember_specialization(uint32_t p_variant, uint64_t p_specialization);
	void _start_pending_specialization(Version *p_version, Version::PendingSpecialization &r_pending);

	void _clear_version(Version *p_version);
	void _initialize_version(Version *p_version, bool p_async = false);

	// Specializations that were needed lately. A shader that is compiled in the background starts them together with its
	// default specialization, so that it does not have to compile them on the spot at its first draw.
	LocalVector<Version::PendingSpecialization> recent_specializations;

	static inline bool parallel_compile_supported = false;
	static inline bool parallel_compile_enabled = false;
	static inline bool async_compile_enabled = false;
	static inline uint64_t async_start_usec_used = 0;
	static constexpr uint64_t async_start_budget_usec = 8000;

	RID_Owner<Version, true> version_owner;

	struct StageTemplate {
		struct Chunk {
			enum Type {
				TYPE_MATERIAL_UNIFORMS,
				TYPE_VERTEX_GLOBALS,
				TYPE_FRAGMENT_GLOBALS,
				TYPE_CODE,
				TYPE_TEXT
			};

			Type type;
			StringName code;
			CharString text;
		};
		LocalVector<Chunk> chunks;
	};

	String name;

	String base_sha256;

	static String shader_cache_dir;
	static bool shader_cache_cleanup_on_start;
	static bool shader_cache_save_compressed;
	static bool shader_cache_save_compressed_zstd;
	static bool shader_cache_save_debug;
	bool shader_cache_dir_valid = false;

	GLint max_image_units = 0;

	enum StageType {
		STAGE_TYPE_VERTEX,
		STAGE_TYPE_FRAGMENT,
		STAGE_TYPE_MAX,
	};

	StageTemplate stage_templates[STAGE_TYPE_MAX];

	void _build_variant_code(StringBuilder &p_builder, uint32_t p_variant, const Version *p_version, StageType p_stage_type, uint64_t p_specialization);

	void _add_stage(const char *p_code, StageType p_stage_type);

	String _version_get_sha1(Version *p_version) const;
	bool _load_from_cache(Version *p_version);
	void _save_to_cache(Version *p_version);

	const char **uniform_names = nullptr;
	int uniform_count = 0;
	const UBOPair *ubo_pairs = nullptr;
	int ubo_count = 0;
	const Feedback *feedbacks;
	int feedback_count = 0;
	const TexUnitPair *texunit_pairs = nullptr;
	int texunit_pair_count = 0;
	int specialization_count = 0;
	const Specialization *specializations = nullptr;
	uint64_t specialization_default_mask = 0;
	const char **variant_defines = nullptr;
	int variant_count = 0;

	int base_texture_index = 0;
	Version::Specialization *current_shader = nullptr;

protected:
	ShaderGLES3();
	// Decompresses the shader code embedded in the headers generated by `gles3_builders.py`.
	static CharString _decompress_code(const uint8_t *p_compressed, int p_compressed_size, int p_size);
	void _setup(const char *p_vertex_code, const char *p_fragment_code, const char *p_name, int p_uniform_count, const char **p_uniform_names, int p_ubo_count, const UBOPair *p_ubos, int p_feedback_count, const Feedback *p_feedback, int p_texture_count, const TexUnitPair *p_tex_units, int p_specialization_count, const Specialization *p_specializations, int p_variant_count, const char **p_variants);

	_FORCE_INLINE_ bool _version_bind_shader(RID p_version, int p_variant, uint64_t p_specialization) {
		ERR_FAIL_INDEX_V(p_variant, variant_count, false);

		Version *version = version_owner.get_or_null(p_version);
		ERR_FAIL_NULL_V(version, false);

		if (version->variants.is_empty()) {
			_initialize_version(version); //may lack initialization
		}

		Version::Specialization *spec = version->variants[p_variant].getptr(p_specialization);
		if (!spec) {
			// Compile on the spot. Shaders that are drawn with asynchronous compilation only get here for the rare
			// specializations that their warm-up did not cover.
			Version::Specialization s;
			_compile_specialization(s, p_variant, version, p_specialization);
			version->variants[p_variant].insert(p_specialization, s);
			spec = version->variants[p_variant].getptr(p_specialization);
			if (async_compile_enabled) {
				_remember_specialization(p_variant, p_specialization);
			}
			if (shader_cache_dir_valid) {
				_save_to_cache(version);
			}
		} else if (unlikely(spec->pending)) {
			// Started in the background but needed now.
			_finish_pending_specialization(version, p_variant, p_specialization);
			spec = version->variants[p_variant].getptr(p_specialization);
		} else if (spec->build_queued) {
			// Still queued, wait
			spec = version->variants[p_variant].getptr(specialization_default_mask);
		}

		if (!spec || !spec->ok) {
			WARN_PRINT_ONCE("shader failed to compile, unable to bind shader.");
			return false;
		}

		glUseProgram(spec->id);
		current_shader = spec;
		return true;
	}

	_FORCE_INLINE_ int _version_get_uniform(int p_which, RID p_version, int p_variant, uint64_t p_specialization) {
		ERR_FAIL_INDEX_V(p_which, uniform_count, -1);
		Version *version = version_owner.get_or_null(p_version);
		ERR_FAIL_NULL_V(version, -1);
		ERR_FAIL_INDEX_V(p_variant, int(version->variants.size()), -1);
		Version::Specialization *spec = version->variants[p_variant].getptr(p_specialization);
		ERR_FAIL_NULL_V(spec, -1);
		ERR_FAIL_INDEX_V(p_which, int(spec->uniform_location.size()), -1);
		return spec->uniform_location[p_which];
	}

	virtual void _init() = 0;

public:
	RID version_create();

	void version_set_code(RID p_version, const HashMap<String, String> &p_code, const String &p_uniforms, const String &p_vertex_globals, const String &p_fragment_globals, const Vector<String> &p_custom_defines, const LocalVector<ShaderGLES3::TextureUniformData> &p_texture_uniforms, bool p_initialize = false);

	bool version_is_valid(RID p_version);

	bool version_free(RID p_version);

	// True when a shader can be queried without waiting for the driver (GL_KHR_parallel_shader_compile).
	static void set_parallel_compile_supported(bool p_supported) { parallel_compile_supported = p_supported; }
	static bool is_parallel_compile_supported() { return parallel_compile_supported; }
	// Project setting rendering/shader_compiler/async_compile/enabled. Off: shaders are compiled one stage after the other
	// and waited for right away, exactly as without GL_KHR_parallel_shader_compile.
	static void set_parallel_compile_enabled(bool p_enabled) { parallel_compile_enabled = p_enabled; }
	static bool is_parallel_compile_active() { return parallel_compile_supported && (parallel_compile_enabled || async_compile_enabled); }
	// Whether shaders are compiled in the background and `version_is_ready()` may answer "not yet".
	static void set_async_compile_enabled(bool p_enabled) { async_compile_enabled = p_enabled && parallel_compile_supported; }
	static bool is_async_compile_enabled() { return async_compile_enabled; }

	// To be called once per frame: allows the next batch of shaders to be handed to the driver.
	static void begin_async_frame() { async_start_usec_used = 0; }

	// Non-blocking. Starts compiling the version if that did not happen yet and tells whether every variant can be used.
	// Always true without asynchronous compilation.
	bool version_is_ready(RID p_version);
	// Blocking counterpart of `version_is_ready()`: compiles the version if needed and waits until it can be used.
	void version_wait_ready(RID p_version);

	static void set_shader_cache_dir(const String &p_dir);
	static void set_shader_cache_save_compressed(bool p_enable);
	static void set_shader_cache_save_compressed_zstd(bool p_enable);
	static void set_shader_cache_save_debug(bool p_enable);

	RenderingServerTypes::ShaderNativeSourceCode version_get_native_source_code(RID p_version);

	void initialize(const String &p_general_defines = "", int p_base_texture_index = 0);
	virtual ~ShaderGLES3();
};

#endif // GLES3_ENABLED
