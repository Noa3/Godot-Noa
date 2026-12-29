/**************************************************************************/
/*  llvm_runtime.cpp                                                      */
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

// Replacement for `libmono-wasm-eh-wasm.a` (Mono's `src/mono/mono/mini/llvm-runtime.cpp`, MIT).
//
// The archive shipped in the runtime pack was compiled with the Emscripten version that .NET uses (3.1.x) and calls
// `_Unwind_CallPersonality`, which newer Emscripten versions no longer provide. These few functions are all that the
// archive contains, so they are built together with the engine instead. This must be compiled with `-fwasm-exceptions`.

#include <stdint.h>

extern "C" {

void *__cxa_begin_catch(void *p_exception_object);
void __cxa_end_catch(void);

// Called by the runtime to unwind the managed stack, generated code catches an `int32_t *`.
void mono_llvm_cpp_throw_exception(void) {
	int32_t *ex = nullptr;
	throw ex;
}

void mono_llvm_cpp_catch_exception(void (*p_callback)(void *), void *p_arg, int32_t *r_thrown) {
	*r_thrown = 0;
	try {
		p_callback(p_arg);
	} catch (int32_t *) {
		*r_thrown = 1;
	}
}

void mono_jiterp_begin_catch(void *p_exception_object) {
	__cxa_begin_catch(p_exception_object);
}

void mono_jiterp_end_catch(void) {
	__cxa_end_catch();
}

} // extern "C"
