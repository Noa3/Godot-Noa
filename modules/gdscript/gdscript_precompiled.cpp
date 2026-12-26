/**************************************************************************/
/*  gdscript_precompiled.cpp                                              */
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

#include "gdscript_precompiled.h"

#include "gdscript.h"
#include "gdscript_cache.h"
#include "gdscript_function_serializer.h"

#include "core/config/engine.h"
#include "core/crypto/crypto_core.h"
#include "core/io/compression.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/os/os.h"

// Layout:
//   header (not covered by the check value): magic, format version, pointer size, engine version string and hash,
//     number of opcodes, number of variant types and operators, source hash, payload size, SHA-256 of the payload
//   payload: dependencies, then the script tree (names of all scripts), then the data of every script in the same order.
// All sizes read from the data are checked against what is left before anything is allocated.

static constexpr uint32_t PRECOMPILED_MAGIC = 0x43504447; // "GDPC"
static constexpr uint32_t MAX_SCRIPTS = 4096;
static constexpr uint32_t MAX_DEPTH = 64;

uint32_t GDScriptPrecompiled::hash_source(const String &p_source, const Vector<uint8_t> &p_binary_tokens) {
	if (!p_binary_tokens.is_empty()) {
		return hash_djb2_buffer(p_binary_tokens.ptr(), p_binary_tokens.size());
	}
	return p_source.hash();
}

Vector<uint8_t> GDScriptPrecompiled::find(const String &p_script_path) {
	if (p_script_path.is_empty()) {
		return Vector<uint8_t>();
	}
	const String file = ResourceLoader::path_remap(p_script_path) + "." + FILE_EXTENSION;
	if (!FileAccess::exists(file)) {
		return Vector<uint8_t>();
	}
	return FileAccess::get_file_as_bytes(file);
}

static String _engine_version() {
	const Dictionary info = Engine::get_singleton()->get_version_info();
	return String(info.get("string", String())) + "/" + String(info.get("hash", String()));
}

#ifdef TOOLS_ENABLED

bool GDScriptPrecompiled::_write_member_info(Serializer::Writer &w, const StringName &p_name, const GDScript::MemberInfo &p_info) {
	w.name(p_name);
	w.i32(p_info.index);
	w.name(p_info.setter);
	w.name(p_info.getter);
	return Serializer::_write_type(w, p_info.data_type) && Serializer::_write_property_info(w, p_info.property_info);
}

bool GDScriptPrecompiled::_write_tree(Serializer::Writer &w, const GDScript *p_script) {
	w.str(p_script->fully_qualified_name);
	w.name(p_script->local_name);
	w.name(p_script->global_name);
	w.str(p_script->simplified_icon_path);
	w.u32(p_script->subclasses.size());
	for (const KeyValue<StringName, Ref<GDScript>> &E : p_script->subclasses) {
		w.name(E.key);
		if (E.value.is_null() || !_write_tree(w, E.value.ptr())) {
			return false;
		}
	}
	return true;
}

bool GDScriptPrecompiled::_write_function_blob(Serializer::Writer &w, const GDScriptFunction *p_function) {
	Vector<uint8_t> blob;
	if (Serializer::serialize(p_function, blob) != OK) {
		if (!OS::get_singleton()->get_environment("GODOT_GDSCRIPT_ROUNDTRIP_VERBOSE").is_empty()) {
			fprintf(stderr, "GDScript precompiled: cannot save function %s (serializer line %d)\n", String(p_function->get_name()).utf8().get_data(), Serializer::get_failure_line());
		}
		return false;
	}
	// The function writer has its own writer, so references to other scripts are collected again here.
	w.u32(blob.size());
	w.bytes(blob.ptr(), blob.size());
	return true;
}

bool GDScriptPrecompiled::_write_payload(Serializer::Writer &w, const GDScript *p_script) {
	w.u8(p_script->tool ? 1 : 0);
	w.u8(p_script->_is_abstract ? 1 : 0);
	if (p_script->native.is_null()) {
		return false;
	}
	w.name(p_script->native->get_name());
	if (p_script->base.is_valid()) {
		w.u8(1);
		if (!Serializer::_write_script(w, p_script->base.ptr())) {
			return false;
		}
	} else {
		w.u8(0);
	}

	w.u32(p_script->members.size());
	for (const StringName &member : p_script->members) {
		w.name(member);
	}
	w.u32(p_script->member_indices.size());
	for (const KeyValue<StringName, GDScript::MemberInfo> &E : p_script->member_indices) {
		if (!_write_member_info(w, E.key, E.value)) {
			return false;
		}
	}
	w.u32(p_script->static_variables_indices.size());
	for (const KeyValue<StringName, GDScript::MemberInfo> &E : p_script->static_variables_indices) {
		if (!_write_member_info(w, E.key, E.value)) {
			return false;
		}
	}

	// Inner classes are also constants, they are put back from the tree.
	uint32_t constant_count = 0;
	for (const KeyValue<StringName, Variant> &E : p_script->constants) {
		if (!p_script->subclasses.has(E.key)) {
			constant_count++;
		}
	}
	w.u32(constant_count);
	for (const KeyValue<StringName, Variant> &E : p_script->constants) {
		if (p_script->subclasses.has(E.key)) {
			continue;
		}
		w.name(E.key);
		if (!Serializer::_write_variant(w, E.value)) {
			return false;
		}
	}

	w.u32(p_script->_signals.size());
	for (const KeyValue<StringName, MethodInfo> &E : p_script->_signals) {
		w.name(E.key);
		if (!Serializer::_write_method_info(w, E.value)) {
			return false;
		}
	}
	if (!Serializer::_write_variant(w, p_script->rpc_config)) {
		return false;
	}

	w.u32(p_script->member_functions.size());
	for (const KeyValue<StringName, GDScriptFunction *> &E : p_script->member_functions) {
		if (E.value == nullptr || E.value->get_name() != E.key) {
			return false;
		}
		w.name(E.key);
		if (!_write_function_blob(w, E.value)) {
			return false;
		}
	}
	// Direct pointers into `member_functions`, stored as names.
	const GDScriptFunction *special[3] = { p_script->initializer, p_script->_get_function, p_script->_set_function };
	for (const GDScriptFunction *function : special) {
		if (function == nullptr) {
			w.name(StringName());
		} else {
			const GDScriptFunction *const *member = p_script->member_functions.getptr(function->get_name());
			if (member == nullptr || *member != function) {
				return false;
			}
			w.name(function->get_name());
		}
	}
	const GDScriptFunction *implicit[3] = { p_script->implicit_initializer, p_script->implicit_ready, p_script->static_initializer };
	for (const GDScriptFunction *function : implicit) {
		w.u8(function != nullptr ? 1 : 0);
		if (function != nullptr && !_write_function_blob(w, function)) {
			return false;
		}
	}
	return true;
}

bool GDScriptPrecompiled::_write_payloads(Serializer::Writer &w, const GDScript *p_script) {
	if (!_write_payload(w, p_script)) {
		return false;
	}
	for (const KeyValue<StringName, Ref<GDScript>> &E : p_script->subclasses) {
		if (!_write_payloads(w, E.value.ptr())) {
			return false;
		}
	}
	return true;
}

Error GDScriptPrecompiled::save(const GDScript *p_root, uint32_t p_source_hash, Vector<uint8_t> &r_data) {
	ERR_FAIL_NULL_V(p_root, ERR_INVALID_PARAMETER);
	ERR_FAIL_COND_V(!p_root->is_root_script() || !p_root->valid, ERR_INVALID_PARAMETER);
	const String path = p_root->get_path();
	if (path.is_empty() || path.contains("::")) {
		return ERR_UNAVAILABLE; // Built-in script.
	}

	Serializer::Writer payload;
	payload.own_path = path;
	Serializer::reset_failure_line();
	if (!_write_tree(payload, p_root) || !_write_payloads(payload, p_root)) {
		return ERR_UNAVAILABLE;
	}
	// Scripts that functions refer to are stored as paths. `load()` gets them through `GDScriptCache::get_shallow_script()`,
	// which records them as dependencies of this script, and `GDScriptCache::finish_compiling()` loads them in full.

	// The payload is mostly lists of small numbers and compresses well. The check value covers the stored (compressed) bytes.
	Vector<uint8_t> stored;
	stored.resize(Compression::get_max_compressed_buffer_size(payload.data.size(), Compression::MODE_ZSTD));
	// Saving happens once per script at export (and is cached), loading is not slower with a stronger level: use a high one.
	const int previous_level = Compression::zstd_level;
	Compression::zstd_level = 19;
	const int64_t stored_size = Compression::compress(stored.ptrw(), payload.data.ptr(), payload.data.size(), Compression::MODE_ZSTD);
	Compression::zstd_level = previous_level;
	ERR_FAIL_COND_V(stored_size <= 0, ERR_BUG);
	stored.resize(stored_size);

	unsigned char hash[32];
	ERR_FAIL_COND_V(CryptoCore::sha256(stored.ptr(), stored.size(), hash) != OK, ERR_BUG);

	Serializer::Writer header;
	header.u32(PRECOMPILED_MAGIC);
	header.u32(FORMAT_VERSION);
	header.u8(sizeof(void *));
	header.u8(sizeof(real_t));
	header.str(_engine_version());
	header.u32(GDScriptFunction::OPCODE_END);
	header.u32(Variant::VARIANT_MAX);
	header.u32(Variant::OP_MAX);
	header.u32(p_source_hash);
	header.u32(stored.size());
	header.u32(payload.data.size());
	header.bytes(hash, 32);
	header.bytes(stored.ptr(), stored.size());
	r_data = header.data;
	return OK;
}

#endif // TOOLS_ENABLED

static constexpr uint32_t MAX_PAYLOAD_SIZE = 64 * 1024 * 1024;

// `r_payload` covers the stored (compressed) bytes, `r_raw_size` is the size they must have after decompressing.
static Error _check_header(GDScriptFunctionSerializer::Reader &r, uint32_t p_source_hash, GDScriptFunctionSerializer::Reader &r_payload, uint32_t &r_raw_size) {
	if (r.u32() != PRECOMPILED_MAGIC || r.failed) {
		return ERR_FILE_UNRECOGNIZED;
	}
	if (r.u32() != GDScriptPrecompiled::FORMAT_VERSION) {
		return ERR_FILE_UNRECOGNIZED;
	}
	if (r.u8() != sizeof(void *) || r.u8() != sizeof(real_t)) {
		return ERR_FILE_UNRECOGNIZED;
	}
	if (r.str() != _engine_version()) {
		return ERR_FILE_UNRECOGNIZED;
	}
	if (r.u32() != (uint32_t)GDScriptFunction::OPCODE_END || r.u32() != (uint32_t)Variant::VARIANT_MAX || r.u32() != (uint32_t)Variant::OP_MAX) {
		return ERR_FILE_UNRECOGNIZED;
	}
	if (r.u32() != p_source_hash) {
		return ERR_INVALID_DATA; // The script changed after the data was made.
	}
	const uint32_t payload_size = r.u32();
	r_raw_size = r.u32();
	if (r.failed || r_raw_size > MAX_PAYLOAD_SIZE || r.size - r.pos < 32 || (uint32_t)(r.size - r.pos - 32) != payload_size) {
		return ERR_FILE_CORRUPT;
	}
	unsigned char expected[32];
	memcpy(expected, r.data + r.pos, 32);
	r.pos += 32;
	unsigned char actual[32];
	if (CryptoCore::sha256(r.data + r.pos, payload_size, actual) != OK || memcmp(expected, actual, 32) != 0) {
		return ERR_FILE_CORRUPT;
	}
	r_payload.data = r.data + r.pos;
	r_payload.size = payload_size;
	r_payload.pos = 0;
	return OK;
}

bool GDScriptPrecompiled::_read_member_info(Serializer::Reader &r, GDScript *p_script, StringName &r_name, GDScript::MemberInfo &r_info) {
	r_name = r.name();
	r_info.index = r.i32();
	r_info.setter = r.name();
	r_info.getter = r.name();
	if (r.failed || r_info.index < 0 || !Serializer::_read_type(r, p_script, r_info.data_type) || !Serializer::_read_property_info(r, r_info.property_info)) {
		return false;
	}
	return true;
}

// Creates the scripts of the tree. Existing inner classes with the same name are reused so references to them stay valid.
bool GDScriptPrecompiled::_read_tree(Serializer::Reader &r, GDScript *p_script, Vector<GDScript *> &r_scripts, int p_depth) {
	if (p_depth > (int)MAX_DEPTH || r_scripts.size() >= (int)MAX_SCRIPTS) {
		return false;
	}
	r_scripts.push_back(p_script);
	p_script->fully_qualified_name = r.str();
	p_script->local_name = r.name();
	p_script->global_name = r.name();
	p_script->simplified_icon_path = r.str();
	const uint32_t count = r.count();
	if (r.failed) {
		return false;
	}
	HashMap<StringName, Ref<GDScript>> old_subclasses = std::move(p_script->subclasses);
	p_script->subclasses.clear();
	for (uint32_t i = 0; i < count; i++) {
		const StringName name = r.name();
		if (r.failed || p_script->subclasses.has(name)) {
			return false;
		}
		Ref<GDScript> subclass;
		if (old_subclasses.has(name)) {
			subclass = old_subclasses[name];
		} else {
			subclass.instantiate();
		}
		subclass->_owner = p_script;
		subclass->path = p_script->path;
		p_script->subclasses.insert(name, subclass);
		if (!_read_tree(r, subclass.ptr(), r_scripts, p_depth + 1)) {
			return false;
		}
	}
	return true;
}

// Removes everything the compiler would have produced, like the start of `GDScriptCompiler::_prepare_compilation()`.
void GDScriptPrecompiled::_clear_compiled_state(GDScript *p_script) {
	p_script->clearing = true;
	p_script->cancel_pending_functions(true);
	p_script->native = Ref<GDScriptNativeClass>();
	p_script->base = Ref<GDScript>();
	p_script->members.clear();
	HashMap<StringName, Variant> constants = std::move(p_script->constants);
	p_script->constants.clear();
	constants.clear();
	HashMap<StringName, GDScriptFunction *> member_functions = std::move(p_script->member_functions);
	p_script->member_functions.clear();
	// Lambdas can share a name with a real function and remove it when they are deleted, so the lambdas go first.
	for (const KeyValue<StringName, GDScriptFunction *> &E : member_functions) {
		memdelete(E.value);
	}
	memdelete(p_script->implicit_initializer);
	memdelete(p_script->implicit_ready);
	memdelete(p_script->static_initializer);
	p_script->member_functions.clear();
	p_script->_get_function = nullptr;
	p_script->_set_function = nullptr;
	p_script->member_indices.clear();
	p_script->static_variables_indices.clear();
	p_script->static_variables.clear();
	p_script->_signals.clear();
	p_script->initializer = nullptr;
	p_script->implicit_initializer = nullptr;
	p_script->implicit_ready = nullptr;
	p_script->static_initializer = nullptr;
	p_script->rpc_config.clear();
	p_script->lambda_info.clear();
	p_script->clearing = false;
}

GDScriptFunction *GDScriptPrecompiled::_read_function_blob(Serializer::Reader &r, GDScript *p_script) {
	const uint32_t size = r.count();
	if (r.failed || !r.has(size)) {
		return nullptr;
	}
	Vector<uint8_t> blob;
	blob.resize(size);
	if (size > 0) {
		memcpy(blob.ptrw(), r.data + r.pos, size);
	}
	r.pos += size;
	Error err = OK;
	return Serializer::deserialize(blob, p_script, err);
}

bool GDScriptPrecompiled::_read_payload(Serializer::Reader &r, GDScript *p_script) {
	const bool tool = r.u8() != 0;
	const bool abstract = r.u8() != 0;
	const StringName native_name = r.name();
	if (r.failed) {
		return false;
	}
	const int *native_index = GDScriptLanguage::get_singleton()->get_global_map().getptr(native_name);
	if (native_index == nullptr || *native_index < 0 || *native_index >= GDScriptLanguage::get_singleton()->get_global_array_size()) {
		return false;
	}
	Ref<GDScriptNativeClass> native = GDScriptLanguage::get_singleton()->get_global_array()[*native_index];
	if (native.is_null()) {
		return false;
	}
	p_script->tool = tool;
	p_script->_is_abstract = abstract;
	p_script->native = native;

	const uint8_t has_base = r.u8();
	if (has_base > 1) {
		return false;
	}
	if (has_base) {
		Ref<GDScript> base = Serializer::_read_script(r, p_script);
		if (base.is_null()) {
			return false;
		}
		p_script->base = base;
	}

	const uint32_t member_count = r.count();
	for (uint32_t i = 0; i < member_count && !r.failed; i++) {
		p_script->members.insert(r.name());
	}
	uint32_t index_count = r.count();
	for (uint32_t i = 0; i < index_count && !r.failed; i++) {
		StringName name;
		GDScript::MemberInfo info;
		if (!_read_member_info(r, p_script, name, info) || (uint32_t)info.index >= MAX_SCRIPTS * 64) {
			return false;
		}
		p_script->member_indices.insert(name, info);
	}
	// Member indices must be unique and without gaps, instances use them as positions in an array.
	{
		LocalVector<bool> used;
		used.resize(p_script->member_indices.size());
		for (uint32_t i = 0; i < used.size(); i++) {
			used[i] = false;
		}
		for (const KeyValue<StringName, GDScript::MemberInfo> &E : p_script->member_indices) {
			if ((uint32_t)E.value.index >= used.size() || used[E.value.index]) {
				return false;
			}
			used[E.value.index] = true;
		}
	}
	index_count = r.count();
	for (uint32_t i = 0; i < index_count && !r.failed; i++) {
		StringName name;
		GDScript::MemberInfo info;
		if (!_read_member_info(r, p_script, name, info)) {
			return false;
		}
		p_script->static_variables_indices.insert(name, info);
	}
	{
		LocalVector<bool> used;
		used.resize(p_script->static_variables_indices.size());
		for (uint32_t i = 0; i < used.size(); i++) {
			used[i] = false;
		}
		for (const KeyValue<StringName, GDScript::MemberInfo> &E : p_script->static_variables_indices) {
			if ((uint32_t)E.value.index >= used.size() || used[E.value.index]) {
				return false;
			}
			used[E.value.index] = true;
		}
	}
	p_script->static_variables.resize(p_script->static_variables_indices.size());

	const uint32_t constant_count = r.count();
	for (uint32_t i = 0; i < constant_count && !r.failed; i++) {
		const StringName name = r.name();
		Variant value;
		if (!Serializer::_read_variant(r, p_script, value)) {
			return false;
		}
		p_script->constants.insert(name, value);
	}
	for (const KeyValue<StringName, Ref<GDScript>> &E : p_script->subclasses) {
		p_script->constants.insert(E.key, E.value);
	}

	const uint32_t signal_count = r.count();
	for (uint32_t i = 0; i < signal_count && !r.failed; i++) {
		const StringName name = r.name();
		MethodInfo info;
		if (!Serializer::_read_method_info(r, p_script, info)) {
			return false;
		}
		p_script->_signals[name] = info;
	}
	Variant rpc_config;
	if (!Serializer::_read_variant(r, p_script, rpc_config) || rpc_config.get_type() != Variant::DICTIONARY) {
		return false;
	}
	p_script->rpc_config = rpc_config;

	const uint32_t function_count = r.count();
	for (uint32_t i = 0; i < function_count && !r.failed; i++) {
		const StringName name = r.name();
		GDScriptFunction *function = _read_function_blob(r, p_script);
		if (function == nullptr) {
			return false;
		}
		if (function->get_name() != name || p_script->member_functions.has(name)) {
			function->name = StringName("@discarded");
			memdelete(function);
			return false;
		}
		p_script->member_functions.insert(name, function);
	}
	GDScriptFunction **special[3] = { &p_script->initializer, &p_script->_get_function, &p_script->_set_function };
	for (GDScriptFunction **target : special) {
		const StringName name = r.name();
		if (r.failed) {
			return false;
		}
		if (name != StringName()) {
			GDScriptFunction *const *function = p_script->member_functions.getptr(name);
			if (function == nullptr) {
				return false;
			}
			*target = *function;
		}
	}
	GDScriptFunction **implicit[3] = { &p_script->implicit_initializer, &p_script->implicit_ready, &p_script->static_initializer };
	for (GDScriptFunction **target : implicit) {
		const uint8_t present = r.u8();
		if (r.failed || present > 1) {
			return false;
		}
		if (present) {
			*target = _read_function_blob(r, p_script);
			if (*target == nullptr) {
				return false;
			}
		}
	}
	return !r.failed;
}

Error GDScriptPrecompiled::check(const Vector<uint8_t> &p_data, uint32_t p_source_hash) {
	GDScriptFunctionSerializer::Reader file;
	file.data = p_data.ptr();
	file.size = p_data.size();
	GDScriptFunctionSerializer::Reader payload;
	uint32_t raw_size = 0;
	return _check_header(file, p_source_hash, payload, raw_size);
}

Error GDScriptPrecompiled::load(GDScript *p_root, const Vector<uint8_t> &p_data, uint32_t p_source_hash) {
	ERR_FAIL_NULL_V(p_root, ERR_INVALID_PARAMETER);
	GDScriptFunctionSerializer::Reader file;
	file.data = p_data.ptr();
	file.size = p_data.size();
	GDScriptFunctionSerializer::Reader stored;
	uint32_t raw_size = 0;
	Error err = _check_header(file, p_source_hash, stored, raw_size);
	if (err != OK) {
		return err;
	}
	Vector<uint8_t> raw;
	raw.resize(raw_size);
	if (raw_size == 0 || Compression::decompress(raw.ptrw(), raw_size, stored.data, stored.size, Compression::MODE_ZSTD) != (int64_t)raw_size) {
		return ERR_FILE_CORRUPT;
	}
	GDScriptFunctionSerializer::Reader payload;
	payload.data = raw.ptr();
	payload.size = raw.size();

	p_root->_owner = nullptr;
	Vector<GDScript *> scripts;
	if (!_read_tree(payload, p_root, scripts, 0)) {
		return ERR_FILE_CORRUPT;
	}
	// Scripts that were compiled before are cleared first, new ones have nothing to clear.
	for (GDScript *script : scripts) {
		_clear_compiled_state(script);
	}
	for (GDScript *script : scripts) {
		if (!_read_payload(payload, script)) {
			return ERR_FILE_CORRUPT;
		}
	}
	if (payload.failed || payload.pos != payload.size) {
		return ERR_FILE_CORRUPT;
	}

	bool has_static_data = false;
	for (GDScript *script : scripts) {
		script->_static_default_init();
		script->valid = true;
		has_static_data = has_static_data || script->static_initializer != nullptr || !script->static_variables_indices.is_empty();
	}
	if (has_static_data) {
		GDScriptCache::add_static_script(Ref<GDScript>(p_root));
	}
	return GDScriptCache::finish_compiling(p_root->get_path());
}

#ifdef TOOLS_ENABLED

Error GDScriptPrecompiled::roundtrip(GDScript *p_root, uint32_t p_source_hash) {
	Vector<uint8_t> data;
	Error err = save(p_root, p_source_hash, data);
	if (err != OK) {
		fprintf(stderr, "GDScript roundtrip: cannot save script %s (error %d, serializer line %d)\n", p_root->get_path().utf8().get_data(), (int)err, Serializer::get_failure_line());
		return err;
	}
	err = load(p_root, data, p_source_hash);
	if (err == OK && !OS::get_singleton()->get_environment("GODOT_GDSCRIPT_ROUNDTRIP_VERBOSE").is_empty()) {
		fprintf(stderr, "GDScript roundtrip: ok %s (%d bytes)\n", p_root->get_path().utf8().get_data(), (int)data.size());
	}
	if (err != OK) {
		fprintf(stderr, "GDScript roundtrip: cannot load script %s (error %d)\n", p_root->get_path().utf8().get_data(), (int)err);
	}
	return err;
}

#endif // TOOLS_ENABLED
