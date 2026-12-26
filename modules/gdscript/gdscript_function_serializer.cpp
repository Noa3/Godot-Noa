/**************************************************************************/
/*  gdscript_function_serializer.cpp                                      */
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

#include "gdscript_function_serializer.h"

#include "gdscript.h"
#include "gdscript_cache.h"
#include "gdscript_function.h"
#include "gdscript_utility_functions.h"

#include "core/config/engine.h"
#include "core/io/marshalls.h"
#include "core/io/resource_loader.h"
#include "core/object/class_db.h"
#include "core/object/method_bind.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"

// Layout of one function (all integers little endian, strings UTF-8 with a 32 bit length in front):
//   header: magic, format version
//   function: see `_write_function()`

static constexpr uint32_t FUNCTION_MAGIC = 0x46534447; // "GDSF"

enum VariantTag : uint8_t {
	TAG_PLAIN, // Stored with `encode_variant()`, contains no objects.
	TAG_SCRIPT, // A GDScript, stored as path and the names of its inner classes.
	TAG_NATIVE_CLASS, // A `GDScriptNativeClass`, stored as the class name.
	TAG_RESOURCE, // A resource that was loaded from a file, stored as path.
	TAG_ARRAY, // Stored element by element, so typing and the read-only flag survive.
	TAG_DICTIONARY, // Same for dictionaries.
	TAG_SINGLETON, // An engine singleton (`Time`, `OS`, `Input`, ...), stored as its name.
};

#ifdef TOOLS_ENABLED

// Reverse lookup from the engine pointers a compiled function holds to something that can be saved.
// Built once, the first time a function is saved. Several descriptions can lead to the same pointer; any of them is fine.
namespace {

struct Descriptors {
	struct TypeName {
		uint8_t type = 0;
		StringName name;
	};
	struct TypeIndex {
		uint8_t type = 0;
		int index = 0;
	};
	struct Operator {
		uint8_t op = 0;
		uint8_t type_a = 0;
		uint8_t type_b = 0;
	};

	HashMap<Variant::ValidatedOperatorEvaluator, Operator> operators;
	HashMap<Variant::ValidatedSetter, TypeName> setters;
	HashMap<Variant::ValidatedGetter, TypeName> getters;
	HashMap<Variant::ValidatedKeyedSetter, uint8_t> keyed_setters;
	HashMap<Variant::ValidatedKeyedGetter, uint8_t> keyed_getters;
	HashMap<Variant::ValidatedIndexedSetter, uint8_t> indexed_setters;
	HashMap<Variant::ValidatedIndexedGetter, uint8_t> indexed_getters;
	HashMap<Variant::ValidatedBuiltInMethod, TypeName> builtin_methods;
	HashMap<Variant::ValidatedConstructor, TypeIndex> constructors;
	HashMap<Variant::ValidatedUtilityFunction, StringName> utilities;
	HashMap<GDScriptUtilityFunctions::FunctionPtr, StringName> gds_utilities;

	Descriptors() {
		for (int op = 0; op < Variant::OP_MAX; op++) {
			for (int a = 0; a < Variant::VARIANT_MAX; a++) {
				for (int b = 0; b < Variant::VARIANT_MAX; b++) {
					Variant::ValidatedOperatorEvaluator evaluator = Variant::get_validated_operator_evaluator((Variant::Operator)op, (Variant::Type)a, (Variant::Type)b);
					if (evaluator && !operators.has(evaluator)) {
						operators.insert(evaluator, { (uint8_t)op, (uint8_t)a, (uint8_t)b });
					}
				}
			}
		}
		for (int t = 0; t < Variant::VARIANT_MAX; t++) {
			const Variant::Type type = (Variant::Type)t;
			List<StringName> members;
			Variant::get_member_list(type, &members);
			for (const StringName &member : members) {
				Variant::ValidatedSetter setter = Variant::get_member_validated_setter(type, member);
				if (setter && !setters.has(setter)) {
					setters.insert(setter, { (uint8_t)t, member });
				}
				Variant::ValidatedGetter getter = Variant::get_member_validated_getter(type, member);
				if (getter && !getters.has(getter)) {
					getters.insert(getter, { (uint8_t)t, member });
				}
			}
			Variant::ValidatedKeyedSetter keyed_setter = Variant::get_member_validated_keyed_setter(type);
			if (keyed_setter && !keyed_setters.has(keyed_setter)) {
				keyed_setters.insert(keyed_setter, (uint8_t)t);
			}
			Variant::ValidatedKeyedGetter keyed_getter = Variant::get_member_validated_keyed_getter(type);
			if (keyed_getter && !keyed_getters.has(keyed_getter)) {
				keyed_getters.insert(keyed_getter, (uint8_t)t);
			}
			Variant::ValidatedIndexedSetter indexed_setter = Variant::get_member_validated_indexed_setter(type);
			if (indexed_setter && !indexed_setters.has(indexed_setter)) {
				indexed_setters.insert(indexed_setter, (uint8_t)t);
			}
			Variant::ValidatedIndexedGetter indexed_getter = Variant::get_member_validated_indexed_getter(type);
			if (indexed_getter && !indexed_getters.has(indexed_getter)) {
				indexed_getters.insert(indexed_getter, (uint8_t)t);
			}
			List<StringName> methods;
			Variant::get_builtin_method_list(type, &methods);
			for (const StringName &method : methods) {
				Variant::ValidatedBuiltInMethod builtin = Variant::get_validated_builtin_method(type, method);
				if (builtin && !builtin_methods.has(builtin)) {
					builtin_methods.insert(builtin, { (uint8_t)t, method });
				}
			}
			const int constructor_count = Variant::get_constructor_count(type);
			for (int c = 0; c < constructor_count; c++) {
				Variant::ValidatedConstructor constructor = Variant::get_validated_constructor(type, c);
				if (constructor && !constructors.has(constructor)) {
					constructors.insert(constructor, { (uint8_t)t, c });
				}
			}
		}
		List<StringName> utility_names;
		Variant::get_utility_function_list(&utility_names);
		for (const StringName &utility : utility_names) {
			Variant::ValidatedUtilityFunction function = Variant::get_validated_utility_function(utility);
			if (function && !utilities.has(function)) {
				utilities.insert(function, utility);
			}
		}
		List<StringName> gds_names;
		GDScriptUtilityFunctions::get_function_list(&gds_names);
		for (const StringName &gds : gds_names) {
			GDScriptUtilityFunctions::FunctionPtr function = GDScriptUtilityFunctions::get_function(gds);
			if (function && !gds_utilities.has(function)) {
				gds_utilities.insert(function, gds);
			}
		}
	}

	static const Descriptors &get() {
		static Descriptors descriptors;
		return descriptors;
	}
};

} // namespace

// Typed containers return a null object (not nil) when they have no script.
static bool _has_object(const Variant &p_variant) {
	return p_variant.get_type() != Variant::NIL && (p_variant.get_type() != Variant::OBJECT || p_variant.operator Object *() != nullptr);
}

static int _failure_line = 0;
int GDScriptFunctionSerializer::get_failure_line() {
	return _failure_line;
}

void GDScriptFunctionSerializer::reset_failure_line() {
	_failure_line = 0;
}

static bool _fail(int p_line) {
	if (_failure_line == 0) {
		_failure_line = p_line; // Keep the innermost place, it is the cause.
	}
	return false;
}

// True if the value is not a container and can be stored with `encode_variant()` without losing anything.
static bool _is_plain(const Variant &p_variant) {
	switch (p_variant.get_type()) {
		case Variant::OBJECT:
			return p_variant.operator Object *() == nullptr;
		case Variant::CALLABLE:
			return p_variant.operator Callable().is_null();
		case Variant::SIGNAL:
			return p_variant.operator Signal().is_null();
		case Variant::RID:
			return !p_variant.operator ::RID().is_valid();
		default:
			return true;
	}
}

bool GDScriptFunctionSerializer::_write_script(Writer &r_writer, const GDScript *p_script) {
	ERR_FAIL_NULL_V(p_script, false);
	Vector<StringName> chain;
	const GDScript *current = p_script;
	while (current->_owner != nullptr) {
		const GDScript *owner = current->_owner;
		StringName inner_name;
		for (const KeyValue<StringName, Ref<GDScript>> &E : owner->subclasses) {
			if (E.value.ptr() == current) {
				inner_name = E.key;
				break;
			}
		}
		if (inner_name == StringName()) {
			return _fail(__LINE__);
		}
		chain.push_back(inner_name);
		current = owner;
	}
	const String path = current->get_path();
	if (path.is_empty() || path.contains("::")) {
		return _fail(__LINE__); // Built-in script, it has no file to load it from.
	}
	if (path != r_writer.own_path) {
		r_writer.dependencies.insert(path);
	}
	r_writer.str(path);
	r_writer.u32(chain.size());
	for (int i = chain.size() - 1; i >= 0; i--) {
		r_writer.name(chain[i]);
	}
	return true;
}

bool GDScriptFunctionSerializer::_write_type(Writer &r_writer, const GDScriptDataType &p_type) {
	r_writer.u8((uint8_t)p_type.kind);
	r_writer.u8((uint8_t)p_type.builtin_type);
	r_writer.name(p_type.native_type);
	const Script *type_script = p_type.script_type_ref.is_valid() ? p_type.script_type_ref.ptr() : p_type.script_type;
	if (type_script != nullptr) {
		const GDScript *script = Object::cast_to<GDScript>(type_script);
		if (script == nullptr) {
			return _fail(__LINE__);
		}
		r_writer.u8(1);
		if (!_write_script(r_writer, script)) {
			return _fail(__LINE__);
		}
	} else {
		if (p_type.kind == GDScriptDataType::SCRIPT || p_type.kind == GDScriptDataType::GDSCRIPT) {
			return _fail(__LINE__);
		}
		r_writer.u8(0);
	}
	r_writer.u32(p_type.container_element_types.size());
	for (const GDScriptDataType &element : p_type.container_element_types) {
		if (!_write_type(r_writer, element)) {
			return _fail(__LINE__);
		}
	}
	return true;
}

bool GDScriptFunctionSerializer::_write_variant(Writer &r_writer, const Variant &p_variant) {
	if (p_variant.get_type() == Variant::OBJECT && p_variant.operator Object *() != nullptr) {
		Object *object = p_variant.operator Object *();
		if (const GDScript *script = Object::cast_to<GDScript>(object)) {
			r_writer.u8(TAG_SCRIPT);
			return _write_script(r_writer, script);
		}
		if (const GDScriptNativeClass *native_class = Object::cast_to<GDScriptNativeClass>(object)) {
			r_writer.u8(TAG_NATIVE_CLASS);
			r_writer.name(native_class->get_name());
			return true;
		}
		// Engine singletons are constants of the script. The game has the same singletons (the ones that only exist in the
		// editor and the ones that were registered while the game runs are left out), found again by name when loading.
		List<Engine::Singleton> singletons;
		Engine::get_singleton()->get_singletons(&singletons);
		for (const Engine::Singleton &singleton : singletons) {
			if (singleton.ptr == object) {
				if (singleton.editor_only || singleton.user_created) {
					return _fail(__LINE__);
				}
				r_writer.u8(TAG_SINGLETON);
				r_writer.name(singleton.name);
				return true;
			}
		}
		if (const Resource *resource = Object::cast_to<Resource>(object)) {
			const String path = resource->get_path();
			if (path.is_empty() || path.contains("::")) {
				return _fail(__LINE__); // Not a saved resource: it only exists inside this script.
			}
			r_writer.u8(TAG_RESOURCE);
			r_writer.str(path);
			return true;
		}
		return _fail(__LINE__);
	}
	if (p_variant.get_type() == Variant::ARRAY) {
		const Array array = p_variant;
		if (_has_object(array.get_typed_script())) {
			return _fail(__LINE__);
		}
		r_writer.u8(TAG_ARRAY);
		r_writer.u32(array.get_typed_builtin());
		r_writer.name(array.get_typed_class_name());
		r_writer.u8(array.is_read_only() ? 1 : 0);
		r_writer.u32(array.size());
		for (int i = 0; i < array.size(); i++) {
			if (!_write_variant(r_writer, array[i])) {
				return _fail(__LINE__);
			}
		}
		return true;
	}
	if (p_variant.get_type() == Variant::DICTIONARY) {
		const Dictionary dictionary = p_variant;
		if (_has_object(dictionary.get_typed_key_script()) || _has_object(dictionary.get_typed_value_script())) {
			return _fail(__LINE__);
		}
		r_writer.u8(TAG_DICTIONARY);
		r_writer.u32(dictionary.get_typed_key_builtin());
		r_writer.name(dictionary.get_typed_key_class_name());
		r_writer.u32(dictionary.get_typed_value_builtin());
		r_writer.name(dictionary.get_typed_value_class_name());
		r_writer.u8(dictionary.is_read_only() ? 1 : 0);
		const Array keys = dictionary.keys();
		r_writer.u32(keys.size());
		for (int i = 0; i < keys.size(); i++) {
			if (!_write_variant(r_writer, keys[i]) || !_write_variant(r_writer, dictionary[keys[i]])) {
				return _fail(__LINE__);
			}
		}
		return true;
	}
	if (!_is_plain(p_variant)) {
		return _fail(__LINE__);
	}
	int length = 0;
	if (encode_variant(p_variant, nullptr, length, false) != OK || length <= 0) {
		return _fail(__LINE__);
	}
	Vector<uint8_t> buffer;
	buffer.resize(length);
	if (encode_variant(p_variant, buffer.ptrw(), length, false) != OK) {
		return _fail(__LINE__);
	}
	r_writer.u8(TAG_PLAIN);
	r_writer.u32(length);
	r_writer.bytes(buffer.ptr(), length);
	return true;
}

#endif // TOOLS_ENABLED

#ifdef TOOLS_ENABLED

bool GDScriptFunctionSerializer::_write_property_info(Writer &r_writer, const PropertyInfo &p_info) {
	r_writer.u8((uint8_t)p_info.type);
	r_writer.name(p_info.name);
	r_writer.name(p_info.class_name);
	r_writer.i32((int32_t)p_info.hint);
	r_writer.str(p_info.hint_string);
	r_writer.u32(p_info.usage);
	return true;
}

// Same content as `MethodInfo::from_dict()` restores, in a compact form: the dictionary form repeats the key names for every
// argument and was more than half of the data of a function.
bool GDScriptFunctionSerializer::_write_method_info(Writer &r_writer, const MethodInfo &p_info) {
	r_writer.name(p_info.name);
	r_writer.u32(p_info.flags);
	_write_property_info(r_writer, p_info.return_val);
	r_writer.u32(p_info.arguments.size());
	for (const PropertyInfo &argument : p_info.arguments) {
		_write_property_info(r_writer, argument);
	}
	r_writer.u32(p_info.default_arguments.size());
	for (const Variant &default_argument : p_info.default_arguments) {
		if (!_write_variant(r_writer, default_argument)) {
			return _fail(__LINE__);
		}
	}
	return true;
}

bool GDScriptFunctionSerializer::_write_function(Writer &w, const GDScriptFunction *f) {
	const Descriptors &d = Descriptors::get();

	w.name(f->name);
	w.name(f->source);
	w.u8(f->_static ? 1 : 0);
	w.u32(f->argument_types.size());
	for (const GDScriptDataType &type : f->argument_types) {
		if (!_write_type(w, type)) {
			return _fail(__LINE__);
		}
	}
	if (!_write_type(w, f->return_type)) {
		return _fail(__LINE__);
	}
	if (!_write_method_info(w, f->method_info) || !_write_variant(w, f->rpc_config)) {
		return _fail(__LINE__);
	}
	w.i32(f->_initial_line);
	w.i32(f->_argument_count);
	w.i32(f->_vararg_index);
	w.i32(f->_stack_size);
	w.i32(f->_instruction_args_size);

	w.u32(f->temporary_slots.size());
	for (const Pair<int, Variant::Type> &slot : f->temporary_slots) {
		w.i32(slot.first);
		w.u8((uint8_t)slot.second);
	}
	LocalVector<int> global_positions;
	LocalVector<int> named_global_positions;
	if (!_verify(f, f->get_script(), true, &global_positions, &named_global_positions)) {
		return _fail(__LINE__);
	}
	Vector<int> code = f->code;
	// The editor sees autoloads as "named globals", which a game does not have: the game compiles the same access as
	// `STORE_GLOBAL` with an index into the global array. Both have the same size, so the instruction is changed here and the
	// index is found by name when the data is loaded.
	Vector<Pair<int, StringName>> global_fixups;
	for (const int position : named_global_positions) {
		global_fixups.push_back(Pair<int, StringName>(position + 2, f->global_names[f->code[position + 2]]));
		code.write[position] = GDScriptFunction::OPCODE_STORE_GLOBAL;
	}
	// Indexes into the global array depend on the process (autoloads, singletons), so they are stored as names.
	Vector<StringName> global_names_by_index;
	if (!global_positions.is_empty()) {
		global_names_by_index.resize(GDScriptLanguage::get_singleton()->get_global_array_size());
		for (const KeyValue<StringName, int> &E : GDScriptLanguage::get_singleton()->get_global_map()) {
			if (E.value >= 0 && E.value < global_names_by_index.size()) {
				global_names_by_index.write[E.value] = E.key;
			}
		}
	}
	for (const int position : global_positions) {
		const StringName &global_name = global_names_by_index[f->code[position]];
		if (global_name == StringName()) {
			return _fail(__LINE__);
		}
		global_fixups.push_back(Pair<int, StringName>(position, global_name));
	}
	for (const Pair<int, StringName> &fixup : global_fixups) {
		code.write[fixup.first] = 0;
	}
	w.u32(code.size());
	for (const int value : code) {
		w.i32(value);
	}
	w.u32(global_fixups.size());
	for (const Pair<int, StringName> &fixup : global_fixups) {
		w.u32(fixup.first);
		w.name(fixup.second);
	}
	w.u32(f->default_arguments.size());
	for (const int value : f->default_arguments) {
		w.i32(value);
	}
	w.u32(f->constants.size());
	for (const Variant &constant : f->constants) {
		if (!_write_variant(w, constant)) {
			return _fail(__LINE__);
		}
	}
	w.u32(f->constant_map.size());
	for (const KeyValue<StringName, Variant> &E : f->constant_map) {
		w.name(E.key);
		if (!_write_variant(w, E.value)) {
			return _fail(__LINE__);
		}
	}
	w.u32(f->global_names.size());
	for (const StringName &global_name : f->global_names) {
		w.name(global_name);
	}

	// Pointer tables. Names are only for error messages in debug builds, they are kept so those stay identical.
	auto write_names = [&w](const Vector<String> &p_names) {
		w.u32(p_names.size());
		for (const String &n : p_names) {
			w.str(n);
		}
	};
#ifdef DEBUG_ENABLED
#define NAMES(m_name) f->m_name
#else
#define NAMES(m_name) Vector<String>()
#endif

	w.u32(f->operator_funcs.size());
	for (const Variant::ValidatedOperatorEvaluator evaluator : f->operator_funcs) {
		const Descriptors::Operator *desc = d.operators.getptr(evaluator);
		if (!desc) {
			return _fail(__LINE__);
		}
		w.u8(desc->op);
		w.u8(desc->type_a);
		w.u8(desc->type_b);
	}
	write_names(NAMES(operator_names));

	w.u32(f->setters.size());
	for (const Variant::ValidatedSetter setter : f->setters) {
		const Descriptors::TypeName *desc = d.setters.getptr(setter);
		if (!desc) {
			return _fail(__LINE__);
		}
		w.u8(desc->type);
		w.name(desc->name);
	}
	write_names(NAMES(setter_names));

	w.u32(f->getters.size());
	for (const Variant::ValidatedGetter getter : f->getters) {
		const Descriptors::TypeName *desc = d.getters.getptr(getter);
		if (!desc) {
			return _fail(__LINE__);
		}
		w.u8(desc->type);
		w.name(desc->name);
	}
	write_names(NAMES(getter_names));

	w.u32(f->keyed_setters.size());
	for (const Variant::ValidatedKeyedSetter setter : f->keyed_setters) {
		const uint8_t *type = d.keyed_setters.getptr(setter);
		if (!type) {
			return _fail(__LINE__);
		}
		w.u8(*type);
	}
	w.u32(f->keyed_getters.size());
	for (const Variant::ValidatedKeyedGetter getter : f->keyed_getters) {
		const uint8_t *type = d.keyed_getters.getptr(getter);
		if (!type) {
			return _fail(__LINE__);
		}
		w.u8(*type);
	}
	w.u32(f->indexed_setters.size());
	for (const Variant::ValidatedIndexedSetter setter : f->indexed_setters) {
		const uint8_t *type = d.indexed_setters.getptr(setter);
		if (!type) {
			return _fail(__LINE__);
		}
		w.u8(*type);
	}
	w.u32(f->indexed_getters.size());
	for (const Variant::ValidatedIndexedGetter getter : f->indexed_getters) {
		const uint8_t *type = d.indexed_getters.getptr(getter);
		if (!type) {
			return _fail(__LINE__);
		}
		w.u8(*type);
	}

	w.u32(f->builtin_methods.size());
	for (const Variant::ValidatedBuiltInMethod method : f->builtin_methods) {
		const Descriptors::TypeName *desc = d.builtin_methods.getptr(method);
		if (!desc) {
			return _fail(__LINE__);
		}
		w.u8(desc->type);
		w.name(desc->name);
	}
	write_names(NAMES(builtin_methods_names));

	w.u32(f->constructors.size());
	for (const Variant::ValidatedConstructor constructor : f->constructors) {
		const Descriptors::TypeIndex *desc = d.constructors.getptr(constructor);
		if (!desc) {
			return _fail(__LINE__);
		}
		w.u8(desc->type);
		w.i32(desc->index);
	}
	write_names(NAMES(constructors_names));

	w.u32(f->utilities.size());
	for (const Variant::ValidatedUtilityFunction utility : f->utilities) {
		const StringName *name = d.utilities.getptr(utility);
		if (!name) {
			return _fail(__LINE__);
		}
		w.name(*name);
	}
	write_names(NAMES(utilities_names));

	w.u32(f->gds_utilities.size());
	for (const GDScriptUtilityFunctions::FunctionPtr utility : f->gds_utilities) {
		const StringName *name = d.gds_utilities.getptr(utility);
		if (!name) {
			return _fail(__LINE__);
		}
		w.name(*name);
	}
	write_names(NAMES(gds_utilities_names));
#undef NAMES

	w.u32(f->methods.size());
	for (const MethodBind *method : f->methods) {
		if (method == nullptr || ClassDB::get_method(method->get_instance_class(), method->get_name()) != method) {
			return _fail(__LINE__);
		}
		w.name(method->get_instance_class());
		w.name(method->get_name());
	}

	w.u32(f->container_types.size());
	for (const ContainerType &type : f->container_types) {
		w.u8((uint8_t)type.variant_type);
		w.name(type.class_name);
		if (type.script.is_valid()) {
			const GDScript *script = Object::cast_to<GDScript>(type.script.ptr());
			if (script == nullptr) {
				return _fail(__LINE__);
			}
			w.u8(1);
			if (!_write_script(w, script)) {
				return _fail(__LINE__);
			}
		} else {
			w.u8(0);
		}
	}

	w.u32(f->lambdas.size());
	for (const GDScriptFunction *lambda : f->lambdas) {
		if (lambda == nullptr) {
			return _fail(__LINE__);
		}
		const GDScript::LambdaInfo *info = f->_script->lambda_info.getptr(const_cast<GDScriptFunction *>(lambda));
		w.i32(info ? info->capture_count : 0);
		w.u8(info && info->use_self ? 1 : 0);
		if (!_write_function(w, lambda)) {
			return _fail(__LINE__);
		}
	}
	return true;
}

Error GDScriptFunctionSerializer::serialize(const GDScriptFunction *p_function, Vector<uint8_t> &r_data) {
	ERR_FAIL_NULL_V(p_function, ERR_INVALID_PARAMETER);
	Writer writer;
	writer.u32(FUNCTION_MAGIC);
	writer.u32(FORMAT_VERSION);
	if (!_write_function(writer, p_function)) {
		return ERR_UNAVAILABLE;
	}
	r_data = writer.data;
	return OK;
}

#endif // TOOLS_ENABLED

Ref<GDScript> GDScriptFunctionSerializer::_read_script(Reader &r, GDScript *p_context) {
	const String path = r.str();
	const uint32_t depth = r.count();
	if (r.failed) {
		return Ref<GDScript>();
	}
	GDScript *context_root = p_context->get_root_script();
	Ref<GDScript> script;
	if (context_root->get_path() == path) {
		script = Ref<GDScript>(context_root);
	} else {
		Error err = OK;
		script = GDScriptCache::get_shallow_script(path, err, context_root->get_path());
		if (script.is_null()) {
			r.failed = true;
			return Ref<GDScript>();
		}
	}
	for (uint32_t i = 0; i < depth; i++) {
		const StringName inner_name = r.name();
		if (r.failed) {
			return Ref<GDScript>();
		}
		const Ref<GDScript> *inner = script->subclasses.getptr(inner_name);
		if (inner == nullptr) {
			r.failed = true;
			return Ref<GDScript>();
		}
		script = *inner;
	}
	return script;
}

bool GDScriptFunctionSerializer::_read_type(Reader &r, GDScript *p_context, GDScriptDataType &r_type) {
	const uint8_t kind = r.u8();
	const uint8_t builtin = r.u8();
	r_type.native_type = r.name();
	const uint8_t has_script = r.u8();
	if (r.failed || kind > GDScriptDataType::GDSCRIPT || builtin >= Variant::VARIANT_MAX || has_script > 1) {
		return false;
	}
	r_type.kind = (GDScriptDataType::Kind)kind;
	r_type.builtin_type = (Variant::Type)builtin;
	if (has_script) {
		Ref<GDScript> script = _read_script(r, p_context);
		if (script.is_null()) {
			return false;
		}
		// Like the compiler, only hold a strong reference to scripts of other files. A script that holds itself would never be freed.
		if (script->get_root_script() != p_context->get_root_script()) {
			r_type.script_type_ref = script;
		}
		r_type.script_type = script.ptr();
	} else if (r_type.kind == GDScriptDataType::SCRIPT || r_type.kind == GDScriptDataType::GDSCRIPT) {
		return false;
	}
	const uint32_t elements = r.count();
	for (uint32_t i = 0; i < elements; i++) {
		GDScriptDataType element;
		if (!_read_type(r, p_context, element)) {
			return false;
		}
		r_type.container_element_types.push_back(element);
	}
	return !r.failed;
}

bool GDScriptFunctionSerializer::_read_property_info(Reader &r, PropertyInfo &r_info) {
	const uint8_t type = r.u8();
	r_info.name = r.str();
	r_info.class_name = r.name();
	const int32_t hint = r.i32();
	r_info.hint_string = r.str();
	r_info.usage = r.u32();
	if (r.failed || type >= Variant::VARIANT_MAX || hint < 0 || hint >= PROPERTY_HINT_MAX) {
		r.failed = true;
		return false;
	}
	r_info.type = (Variant::Type)type;
	r_info.hint = (PropertyHint)hint;
	return true;
}

bool GDScriptFunctionSerializer::_read_method_info(Reader &r, GDScript *p_context, MethodInfo &r_info) {
	r_info.name = r.str();
	r_info.flags = r.u32();
	if (!_read_property_info(r, r_info.return_val)) {
		return false;
	}
	const uint32_t argument_count = r.count();
	for (uint32_t i = 0; i < argument_count && !r.failed; i++) {
		PropertyInfo argument;
		if (!_read_property_info(r, argument)) {
			return false;
		}
		r_info.arguments.push_back(argument);
	}
	const uint32_t default_count = r.count();
	for (uint32_t i = 0; i < default_count && !r.failed; i++) {
		Variant value;
		if (!_read_variant(r, p_context, value)) {
			return false;
		}
		r_info.default_arguments.push_back(value);
	}
	return !r.failed;
}

bool GDScriptFunctionSerializer::_read_variant(Reader &r, GDScript *p_context, Variant &r_variant) {
	const uint8_t tag = r.u8();
	if (r.failed) {
		return false;
	}
	switch (tag) {
		case TAG_PLAIN: {
			const uint32_t length = r.count();
			if (r.failed) {
				return false;
			}
			int used = 0;
			if (decode_variant(r_variant, r.data + r.pos, (int)length, &used, false) != OK || used != (int)length) {
				return false;
			}
			r.pos += length;
			return true;
		}
		case TAG_SCRIPT: {
			Ref<GDScript> script = _read_script(r, p_context);
			if (script.is_null()) {
				return false;
			}
			r_variant = script;
			return true;
		}
		case TAG_NATIVE_CLASS: {
			const StringName class_name = r.name();
			if (r.failed || !ClassDB::class_exists(class_name)) {
				return false;
			}
			Ref<GDScriptNativeClass> native_class = memnew(GDScriptNativeClass(class_name));
			r_variant = native_class;
			return true;
		}
		case TAG_ARRAY: {
			const uint32_t builtin = r.u32();
			const StringName class_name = r.name();
			const bool read_only = r.u8() != 0;
			const uint32_t size = r.count();
			if (r.failed || builtin >= Variant::VARIANT_MAX) {
				return false;
			}
			Array array;
			if (builtin != Variant::NIL) {
				array = Array(array, builtin, class_name, Variant());
			}
			for (uint32_t i = 0; i < size; i++) {
				Variant element;
				if (!_read_variant(r, p_context, element)) {
					return false;
				}
				array.push_back(element);
			}
			if (read_only) {
				array.make_read_only();
			}
			r_variant = array;
			return true;
		}
		case TAG_DICTIONARY: {
			const uint32_t key_builtin = r.u32();
			const StringName key_class_name = r.name();
			const uint32_t value_builtin = r.u32();
			const StringName value_class_name = r.name();
			const bool read_only = r.u8() != 0;
			const uint32_t size = r.count();
			if (r.failed || key_builtin >= Variant::VARIANT_MAX || value_builtin >= Variant::VARIANT_MAX) {
				return false;
			}
			Dictionary dictionary;
			if (key_builtin != Variant::NIL || value_builtin != Variant::NIL) {
				dictionary = Dictionary(dictionary, key_builtin, key_class_name, Variant(), value_builtin, value_class_name, Variant());
			}
			for (uint32_t i = 0; i < size; i++) {
				Variant key;
				Variant value;
				if (!_read_variant(r, p_context, key) || !_read_variant(r, p_context, value)) {
					return false;
				}
				dictionary[key] = value;
			}
			if (read_only) {
				dictionary.make_read_only();
			}
			r_variant = dictionary;
			return true;
		}
		case TAG_SINGLETON: {
			const StringName name = r.name();
			if (r.failed || !Engine::get_singleton()->has_singleton(name) || Engine::get_singleton()->is_singleton_editor_only(name) || Engine::get_singleton()->is_singleton_user_created(name)) {
				return false;
			}
			r_variant = Engine::get_singleton()->get_singleton_object(name);
			return true;
		}
		case TAG_RESOURCE: {
			const String path = r.str();
			if (r.failed) {
				return false;
			}
			Ref<Resource> resource = ResourceLoader::load(path);
			if (resource.is_null()) {
				return false;
			}
			r_variant = resource;
			return true;
		}
		default:
			return false;
	}
}

// The VM runs the bytecode without checking it in release builds. Data from a file must not be able to make it read or
// write outside of its stack, constants, members or tables, or jump into the middle of an instruction.
// This is a whitelist: every opcode is described by a layout string, and a function that uses an opcode without a layout
// is rejected (and so never cached). One letter per word after the opcode:
//   a address (stack, constant or member, inside its limit)    i any integer
//   t Variant type    o Variant operator    j jump target (start of an instruction)
//   c word that must be zero (runtime cache)    p cache for a function pointer (several words that must be zero)
//   g index of a global    O S G K k X x B C U D M L T N index into the table of operator evaluators, setters, getters,
//   keyed setters, keyed getters, indexed setters, indexed getters, built-in methods, constructors, utility functions,
//   GDScript utility functions, method binds, lambdas, container types, global names
// Instructions that list their arguments start with "*n": the word after the opcode is the number of arguments, followed
// by that many addresses, then the letters. `A` is the argument count (it must equal the number of arguments minus n) and
// `Y` is the number of key-value pairs (the number of arguments is twice that, plus n).
// What this cannot check: that the types of the values match what a "validated" instruction expects. It protects against
// damaged files and against structure that would crash the VM, not against someone who writes valid but malicious bytecode.
// Such a person could just as well change the script itself, so precompiled files are part of the exported data (PCK) and
// are protected exactly like it, for example by its encryption.
static const char *_opcode_layout(int p_opcode) {
	switch (p_opcode) {
		case GDScriptFunction::OPCODE_OPERATOR:
			return "aaaocc"
				   "p";
		case GDScriptFunction::OPCODE_OPERATOR_VALIDATED:
			return "aaaO";
		case GDScriptFunction::OPCODE_TYPE_TEST_BUILTIN:
			return "aat";
		case GDScriptFunction::OPCODE_TYPE_TEST_ARRAY:
			return "aaT";
		case GDScriptFunction::OPCODE_TYPE_TEST_DICTIONARY:
			return "aaTT";
		case GDScriptFunction::OPCODE_TYPE_TEST_NATIVE:
			return "aaN";
		case GDScriptFunction::OPCODE_TYPE_TEST_SCRIPT:
			return "aaa";
		case GDScriptFunction::OPCODE_SET_KEYED:
		case GDScriptFunction::OPCODE_GET_KEYED:
			return "aaa";
		case GDScriptFunction::OPCODE_SET_KEYED_VALIDATED:
			return "aaaK";
		case GDScriptFunction::OPCODE_GET_KEYED_VALIDATED:
			return "aaak";
		case GDScriptFunction::OPCODE_SET_INDEXED_VALIDATED:
			return "aaaX";
		case GDScriptFunction::OPCODE_GET_INDEXED_VALIDATED:
			return "aaax";
		case GDScriptFunction::OPCODE_SET_NAMED:
		case GDScriptFunction::OPCODE_GET_NAMED:
			return "aaN";
		case GDScriptFunction::OPCODE_SET_NAMED_VALIDATED:
			return "aa"
				   "S";
		case GDScriptFunction::OPCODE_GET_NAMED_VALIDATED:
			return "aaG";
		case GDScriptFunction::OPCODE_SET_MEMBER:
		case GDScriptFunction::OPCODE_GET_MEMBER:
			return "aN";
		case GDScriptFunction::OPCODE_SET_STATIC_VARIABLE:
		case GDScriptFunction::OPCODE_GET_STATIC_VARIABLE:
			return "aai"; // The VM checks the static variable index itself.
		case GDScriptFunction::OPCODE_ASSIGN:
			return "aa";
		case GDScriptFunction::OPCODE_ASSIGN_NULL:
		case GDScriptFunction::OPCODE_ASSIGN_TRUE:
		case GDScriptFunction::OPCODE_ASSIGN_FALSE:
			return "a";
		case GDScriptFunction::OPCODE_ASSIGN_TYPED_BUILTIN:
		case GDScriptFunction::OPCODE_CAST_TO_BUILTIN:
			return "aat";
		case GDScriptFunction::OPCODE_ASSIGN_TYPED_ARRAY:
			return "aaT";
		case GDScriptFunction::OPCODE_ASSIGN_TYPED_DICTIONARY:
			return "aaTT";
		case GDScriptFunction::OPCODE_ASSIGN_TYPED_NATIVE:
		case GDScriptFunction::OPCODE_CAST_TO_NATIVE:
			return "aaN";
		case GDScriptFunction::OPCODE_ASSIGN_TYPED_SCRIPT:
		case GDScriptFunction::OPCODE_CAST_TO_SCRIPT:
			return "aaa";
		case GDScriptFunction::OPCODE_CONSTRUCT:
			return "*1At";
		case GDScriptFunction::OPCODE_CONSTRUCT_VALIDATED:
			return "*1AC";
		case GDScriptFunction::OPCODE_CONSTRUCT_ARRAY:
			return "*1A";
		case GDScriptFunction::OPCODE_CONSTRUCT_TYPED_ARRAY:
			return "*1AT";
		case GDScriptFunction::OPCODE_CONSTRUCT_DICTIONARY:
			return "*1Y";
		case GDScriptFunction::OPCODE_CONSTRUCT_TYPED_DICTIONARY:
			return "*1YTT";
		case GDScriptFunction::OPCODE_CALL:
		case GDScriptFunction::OPCODE_CALL_RETURN:
		case GDScriptFunction::OPCODE_CALL_ASYNC:
			return "*2AN";
		case GDScriptFunction::OPCODE_CALL_METHOD_BIND:
		case GDScriptFunction::OPCODE_CALL_METHOD_BIND_RET:
		case GDScriptFunction::OPCODE_CALL_METHOD_BIND_VALIDATED_RETURN:
		case GDScriptFunction::OPCODE_CALL_METHOD_BIND_VALIDATED_NO_RETURN:
			return "*2AM";
		case GDScriptFunction::OPCODE_CALL_BUILTIN_STATIC:
			return "*1tNA";
		case GDScriptFunction::OPCODE_CALL_NATIVE_STATIC:
			return "*1MA";
		case GDScriptFunction::OPCODE_CALL_NATIVE_STATIC_VALIDATED_RETURN:
		case GDScriptFunction::OPCODE_CALL_NATIVE_STATIC_VALIDATED_NO_RETURN:
			return "*1AM";
		case GDScriptFunction::OPCODE_CALL_BUILTIN_TYPE_VALIDATED:
			return "*2AB";
		case GDScriptFunction::OPCODE_CALL_UTILITY:
		case GDScriptFunction::OPCODE_CALL_SELF_BASE:
			return "*1AN";
		case GDScriptFunction::OPCODE_CALL_UTILITY_VALIDATED:
			return "*1AU";
		case GDScriptFunction::OPCODE_CALL_GDSCRIPT_UTILITY:
			return "*1AD";
		case GDScriptFunction::OPCODE_CREATE_LAMBDA:
		case GDScriptFunction::OPCODE_CREATE_SELF_LAMBDA:
			return "*1AL";
		case GDScriptFunction::OPCODE_AWAIT:
		case GDScriptFunction::OPCODE_AWAIT_RESUME:
			return "a"; // `AWAIT` must be followed by `AWAIT_RESUME`, checked separately.
		case GDScriptFunction::OPCODE_JUMP:
			return "j";
		case GDScriptFunction::OPCODE_JUMP_IF:
		case GDScriptFunction::OPCODE_JUMP_IF_NOT:
		case GDScriptFunction::OPCODE_JUMP_IF_SHARED:
			return "aj";
		case GDScriptFunction::OPCODE_JUMP_TO_DEF_ARGUMENT:
			return "";
		case GDScriptFunction::OPCODE_RETURN:
			return "a";
		case GDScriptFunction::OPCODE_RETURN_TYPED_BUILTIN:
			return "at";
		case GDScriptFunction::OPCODE_RETURN_TYPED_ARRAY:
			return "aT";
		case GDScriptFunction::OPCODE_RETURN_TYPED_DICTIONARY:
			return "aTT";
		case GDScriptFunction::OPCODE_RETURN_TYPED_NATIVE:
			return "aN";
		case GDScriptFunction::OPCODE_RETURN_TYPED_SCRIPT:
			return "aa";
		case GDScriptFunction::OPCODE_ITERATE_BEGIN_RANGE:
			return "aaaaaj";
		case GDScriptFunction::OPCODE_ITERATE_RANGE:
			return "aaaaj";
		case GDScriptFunction::OPCODE_STORE_GLOBAL:
			return "ag";
		case GDScriptFunction::OPCODE_STORE_NAMED_GLOBAL:
			return "aN";
		case GDScriptFunction::OPCODE_ASSERT:
			return "aa";
		case GDScriptFunction::OPCODE_BREAKPOINT:
		case GDScriptFunction::OPCODE_END:
			return "";
		case GDScriptFunction::OPCODE_LINE:
			return "i";
		default:
			break;
	}
	if ((p_opcode >= GDScriptFunction::OPCODE_ITERATE_BEGIN && p_opcode <= GDScriptFunction::OPCODE_ITERATE_BEGIN_OBJECT) ||
			(p_opcode >= GDScriptFunction::OPCODE_ITERATE && p_opcode <= GDScriptFunction::OPCODE_ITERATE_OBJECT)) {
		return "aaaj";
	}
	if (p_opcode >= GDScriptFunction::OPCODE_TYPE_ADJUST_BOOL && p_opcode <= GDScriptFunction::OPCODE_TYPE_ADJUST_PACKED_VECTOR4_ARRAY) {
		return "a";
	}
	return nullptr;
}

bool GDScriptFunctionSerializer::_verify(const GDScriptFunction *f, const GDScript *p_script, bool p_allow_members, LocalVector<int> *r_global_positions, LocalVector<int> *r_named_global_positions) {
	constexpr int MAX_STACK = 1 << 20;
	constexpr int MAX_INSTRUCTION_ARGS = 1 << 16;
	constexpr int POINTER_WORDS = sizeof(Variant::ValidatedOperatorEvaluator) / sizeof(int);
	const int code_size = f->code.size();
	const int *code = f->code.ptr();

	if (code_size < 1 || f->_stack_size < GDScriptFunction::FIXED_ADDRESSES_MAX || f->_stack_size > MAX_STACK || f->_instruction_args_size < 0 || f->_instruction_args_size > MAX_INSTRUCTION_ARGS) {
		return false;
	}
	if (f->_argument_count < 0 || f->argument_types.size() != f->_argument_count || f->_default_arg_count < 0 || f->_default_arg_count > f->_argument_count) {
		return false;
	}
	if (f->_vararg_index != -1 && (f->_vararg_index < GDScriptFunction::FIXED_ADDRESSES_MAX || f->_vararg_index >= f->_stack_size)) {
		return false;
	}
	for (const Pair<int, Variant::Type> &slot : f->temporary_slots) {
		if (slot.first < GDScriptFunction::FIXED_ADDRESSES_MAX || slot.first >= f->_stack_size) {
			return false;
		}
	}
	// Default argument values are entered through a table of jump targets, one more entry than there are defaults.
	if (!f->default_arguments.is_empty() && f->default_arguments.size() != f->_default_arg_count + 1) {
		return false;
	}

	const int member_limit = p_allow_members ? p_script->member_indices.size() : 0;
	auto valid_address = [&](int p_address) {
		if (p_address < 0) {
			return false;
		}
		const int type = (p_address & GDScriptFunction::ADDR_TYPE_MASK) >> GDScriptFunction::ADDR_BITS;
		const int index = p_address & GDScriptFunction::ADDR_MASK;
		switch (type) {
			case GDScriptFunction::ADDR_TYPE_STACK:
				return index < f->_stack_size;
			case GDScriptFunction::ADDR_TYPE_CONSTANT:
				return index < f->constants.size();
			case GDScriptFunction::ADDR_TYPE_MEMBER:
				return index < member_limit;
			default:
				return false;
		}
	};
	auto table_size = [&](char p_letter) -> int {
		switch (p_letter) {
			case 'O':
				return f->operator_funcs.size();
			case 'S':
				return f->setters.size();
			case 'G':
				return f->getters.size();
			case 'K':
				return f->keyed_setters.size();
			case 'k':
				return f->keyed_getters.size();
			case 'X':
				return f->indexed_setters.size();
			case 'x':
				return f->indexed_getters.size();
			case 'B':
				return f->builtin_methods.size();
			case 'C':
				return f->constructors.size();
			case 'U':
				return f->utilities.size();
			case 'D':
				return f->gds_utilities.size();
			case 'M':
				return f->methods.size();
			case 'L':
				return f->lambdas.size();
			case 'T':
				return f->container_types.size();
			case 'N':
				return f->global_names.size();
			case 'g':
				return GDScriptLanguage::get_singleton()->get_global_array_size();
			default:
				return -1;
		}
	};

	// Pass 1: walk the instructions, check every word and remember where each instruction starts.
	LocalVector<bool> starts;
	starts.resize(code_size);
	for (int i = 0; i < code_size; i++) {
		starts[i] = false;
	}
	LocalVector<int> jumps;
	int ip = 0;
	bool ended = false;
	while (ip < code_size) {
		starts[ip] = true;
		const int opcode = code[ip];
		const char *layout = opcode >= 0 && opcode <= GDScriptFunction::OPCODE_END ? _opcode_layout(opcode) : nullptr;
		if (layout == nullptr) {
			return false;
		}
		if (opcode == GDScriptFunction::OPCODE_STORE_NAMED_GLOBAL && r_named_global_positions != nullptr) {
			r_named_global_positions->push_back(ip);
		}
		int pos = ip + 1;
		int variable_extra = -1;
		int argument_count = 0;
		if (layout[0] == '*') {
			variable_extra = layout[1] - '0';
			layout += 2;
			if (pos >= code_size) {
				return false;
			}
			argument_count = code[pos++];
			if (argument_count < variable_extra || argument_count > f->_instruction_args_size || pos + argument_count > code_size) {
				return false;
			}
			for (int i = 0; i < argument_count; i++) {
				if (!valid_address(code[pos++])) {
					return false;
				}
			}
		}
		for (const char *letter = layout; *letter; letter++) {
			const int words = *letter == 'p' ? POINTER_WORDS : 1;
			if (pos + words > code_size) {
				return false;
			}
			const int value = code[pos];
			switch (*letter) {
				case 'a':
					if (!valid_address(value)) {
						return false;
					}
					break;
				case 'i':
					break;
				case 't':
					if (value < 0 || value >= Variant::VARIANT_MAX) {
						return false;
					}
					break;
				case 'o':
					if (value < 0 || value >= Variant::OP_MAX) {
						return false;
					}
					break;
				case 'j':
					jumps.push_back(value);
					break;
				case 'c':
					if (value != 0) {
						return false;
					}
					break;
				case 'p':
					for (int w = 0; w < words; w++) {
						if (code[pos + w] != 0) {
							return false;
						}
					}
					break;
				case 'A':
					if (value < 0 || argument_count != value + variable_extra) {
						return false;
					}
					break;
				case 'g':
					if (value < 0 || value >= GDScriptLanguage::get_singleton()->get_global_array_size()) {
						return false;
					}
					if (r_global_positions != nullptr) {
						r_global_positions->push_back(pos);
					}
					break;
				case 'Y':
					if (value < 0 || value > MAX_INSTRUCTION_ARGS || argument_count != value * 2 + variable_extra) {
						return false;
					}
					break;
				default: {
					const int size = table_size(*letter);
					if (size < 0 || value < 0 || value >= size) {
						return false;
					}
				} break;
			}
			pos += words;
		}
		if (opcode == GDScriptFunction::OPCODE_AWAIT && (pos >= code_size || code[pos] != GDScriptFunction::OPCODE_AWAIT_RESUME)) {
			return false;
		}
		ended = opcode == GDScriptFunction::OPCODE_END;
		ip = pos;
	}
	// The last instruction ends the function, so running on cannot leave the code.
	if (!ended) {
		return false;
	}
	// Pass 2: all jumps land on the start of an instruction.
	for (const int target : jumps) {
		if (target < 0 || target >= code_size || !starts[target]) {
			return false;
		}
	}
	for (const int target : f->default_arguments) {
		if (target < 0 || target >= code_size || !starts[target]) {
			return false;
		}
	}
	return true;
}

GDScriptFunction *GDScriptFunctionSerializer::_read_function(Reader &r, GDScript *p_script, bool p_allow_members) {
	GDScriptFunction *f = memnew(GDScriptFunction);
	f->_script = p_script;

	// The destructor of a function removes the function with the same name from its script. A half-read function must not
	// take a real one with it, so it is renamed before it is thrown away.
	auto neutralize = [p_script](auto &&self, GDScriptFunction *p_function) -> void {
		for (GDScriptFunction *lambda : p_function->lambdas) {
			self(self, lambda);
			p_script->lambda_info.erase(lambda);
		}
		p_function->name = StringName("@discarded");
	};
	auto discard = [&neutralize](GDScriptFunction *p_function) {
		neutralize(neutralize, p_function);
		memdelete(p_function);
	};

	f->name = r.name();
	f->source = r.name();
	f->_static = r.u8() != 0;
	const uint32_t argument_count = r.count();
	for (uint32_t i = 0; i < argument_count; i++) {
		GDScriptDataType type;
		if (!_read_type(r, p_script, type)) {
			discard(f);
			return nullptr;
		}
		f->argument_types.push_back(type);
	}
	if (!_read_type(r, p_script, f->return_type)) {
		discard(f);
		return nullptr;
	}
	if (!_read_method_info(r, p_script, f->method_info) || !_read_variant(r, p_script, f->rpc_config)) {
		discard(f);
		return nullptr;
	}
	f->_initial_line = r.i32();
	f->_argument_count = r.i32();
	f->_vararg_index = r.i32();
	f->_stack_size = r.i32();
	f->_instruction_args_size = r.i32();

	const uint32_t slot_count = r.count();
	for (uint32_t i = 0; i < slot_count; i++) {
		const int index = r.i32();
		const uint8_t type = r.u8();
		if (type >= Variant::VARIANT_MAX) {
			r.failed = true;
			break;
		}
		f->temporary_slots.push_back(Pair<int, Variant::Type>(index, (Variant::Type)type));
	}
	const uint32_t code_size = r.count();
	if (!r.failed && (int64_t)code_size * 4 <= r.size - r.pos) {
		f->code.resize(code_size);
		for (uint32_t i = 0; i < code_size; i++) {
			f->code.write[i] = r.i32();
		}
	} else {
		r.failed = true;
	}
	const uint32_t global_fixup_count = r.count();
	for (uint32_t i = 0; i < global_fixup_count && !r.failed; i++) {
		const uint32_t position = r.u32();
		const StringName global_name = r.name();
		const int *index = r.failed ? nullptr : GDScriptLanguage::get_singleton()->get_global_map().getptr(global_name);
		if (index == nullptr || position >= code_size) {
			r.failed = true;
			break;
		}
		f->code.write[position] = *index;
	}
	const uint32_t default_count = r.count();
	if (!r.failed) {
		f->default_arguments.resize(default_count);
		for (uint32_t i = 0; i < default_count && !r.failed; i++) {
			f->default_arguments.write[i] = r.i32();
		}
	}
	const uint32_t constant_count = r.count();
	if (!r.failed) {
		f->constants.resize(constant_count);
		for (uint32_t i = 0; i < constant_count; i++) {
			if (!_read_variant(r, p_script, f->constants.write[i])) {
				discard(f);
				return nullptr;
			}
		}
	}
	const uint32_t constant_map_count = r.count();
	for (uint32_t i = 0; i < constant_map_count && !r.failed; i++) {
		const StringName constant_name = r.name();
		Variant value;
		if (!_read_variant(r, p_script, value)) {
			discard(f);
			return nullptr;
		}
		f->constant_map.insert(constant_name, value);
	}
	const uint32_t global_name_count = r.count();
	for (uint32_t i = 0; i < global_name_count && !r.failed; i++) {
		f->global_names.push_back(r.name());
	}

	auto read_names = [&r](Vector<String> &r_names) {
		const uint32_t n = r.count();
		for (uint32_t i = 0; i < n && !r.failed; i++) {
			r_names.push_back(r.str());
		}
	};
	[[maybe_unused]] Vector<String> unused_names;
#ifdef DEBUG_ENABLED
#define NAMES(m_name) f->m_name
#else
#define NAMES(m_name) unused_names
#endif
	auto read_type_byte = [&r]() -> Variant::Type {
		const uint8_t type = r.u8();
		if (type >= Variant::VARIANT_MAX) {
			r.failed = true;
			return Variant::NIL;
		}
		return (Variant::Type)type;
	};

	uint32_t n = r.count();
	for (uint32_t i = 0; i < n && !r.failed; i++) {
		const uint8_t op = r.u8();
		const Variant::Type a = read_type_byte();
		const Variant::Type b = read_type_byte();
		if (op >= Variant::OP_MAX) {
			r.failed = true;
			break;
		}
		Variant::ValidatedOperatorEvaluator evaluator = Variant::get_validated_operator_evaluator((Variant::Operator)op, a, b);
		if (!evaluator) {
			r.failed = true;
			break;
		}
		f->operator_funcs.push_back(evaluator);
	}
	read_names(NAMES(operator_names));

	n = r.count();
	for (uint32_t i = 0; i < n && !r.failed; i++) {
		const Variant::Type type = read_type_byte();
		const StringName member = r.name();
		Variant::ValidatedSetter setter = r.failed ? nullptr : Variant::get_member_validated_setter(type, member);
		if (!setter) {
			r.failed = true;
			break;
		}
		f->setters.push_back(setter);
	}
	read_names(NAMES(setter_names));

	n = r.count();
	for (uint32_t i = 0; i < n && !r.failed; i++) {
		const Variant::Type type = read_type_byte();
		const StringName member = r.name();
		Variant::ValidatedGetter getter = r.failed ? nullptr : Variant::get_member_validated_getter(type, member);
		if (!getter) {
			r.failed = true;
			break;
		}
		f->getters.push_back(getter);
	}
	read_names(NAMES(getter_names));

#define READ_TYPE_TABLE(m_table, m_getter) \
	n = r.count(); \
	for (uint32_t i = 0; i < n && !r.failed; i++) { \
		const Variant::Type type = read_type_byte(); \
		auto entry = r.failed ? nullptr : m_getter(type); \
		if (!entry) { \
			r.failed = true; \
			break; \
		} \
		f->m_table.push_back(entry); \
	}
	READ_TYPE_TABLE(keyed_setters, Variant::get_member_validated_keyed_setter)
	READ_TYPE_TABLE(keyed_getters, Variant::get_member_validated_keyed_getter)
	READ_TYPE_TABLE(indexed_setters, Variant::get_member_validated_indexed_setter)
	READ_TYPE_TABLE(indexed_getters, Variant::get_member_validated_indexed_getter)
#undef READ_TYPE_TABLE

	n = r.count();
	for (uint32_t i = 0; i < n && !r.failed; i++) {
		const Variant::Type type = read_type_byte();
		const StringName method = r.name();
		Variant::ValidatedBuiltInMethod builtin = r.failed ? nullptr : Variant::get_validated_builtin_method(type, method);
		if (!builtin) {
			r.failed = true;
			break;
		}
		f->builtin_methods.push_back(builtin);
	}
	read_names(NAMES(builtin_methods_names));

	n = r.count();
	for (uint32_t i = 0; i < n && !r.failed; i++) {
		const Variant::Type type = read_type_byte();
		const int index = r.i32();
		if (r.failed || index < 0 || index >= Variant::get_constructor_count(type)) {
			r.failed = true;
			break;
		}
		Variant::ValidatedConstructor constructor = Variant::get_validated_constructor(type, index);
		if (!constructor) {
			r.failed = true;
			break;
		}
		f->constructors.push_back(constructor);
	}
	read_names(NAMES(constructors_names));

	n = r.count();
	for (uint32_t i = 0; i < n && !r.failed; i++) {
		const StringName utility = r.name();
		Variant::ValidatedUtilityFunction function = r.failed ? nullptr : Variant::get_validated_utility_function(utility);
		if (!function) {
			r.failed = true;
			break;
		}
		f->utilities.push_back(function);
	}
	read_names(NAMES(utilities_names));

	n = r.count();
	for (uint32_t i = 0; i < n && !r.failed; i++) {
		const StringName utility = r.name();
		GDScriptUtilityFunctions::FunctionPtr function = r.failed ? nullptr : GDScriptUtilityFunctions::get_function(utility);
		if (!function) {
			r.failed = true;
			break;
		}
		f->gds_utilities.push_back(function);
	}
	read_names(NAMES(gds_utilities_names));
#undef NAMES

	n = r.count();
	for (uint32_t i = 0; i < n && !r.failed; i++) {
		const StringName class_name = r.name();
		const StringName method_name = r.name();
		const MethodBind *method = r.failed ? nullptr : ClassDB::get_method(class_name, method_name);
		if (!method) {
			r.failed = true;
			break;
		}
		f->methods.push_back(method);
	}

	n = r.count();
	for (uint32_t i = 0; i < n && !r.failed; i++) {
		ContainerType type;
		const uint8_t variant_type = r.u8();
		type.class_name = r.name();
		const uint8_t has_script = r.u8();
		if (r.failed || variant_type >= Variant::VARIANT_MAX || has_script > 1) {
			r.failed = true;
			break;
		}
		type.variant_type = (Variant::Type)variant_type;
		if (has_script) {
			Ref<GDScript> script = _read_script(r, p_script);
			if (script.is_null()) {
				break;
			}
			type.script = script;
		}
		f->container_types.push_back(type);
	}

	n = r.count();
	for (uint32_t i = 0; i < n && !r.failed; i++) {
		GDScript::LambdaInfo info;
		info.capture_count = r.i32();
		info.use_self = r.u8() != 0;
		GDScriptFunction *lambda = r.failed ? nullptr : _read_function(r, p_script, p_allow_members && !f->_static && info.use_self);
		if (lambda == nullptr) {
			r.failed = true;
			break;
		}
		p_script->lambda_info.insert(lambda, info);
		f->lambdas.push_back(lambda);
	}

	if (r.failed) {
		discard(f);
		return nullptr;
	}
	// (Pointers are set up below, like `GDScriptByteCodeGenerator::write_end()` does.)

	// Set up the raw pointers and counts exactly like `GDScriptByteCodeGenerator::write_end()` does.
	f->_code_size = f->code.size();
	f->_code_ptr = f->code.is_empty() ? nullptr : f->code.ptrw();
	if (f->default_arguments.is_empty()) {
		f->_default_arg_count = 0;
		f->_default_arg_ptr = nullptr;
	} else {
		f->_default_arg_count = f->default_arguments.size() - 1;
		f->_default_arg_ptr = f->default_arguments.ptr();
	}
	f->_constant_count = f->constants.size();
	f->_constants_ptr = f->constants.is_empty() ? nullptr : f->constants.ptrw();
	f->_global_names_count = f->global_names.size();
	f->_global_names_ptr = f->global_names.is_empty() ? nullptr : f->global_names.ptr();
	f->_operator_funcs_count = f->operator_funcs.size();
	f->_operator_funcs_ptr = f->operator_funcs.is_empty() ? nullptr : f->operator_funcs.ptr();
	f->_setters_count = f->setters.size();
	f->_setters_ptr = f->setters.is_empty() ? nullptr : f->setters.ptr();
	f->_getters_count = f->getters.size();
	f->_getters_ptr = f->getters.is_empty() ? nullptr : f->getters.ptr();
	f->_keyed_setters_count = f->keyed_setters.size();
	f->_keyed_setters_ptr = f->keyed_setters.is_empty() ? nullptr : f->keyed_setters.ptr();
	f->_keyed_getters_count = f->keyed_getters.size();
	f->_keyed_getters_ptr = f->keyed_getters.is_empty() ? nullptr : f->keyed_getters.ptr();
	f->_indexed_setters_count = f->indexed_setters.size();
	f->_indexed_setters_ptr = f->indexed_setters.is_empty() ? nullptr : f->indexed_setters.ptr();
	f->_indexed_getters_count = f->indexed_getters.size();
	f->_indexed_getters_ptr = f->indexed_getters.is_empty() ? nullptr : f->indexed_getters.ptr();
	f->_builtin_methods_count = f->builtin_methods.size();
	f->_builtin_methods_ptr = f->builtin_methods.is_empty() ? nullptr : f->builtin_methods.ptr();
	f->_constructors_count = f->constructors.size();
	f->_constructors_ptr = f->constructors.is_empty() ? nullptr : f->constructors.ptr();
	f->_utilities_count = f->utilities.size();
	f->_utilities_ptr = f->utilities.is_empty() ? nullptr : f->utilities.ptr();
	f->_gds_utilities_count = f->gds_utilities.size();
	f->_gds_utilities_ptr = f->gds_utilities.is_empty() ? nullptr : f->gds_utilities.ptr();
	f->_methods_count = f->methods.size();
	f->_methods_ptr = f->methods.is_empty() ? nullptr : f->methods.ptrw();
	f->_lambdas_count = f->lambdas.size();
	f->_lambdas_ptr = f->lambdas.is_empty() ? nullptr : f->lambdas.ptrw();
	f->_container_types_count = f->container_types.size();
	f->_container_types_ptr = f->container_types.ptr();
#ifdef DEBUG_ENABLED
	f->func_cname = (String(f->source) + " - " + String(f->name)).utf8();
	f->_func_cname = f->func_cname.get_data();
#endif
	if (!_verify(f, p_script, p_allow_members && !f->_static)) {
		discard(f);
		return nullptr;
	}
	return f;
}

GDScriptFunction *GDScriptFunctionSerializer::deserialize(const Vector<uint8_t> &p_data, GDScript *p_script, Error &r_error) {
	ERR_FAIL_NULL_V(p_script, nullptr);
	Reader reader;
	reader.data = p_data.ptr();
	reader.size = p_data.size();
	if (reader.u32() != FUNCTION_MAGIC) {
		r_error = ERR_FILE_UNRECOGNIZED;
		return nullptr;
	}
	if (reader.u32() != FORMAT_VERSION) {
		r_error = ERR_FILE_UNRECOGNIZED;
		return nullptr;
	}
	GDScriptFunction *function = _read_function(reader, p_script, true);
	if (function == nullptr || reader.failed || reader.pos != reader.size) {
		if (function != nullptr) {
			function->name = StringName("@discarded");
			memdelete(function);
		}
		r_error = ERR_FILE_CORRUPT;
		return nullptr;
	}
	r_error = OK;
	return function;
}

#ifdef TOOLS_ENABLED

void GDScriptFunctionSerializer::roundtrip(GDScript *p_script, int &r_replaced, int &r_skipped) {
	for (const KeyValue<StringName, Ref<GDScript>> &E : p_script->subclasses) {
		roundtrip(E.value.ptr(), r_replaced, r_skipped);
	}

	HashSet<GDScriptFunction *> seen;
	Vector<GDScriptFunction *> functions;
	auto add = [&](GDScriptFunction *p_function) {
		if (p_function != nullptr && !seen.has(p_function)) {
			seen.insert(p_function);
			functions.push_back(p_function);
		}
	};
	for (const KeyValue<StringName, GDScriptFunction *> &E : p_script->member_functions) {
		add(E.value);
	}
	add(p_script->initializer);
	add(p_script->implicit_initializer);
	add(p_script->implicit_ready);
	add(p_script->static_initializer);
	add(p_script->_get_function);
	add(p_script->_set_function);

	HashMap<GDScriptFunction *, GDScriptFunction *> replacements;
	for (GDScriptFunction *old_function : functions) {
		Vector<uint8_t> data;
		_failure_line = 0;
		if (serialize(old_function, data) != OK) {
			fprintf(stderr, "GDScript roundtrip: cannot save %s (serializer line %d)\n", (String(old_function->source) + " - " + String(old_function->name)).utf8().get_data(), _failure_line);
			r_skipped++;
			continue;
		}
		Error err = OK;
		GDScriptFunction *new_function = deserialize(data, p_script, err);
		if (new_function == nullptr) {
			fprintf(stderr, "GDScript roundtrip: cannot load %s (error %d)\n", (String(old_function->source) + " - " + String(old_function->name)).utf8().get_data(), (int)err);
			r_skipped++;
			continue;
		}
		replacements.insert(old_function, new_function);
		r_replaced++;
	}

	// A function removes the member function with its own name when it is deleted. Lambdas can have the same name as a
	// real function (e.g. `_static_init`), so their names are replaced first.
	auto forget_lambdas = [p_script](auto &&self, GDScriptFunction *p_function) -> void {
		for (GDScriptFunction *lambda : p_function->lambdas) {
			self(self, lambda);
			p_script->lambda_info.erase(lambda);
			lambda->name = StringName("@discarded");
		}
	};
	for (const KeyValue<GDScriptFunction *, GDScriptFunction *> &R : replacements) {
		GDScriptFunction *old_function = R.key;
		GDScriptFunction *new_function = R.value;
		const StringName name = old_function->name;
		const GDScriptFunction *const *member = p_script->member_functions.getptr(name);
		const bool is_member = member != nullptr && *member == old_function;

		if (p_script->initializer == old_function) {
			p_script->initializer = new_function;
		}
		if (p_script->implicit_initializer == old_function) {
			p_script->implicit_initializer = new_function;
		}
		if (p_script->implicit_ready == old_function) {
			p_script->implicit_ready = new_function;
		}
		if (p_script->static_initializer == old_function) {
			p_script->static_initializer = new_function;
		}
		if (p_script->_get_function == old_function) {
			p_script->_get_function = new_function;
		}
		if (p_script->_set_function == old_function) {
			p_script->_set_function = new_function;
		}
		forget_lambdas(forget_lambdas, old_function);
		memdelete(old_function); // Also removes the entry with its name from `member_functions`.
		if (is_member) {
			p_script->member_functions[name] = new_function;
		}
	}
}

#endif // TOOLS_ENABLED
