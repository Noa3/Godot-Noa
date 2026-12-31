/**************************************************************************/
/*  gdscript_string_codec.cpp                                             */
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

#include "gdscript_string_codec.h"

#include "core/crypto/crypto_core.h"
#include "core/templates/vector.h"

namespace GDScriptStringCodec {

// Small xorshift stream, seeded by the salt. Not a cipher: it only keeps the bytes of a literal
// from showing up as readable text.
static void _scramble(uint8_t *p_data, int p_size, uint8_t p_salt) {
	uint32_t state = 0x9E3779B9u ^ (uint32_t(p_salt) * 0x01000193u) ^ 0x6E6F6130u;
	if (state == 0) {
		state = 1;
	}
	for (int i = 0; i < p_size; i++) {
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		p_data[i] ^= uint8_t(state >> 24);
	}
}

String encode(const String &p_value, uint8_t p_salt) {
	const CharString utf8 = p_value.utf8();
	Vector<uint8_t> bytes;
	bytes.resize(utf8.length() + 1);
	bytes.write[0] = p_salt;
	for (int i = 0; i < utf8.length(); i++) {
		bytes.write[i + 1] = uint8_t(utf8[i]);
	}
	_scramble(bytes.ptrw() + 1, utf8.length(), p_salt);
	return CryptoCore::b64_encode_str(bytes.ptr(), bytes.size());
}

bool decode(const String &p_encoded, String &r_value) {
	r_value = String();
	const CharString text = p_encoded.ascii();
	if (text.length() < 1 || text.length() % 4 != 0) {
		return false;
	}
	Vector<uint8_t> bytes;
	bytes.resize(text.length() / 4 * 3 + 3);
	size_t decoded_size = 0;
	if (CryptoCore::b64_decode(bytes.ptrw(), bytes.size(), &decoded_size, reinterpret_cast<const uint8_t *>(text.get_data()), text.length()) != OK || decoded_size < 1) {
		return false;
	}
	const uint8_t salt = bytes[0];
	const int size = int(decoded_size) - 1;
	_scramble(bytes.ptrw() + 1, size, salt);
	r_value = String::utf8(reinterpret_cast<const char *>(bytes.ptr() + 1), size);
	return true;
}

} // namespace GDScriptStringCodec
