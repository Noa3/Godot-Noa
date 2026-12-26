/**************************************************************************/
/*  content_catalog.cpp                                                   */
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

#include "content_catalog.h"

#include "core/crypto/crypto.h"
#include "core/crypto/crypto_core.h"
#include "core/io/json.h"
#include "core/os/os.h"

void ContentCatalog::reindex() {
	group_index.clear();
	entry_index.clear();
	for (int i = 0; i < groups.size(); i++) {
		group_index[groups[i].name] = i;
	}
	for (int i = 0; i < entries.size(); i++) {
		entry_index[entries[i].address] = i;
	}
}

const ContentCatalog::Group *ContentCatalog::find_group(const String &p_name) const {
	HashMap<String, int>::ConstIterator it = group_index.find(p_name);
	return it ? &groups[it->value] : nullptr;
}

const ContentCatalog::Entry *ContentCatalog::find_entry(const String &p_address) const {
	HashMap<String, int>::ConstIterator it = entry_index.find(p_address);
	return it ? &entries[it->value] : nullptr;
}

Dictionary ContentCatalog::to_dictionary() const {
	Dictionary d;
	d["format"] = format;
	d["build_id"] = build_id;
	d["game_version"] = game_version;
	d["created"] = created;

	Array garr;
	for (const Group &g : groups) {
		Dictionary gd;
		gd["name"] = g.name;
		gd["delivery"] = g.delivery;
		gd["file"] = g.file;
		gd["size"] = g.size;
		gd["sha256"] = g.sha256;
		gd["requires"] = g.requires_groups;
		garr.push_back(gd);
	}
	d["groups"] = garr;

	Array earr;
	for (const Entry &e : entries) {
		Dictionary ed;
		ed["address"] = e.address;
		ed["path"] = e.path;
		ed["group"] = e.group;
		ed["type"] = e.type;
		if (!e.labels.is_empty()) {
			ed["labels"] = e.labels;
		}
		earr.push_back(ed);
	}
	d["entries"] = earr;
	if (!revoked_keys.is_empty()) {
		d["revoked_keys"] = revoked_keys;
	}
	return d;
}

bool ContentCatalog::from_dictionary(const Dictionary &p_dict, ContentCatalog &r_catalog, String &r_error) {
	r_catalog = ContentCatalog();
	if (!p_dict.has("format") || int(p_dict["format"]) != FORMAT) {
		r_error = "The catalog has an unknown format.";
		return false;
	}
	if (!p_dict.has("groups") || p_dict["groups"].get_type() != Variant::ARRAY || !p_dict.has("entries") || p_dict["entries"].get_type() != Variant::ARRAY) {
		r_error = "The catalog is incomplete.";
		return false;
	}
	r_catalog.build_id = p_dict.get("build_id", "");
	r_catalog.game_version = p_dict.get("game_version", "");
	r_catalog.created = int64_t(p_dict.get("created", 0));
	r_catalog.revoked_keys = p_dict.get("revoked_keys", PackedStringArray());

	Array garr = p_dict["groups"];
	for (int i = 0; i < garr.size(); i++) {
		if (garr[i].get_type() != Variant::DICTIONARY) {
			r_error = "A group in the catalog is not valid.";
			return false;
		}
		Dictionary gd = garr[i];
		Group g;
		g.name = gd.get("name", "");
		g.delivery = int(gd.get("delivery", 0));
		g.file = gd.get("file", "");
		g.size = int64_t(gd.get("size", 0));
		g.sha256 = String(gd.get("sha256", "")).to_lower();
		g.requires_groups = gd.get("requires", PackedStringArray());
		// The file name is used as a path later: never accept folders in it.
		if (g.name.is_empty() || g.delivery < 0 || g.delivery > 2 || g.file.contains("/") || g.file.contains("\\") || g.file.contains("..") || (g.delivery != 0 && (g.file.is_empty() || g.sha256.length() != 64))) {
			r_error = vformat("The group \"%s\" in the catalog is not valid.", g.name);
			return false;
		}
		r_catalog.groups.push_back(g);
	}

	Array earr = p_dict["entries"];
	for (int i = 0; i < earr.size(); i++) {
		if (earr[i].get_type() != Variant::DICTIONARY) {
			r_error = "An entry in the catalog is not valid.";
			return false;
		}
		Dictionary ed = earr[i];
		Entry e;
		e.address = ed.get("address", "");
		e.path = ed.get("path", "");
		e.group = ed.get("group", "");
		e.type = ed.get("type", "");
		e.labels = ed.get("labels", PackedStringArray());
		if (e.address.is_empty() || !e.path.begins_with("res://")) {
			r_error = "An entry in the catalog is not valid.";
			return false;
		}
		r_catalog.entries.push_back(e);
	}
	r_catalog.reindex();
	for (const Entry &e : r_catalog.entries) {
		if (!r_catalog.group_index.has(e.group)) {
			r_error = vformat("The address \"%s\" names the unknown group \"%s\".", e.address, e.group);
			return false;
		}
	}
	for (const Group &g : r_catalog.groups) {
		for (const String &req : g.requires_groups) {
			if (!r_catalog.group_index.has(req)) {
				r_error = vformat("The group \"%s\" needs the unknown group \"%s\".", g.name, req);
				return false;
			}
		}
	}
	return true;
}

String ContentCatalog::to_json() const {
	return JSON::stringify(to_dictionary(), "\t", true, true);
}

bool ContentCatalog::from_json(const String &p_json, ContentCatalog &r_catalog, String &r_error) {
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(p_json) != OK || json->get_data().get_type() != Variant::DICTIONARY) {
		r_error = "The catalog is not valid JSON.";
		return false;
	}
	return from_dictionary(json->get_data(), r_catalog, r_error);
}

Vector<uint8_t> ContentSecurity::sha256(const Vector<uint8_t> &p_data) {
	Vector<uint8_t> hash;
	hash.resize(32);
	CryptoCore::sha256(p_data.ptr(), p_data.size(), hash.ptrw());
	return hash;
}

String ContentSecurity::sha256_hex(const Vector<uint8_t> &p_data) {
	const Vector<uint8_t> h = sha256(p_data);
	String s;
	for (int i = 0; i < h.size(); i++) {
		s += String::num_int64(h[i], 16, false).lpad(2, "0");
	}
	return s;
}

Vector<uint8_t> ContentSecurity::sign(const Vector<uint8_t> &p_data, const String &p_private_key_pem, String &r_error) {
	Ref<Crypto> crypto = Crypto::create();
	if (crypto.is_null()) {
		r_error = "This build has no cryptography (the mbedtls module is missing).";
		return Vector<uint8_t>();
	}
	Ref<CryptoKey> key = Ref<CryptoKey>(CryptoKey::create());
	if (key.is_null() || key->load_from_string(p_private_key_pem, false) != OK) {
		r_error = "The signing key could not be read.";
		return Vector<uint8_t>();
	}
	Vector<uint8_t> sig = crypto->sign(HashingContext::HASH_SHA256, sha256(p_data), key);
	if (sig.is_empty()) {
		r_error = "Signing failed.";
	}
	return sig;
}

bool ContentSecurity::verify(const Vector<uint8_t> &p_data, const Vector<uint8_t> &p_signature, const String &p_public_key_pem) {
	if (p_signature.is_empty() || p_public_key_pem.is_empty()) {
		return false;
	}
	Ref<Crypto> crypto = Crypto::create();
	if (crypto.is_null()) {
		return false;
	}
	Ref<CryptoKey> key = Ref<CryptoKey>(CryptoKey::create());
	if (key.is_null() || key->load_from_string(p_public_key_pem, true) != OK) {
		return false;
	}
	return crypto->verify(HashingContext::HASH_SHA256, sha256(p_data), p_signature, key);
}

String ContentSecurity::generate_private_key(String &r_error) {
	Ref<Crypto> crypto = Crypto::create();
	if (crypto.is_null()) {
		r_error = "This build has no cryptography (the mbedtls module is missing).";
		return String();
	}
	Ref<CryptoKey> key = crypto->generate_rsa(3072);
	if (key.is_null()) {
		r_error = "Could not generate a key.";
		return String();
	}
	return key->save_to_string(false);
}

String ContentSecurity::public_from_private(const String &p_private_key_pem) {
	Ref<CryptoKey> key = Ref<CryptoKey>(CryptoKey::create());
	if (key.is_null() || key->load_from_string(p_private_key_pem, false) != OK) {
		return String();
	}
	return key->save_to_string(true);
}

String ContentSecurity::fingerprint(const String &p_key_pem) {
	String pem = p_key_pem;
	if (pem.contains("PRIVATE KEY")) {
		pem = public_from_private(pem);
	}
	return sha256_hex(pem.strip_edges().to_utf8_buffer());
}

bool ContentSecurity::is_revoked(const String &p_fingerprint, const PackedStringArray &p_revoked) {
	const String fp = p_fingerprint.to_lower();
	for (const String &r : p_revoked) {
		const String rev = r.strip_edges().to_lower();
		if (rev.length() >= 16 && fp.begins_with(rev)) {
			return true;
		}
	}
	return false;
}
