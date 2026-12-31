/**************************************************************************/
/*  gdscript_string_codec.h                                               */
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

#include "core/string/ustring.h"

// Build protection: reversible scrambling of string literals for exported scripts (option
// `gdscript/obfuscate_strings`). The export step writes the scrambled text into the script, and
// the hidden utility functions `__gdnoa_s`, `__gdnoa_n` and `__gdnoa_p` turn it back into the
// exact original value when the game runs.
//
// This is a hurdle against reading the exported file or running `strings` on it. It is NOT
// secrecy: the method is in the open source of this fork, so anyone who knows the fork can undo
// it in a few lines. Secrets belong on a server.
namespace GDScriptStringCodec {

// Turns `p_value` into a short text made only of letters, digits, `+`, `/` and `=`, so it is always
// safe between two quotes. `p_salt` only varies the output, it is stored in the output itself.
String encode(const String &p_value, uint8_t p_salt);

// Returns false (and leaves r_value empty) when `p_encoded` is not something `encode()` made.
bool decode(const String &p_encoded, String &r_value);

} // namespace GDScriptStringCodec
