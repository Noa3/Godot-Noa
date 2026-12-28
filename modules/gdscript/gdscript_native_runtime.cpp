/**************************************************************************/
/*  gdscript_native_runtime.cpp                                           */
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

#include "gdscript_native_runtime.h"

#include "gdscript.h"
#include "gdscript_function.h"

#include "core/io/file_access.h"
#include "core/os/mutex.h"
#include "core/os/os.h"
#include "core/templates/local_vector.h"
#include "core/templates/safe_refcount.h"
#include "core/variant/variant_internal.h"

static_assert(ERR_INVALID_PARAMETER == 31, "The generated code returns this value from resize().");

namespace {

Mutex &_mutex() {
	static Mutex m;
	return m;
}

const GDNTable *table = nullptr;
bool searched = false;
HashMap<String, Vector<const GDNEntry *>> by_script;
void *library_handle = nullptr;
SafeNumeric<uint64_t> call_count;
#ifdef DEBUG_ENABLED
bool continue_on_zero_division = false;
#else
bool continue_on_zero_division = true;
#endif

// Memory of the arrays that one native call makes. Freed when the call ends, whatever way it ends.
struct NativeCallArena {
	LocalVector<void *> blocks;
	int64_t total = 0;
	static constexpr int64_t MAX_TOTAL = int64_t(1) << 30;

	static void *alloc(void *p_ctx, int64_t p_size) {
		NativeCallArena *a = static_cast<NativeCallArena *>(p_ctx);
		if (p_size <= 0 || p_size > MAX_TOTAL - a->total) {
			return nullptr;
		}
		void *p = memalloc(p_size);
		if (p) {
			a->total += p_size;
			a->blocks.push_back(p);
		}
		return p;
	}

	~NativeCallArena() {
		for (void *p : blocks) {
			memfree(p);
		}
	}
};

// Copies what a native function returned into a packed array of the type the function declares.
template <typename T, typename A>
A _native_to_packed(const GDNVal &p_ret) {
	A result;
	if (p_ret.a.n > 0 && p_ret.a.p) {
		result.resize(p_ret.a.n);
		memcpy(result.ptrw(), p_ret.a.p, sizeof(T) * p_ret.a.n);
	}
	return result;
}

void _use_table(const GDNTable *p_table) {
	table = p_table;
	by_script.clear();
	for (int i = 0; i < p_table->count; i++) {
		by_script[String::utf8(p_table->entries[i].script)].push_back(&p_table->entries[i]);
	}
}

} // namespace

String GDScriptNativeRuntime::_class_path_of(const GDScript *p_script) {
	String result;
	for (const GDScript *s = p_script; s && s->_owner; s = s->_owner) {
		result = result.is_empty() ? String(s->local_name) : String(s->local_name) + "/" + result;
	}
	return result;
}

void GDScriptNativeRuntime::_attach_to(GDScript *p_script, const String &p_class_path, uint32_t p_hash, const Vector<const GDNEntry *> &p_entries) {
	for (const GDNEntry *entry : p_entries) {
		if (entry->hash != p_hash || p_class_path != String::utf8(entry->class_path)) {
			continue;
		}
		HashMap<StringName, GDScriptFunction *>::Iterator it = p_script->member_functions.find(StringName(String::utf8(entry->name)));
		if (!it) {
			continue;
		}
		GDScriptFunction *f = it->value;
		bool fits = f->get_argument_count() == entry->argc && f->_default_arg_count == 0 && !f->is_vararg();
		for (int i = 0; fits && i < entry->argc; i++) {
			fits = f->argument_types[i].kind == GDScriptDataType::BUILTIN && (int)f->argument_types[i].builtin_type == entry->arg_types[i];
		}
		if (!fits || f->native_entry != nullptr || f->code.is_empty()) {
			continue;
		}
		// The native call is one more instruction after the code. The function starts there, the original code stays as it was.
		f->_native_start = f->code.size();
		f->code.push_back(GDScriptFunction::OPCODE_NATIVE);
		f->_code_ptr = f->code.ptrw();
		f->_code_size = f->code.size();
		f->native_entry = entry;
	}
}

void GDScriptNativeRuntime::ensure_loaded() {
	MutexLock lock(_mutex());
	if (searched) {
		return;
	}
	searched = true;
#ifdef TOOLS_ENABLED
	// The editor runs everything in the VM. Tests load a library themselves.
	return;
#else
	String extension;
	if (OS::get_singleton()->has_feature("windows")) {
		extension = "dll";
	} else if (OS::get_singleton()->has_feature("macos")) {
		extension = "dylib";
	} else {
		extension = "so";
	}
	const String path = OS::get_singleton()->get_executable_path().get_base_dir().path_join("gdscript_native." + extension);
	if (!FileAccess::exists(path)) {
		return;
	}
	void *handle = nullptr;
	if (OS::get_singleton()->open_dynamic_library(path, handle) != OK) {
		WARN_PRINT(vformat("GDScript: cannot load the native functions from \"%s\", they run in the VM.", path));
		return;
	}
	void *symbol = nullptr;
	if (OS::get_singleton()->get_dynamic_library_symbol_handle(handle, TABLE_SYMBOL, symbol) != OK) {
		return;
	}
	const GDNTable *t = ((const GDNTable *(*)())symbol)();
	if (!t || t->abi != ABI) {
		WARN_PRINT("GDScript: the library with native functions was made for another version of the engine, they run in the VM.");
		return;
	}
	library_handle = handle;
	_use_table(t);
	print_verbose(vformat("GDScript: %d native functions available.", t->count));
#endif
}

Error GDScriptNativeRuntime::load_library(const String &p_path) {
	MutexLock lock(_mutex());
	searched = true;
	void *handle = nullptr;
	Error err = OS::get_singleton()->open_dynamic_library(p_path, handle);
	if (err != OK) {
		return err;
	}
	void *symbol = nullptr;
	err = OS::get_singleton()->get_dynamic_library_symbol_handle(handle, TABLE_SYMBOL, symbol);
	if (err != OK) {
		return err;
	}
	const GDNTable *t = ((const GDNTable *(*)())symbol)();
	if (!t || t->abi != ABI) {
		return ERR_INVALID_DATA;
	}
	library_handle = handle;
	_use_table(t);
	return OK;
}

void GDScriptNativeRuntime::unload_for_tests() {
	MutexLock lock(_mutex());
	table = nullptr;
	by_script.clear();
	searched = false;
}

void GDScriptNativeRuntime::attach(GDScript *p_script, uint32_t p_hash) {
	ensure_loaded();
	if (!table || p_script->path.is_empty()) {
		return;
	}
	MutexLock lock(_mutex());
	HashMap<String, Vector<const GDNEntry *>>::ConstIterator it = by_script.find(p_script->path);
	if (!it) {
		return;
	}
	Vector<GDScript *> todo;
	todo.push_back(p_script);
	while (!todo.is_empty()) {
		GDScript *s = todo[todo.size() - 1];
		todo.resize(todo.size() - 1);
		_attach_to(s, _class_path_of(s), p_hash, it->value);
		for (KeyValue<StringName, Ref<GDScript>> &kv : s->subclasses) {
			if (kv.value.is_valid()) {
				todo.push_back(kv.value.ptr());
			}
		}
	}
}

void GDScriptNativeRuntime::set_continue_on_zero_division_for_tests(bool p_continue) {
	continue_on_zero_division = p_continue;
}

uint64_t GDScriptNativeRuntime::get_call_count() {
	return call_count.get();
}

bool GDScriptNativeRuntime::call(const void *p_entry, GDScriptInstance *p_instance, Variant *p_args, Variant &r_ret, Failure &r_failure) {
	call_count.increment();
	const GDNEntry *entry = static_cast<const GDNEntry *>(p_entry);
	GDNVal args[8];
	ERR_FAIL_COND_V(entry->argc > 8, false);
	for (int i = 0; i < entry->argc; i++) {
		Variant &v = p_args[i];
		ERR_FAIL_COND_V_MSG(v.get_type() != entry->arg_types[i], false, "Native function got an argument of the wrong type.");
		switch (v.get_type()) {
			case Variant::BOOL:
				args[i].i = bool(v) ? 1 : 0;
				break;
			case Variant::INT:
				args[i].i = int64_t(v);
				break;
			case Variant::FLOAT:
				args[i].f = double(v);
				break;
			case Variant::VECTOR2: {
				const Vector2 x = v;
				args[i].v2[0] = x.x;
				args[i].v2[1] = x.y;
			} break;
			case Variant::VECTOR3: {
				const Vector3 x = v;
				args[i].v3[0] = x.x;
				args[i].v3[1] = x.y;
				args[i].v3[2] = x.z;
			} break;
			case Variant::PACKED_VECTOR2_ARRAY: {
				PackedVector2Array *arr = VariantInternal::get_vector2_array(&v);
				// Only an array the function writes is detached (copied if it is shared); a read-only one is passed as it is.
				args[i].a.p = (entry->arg_writes >> i) & 1 ? (void *)arr->ptrw() : (void *)arr->ptr();
				args[i].a.n = arr->size();
			} break;
			case Variant::PACKED_VECTOR3_ARRAY: {
				PackedVector3Array *arr = VariantInternal::get_vector3_array(&v);
				// Only an array the function writes is detached (copied if it is shared); a read-only one is passed as it is.
				args[i].a.p = (entry->arg_writes >> i) & 1 ? (void *)arr->ptrw() : (void *)arr->ptr();
				args[i].a.n = arr->size();
			} break;
			case Variant::PACKED_FLOAT32_ARRAY: {
				PackedFloat32Array *arr = VariantInternal::get_float32_array(&v);
				// Only an array the function writes is detached (copied if it is shared); a read-only one is passed as it is.
				args[i].a.p = (entry->arg_writes >> i) & 1 ? (void *)arr->ptrw() : (void *)arr->ptr();
				args[i].a.n = arr->size();
			} break;
			case Variant::PACKED_INT32_ARRAY: {
				PackedInt32Array *arr = VariantInternal::get_int32_array(&v);
				// Only an array the function writes is detached (copied if it is shared); a read-only one is passed as it is.
				args[i].a.p = (entry->arg_writes >> i) & 1 ? (void *)arr->ptrw() : (void *)arr->ptr();
				args[i].a.n = arr->size();
			} break;
			default:
				ERR_FAIL_V_MSG(false, "Native function got an argument of an unsupported type.");
		}
	}

	void *members[32];
	GDNVal member_arrays[32];
	const int member_count = entry->member_count;
	ERR_FAIL_COND_V(member_count > 32, false);
	if (member_count > 0) {
		ERR_FAIL_NULL_V(p_instance, false);
	}
	for (int k = 0; k < member_count; k++) {
		const int index = entry->member_indices[k];
		ERR_FAIL_INDEX_V(index, (int)p_instance->members.size(), false);
		Variant *mv = &p_instance->members[index];
		ERR_FAIL_COND_V_MSG(mv->get_type() != entry->member_types[k], false, "Native function found a member with another type.");
		switch (mv->get_type()) {
			case Variant::BOOL:
				members[k] = VariantInternal::get_bool(mv);
				break;
			case Variant::INT:
				members[k] = VariantInternal::get_int(mv);
				break;
			case Variant::FLOAT:
				members[k] = VariantInternal::get_float(mv);
				break;
			case Variant::VECTOR2:
				members[k] = VariantInternal::get_vector2(mv);
				break;
			case Variant::VECTOR3:
				members[k] = VariantInternal::get_vector3(mv);
				break;
			case Variant::PACKED_VECTOR2_ARRAY: {
				PackedVector2Array *arr = VariantInternal::get_vector2_array(mv);
				member_arrays[k].a.p = arr->ptrw();
				member_arrays[k].a.n = arr->size();
				members[k] = &member_arrays[k];
			} break;
			case Variant::PACKED_VECTOR3_ARRAY: {
				PackedVector3Array *arr = VariantInternal::get_vector3_array(mv);
				member_arrays[k].a.p = arr->ptrw();
				member_arrays[k].a.n = arr->size();
				members[k] = &member_arrays[k];
			} break;
			case Variant::PACKED_FLOAT32_ARRAY: {
				PackedFloat32Array *arr = VariantInternal::get_float32_array(mv);
				member_arrays[k].a.p = arr->ptrw();
				member_arrays[k].a.n = arr->size();
				members[k] = &member_arrays[k];
			} break;
			case Variant::PACKED_INT32_ARRAY: {
				PackedInt32Array *arr = VariantInternal::get_int32_array(mv);
				member_arrays[k].a.p = arr->ptrw();
				member_arrays[k].a.n = arr->size();
				members[k] = &member_arrays[k];
			} break;
			default:
				ERR_FAIL_V_MSG(false, "Native function found a member of an unsupported type.");
		}
	}

	GDNVal ret;
	memset(&ret, 0, sizeof(ret));
	NativeCallArena arena;
	GDNErr err;
	err.cont = continue_on_zero_division ? 1 : 0;
	err.alloc = NativeCallArena::alloc;
	err.ctx = &arena;
	const int code = entry->fn(args, &ret, members, &err);
	// Same message as the VM gets from the array itself.
	for (int i = 0; i < err.neg_resize; i++) {
		PackedByteArray unused;
		unused.resize(-1);
	}
	// The VM of a release build prints these once and goes on with 0 (see `OperatorEvaluatorDivNZ`).
	if (err.pending & 1) {
		ERR_PRINT_ONCE("Division by zero error.");
	}
	if (err.pending & 2) {
		ERR_PRINT_ONCE("Modulo by zero error.");
	}
	if (code != 0) {
		r_failure.line = err.line;
		switch (err.code) {
			case 1:
				r_failure.message = "Division by zero error in operator '/'.";
				break;
			case 2:
				r_failure.message = "Modulo by zero error in operator '%'.";
				break;
			case 3:
			case 4:
				r_failure.message = vformat("Out of bounds %s index '%d' (on base: '%s')", err.code == 3 ? "get" : "set", err.a, Variant::get_type_name((Variant::Type)err.b));
				break;
			case 5:
				r_failure.message = vformat("Not enough memory to resize an array to %d elements.", err.a);
				break;
			default:
				r_failure.message = "Native function failed.";
				break;
		}
		return false;
	}
	switch (entry->ret_type) {
		case Variant::BOOL:
			r_ret = ret.i != 0;
			break;
		case Variant::INT:
			r_ret = ret.i;
			break;
		case Variant::FLOAT:
			r_ret = ret.f;
			break;
		case Variant::VECTOR2:
			r_ret = Vector2(ret.v2[0], ret.v2[1]);
			break;
		case Variant::VECTOR3:
			r_ret = Vector3(ret.v3[0], ret.v3[1], ret.v3[2]);
			break;
		case Variant::PACKED_FLOAT32_ARRAY:
			r_ret = _native_to_packed<float, PackedFloat32Array>(ret);
			break;
		case Variant::PACKED_INT32_ARRAY:
			r_ret = _native_to_packed<int32_t, PackedInt32Array>(ret);
			break;
		case Variant::PACKED_VECTOR2_ARRAY:
			r_ret = _native_to_packed<Vector2, PackedVector2Array>(ret);
			break;
		case Variant::PACKED_VECTOR3_ARRAY:
			r_ret = _native_to_packed<Vector3, PackedVector3Array>(ret);
			break;
		default:
			r_ret = Variant();
			break;
	}
	return true;
}
