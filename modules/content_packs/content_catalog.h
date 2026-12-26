/**************************************************************************/
/*  content_catalog.h                                                     */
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
#include "core/templates/hash_map.h"
#include "core/templates/vector.h"
#include "core/variant/dictionary.h"
#include "core/variant/variant.h"

// Godot-Noa: the list that tells a game which address lives in which pack, how big the packs are and what their hashes
// are. It is saved as JSON next to the packs and signed (RSA, SHA-256), so a game only mounts packs that the developer made.
struct ContentCatalog {
	static constexpr int FORMAT = 1;

	struct Group {
		String name;
		int delivery = 0; // ContentGroup::Delivery.
		String file; // File name of the pack, empty for bundled groups.
		int64_t size = 0;
		String sha256; // Hex, of the whole pack file.
		PackedStringArray requires_groups; // Groups that must be mounted first (they hold files this group uses).
	};

	struct Entry {
		String address;
		String path;
		String group;
		String type;
		PackedStringArray labels;
	};

	int format = FORMAT;
	String build_id; // Changes with every export.
	String game_version;
	int64_t created = 0; // Unix time, newer catalogs win.
	Vector<Group> groups;
	Vector<Entry> entries;
	// Fingerprints (start of them, at least 16 hex digits) of signing keys that games must stop trusting once they
	// have seen this catalog.
	PackedStringArray revoked_keys;

	HashMap<String, int> group_index;
	HashMap<String, int> entry_index;

	void reindex();
	const Group *find_group(const String &p_name) const;
	const Entry *find_entry(const String &p_address) const;

	Dictionary to_dictionary() const;
	static bool from_dictionary(const Dictionary &p_dict, ContentCatalog &r_catalog, String &r_error);
	String to_json() const;
	static bool from_json(const String &p_json, ContentCatalog &r_catalog, String &r_error);
};

// Hash and signature helpers (need the mbedtls module for the signature).
struct ContentSecurity {
	static Vector<uint8_t> sha256(const Vector<uint8_t> &p_data);
	static String sha256_hex(const Vector<uint8_t> &p_data);
	// Signature of the SHA-256 hash of the data, with a private key in PEM form. Empty on error.
	static Vector<uint8_t> sign(const Vector<uint8_t> &p_data, const String &p_private_key_pem, String &r_error);
	static bool verify(const Vector<uint8_t> &p_data, const Vector<uint8_t> &p_signature, const String &p_public_key_pem);
	// Makes a new key pair (RSA 3072). Returns the private key as PEM; the public one comes with public_from_private().
	static String generate_private_key(String &r_error);
	static String public_from_private(const String &p_private_key_pem);
	// Identifies a public key (SHA-256 of its PEM text, hex). Accepts a private key too and uses its public half.
	static String fingerprint(const String &p_key_pem);
	// True if the fingerprint is covered by one of the revoked ones (they may be shortened to 16 digits or more).
	static bool is_revoked(const String &p_fingerprint, const PackedStringArray &p_revoked);
};
