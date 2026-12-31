/**************************************************************************/
/*  jwt.cpp                                                               */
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

#include "jwt.h"

#include "core/io/json.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "core/os/os.h"

JWT *JWT::singleton = nullptr;

namespace {

// A token longer than this is never valid input for us.
constexpr int MAX_TOKEN_LENGTH = 256 * 1024;

const char *B64URL_ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

String _b64url_encode_bytes(const uint8_t *p_data, int p_size) {
	String out;
	int i = 0;
	for (; i + 2 < p_size; i += 3) {
		const uint32_t n = (uint32_t(p_data[i]) << 16) | (uint32_t(p_data[i + 1]) << 8) | p_data[i + 2];
		out += (char32_t)B64URL_ALPHABET[(n >> 18) & 63];
		out += (char32_t)B64URL_ALPHABET[(n >> 12) & 63];
		out += (char32_t)B64URL_ALPHABET[(n >> 6) & 63];
		out += (char32_t)B64URL_ALPHABET[n & 63];
	}
	if (p_size - i == 1) {
		const uint32_t n = uint32_t(p_data[i]) << 16;
		out += (char32_t)B64URL_ALPHABET[(n >> 18) & 63];
		out += (char32_t)B64URL_ALPHABET[(n >> 12) & 63];
	} else if (p_size - i == 2) {
		const uint32_t n = (uint32_t(p_data[i]) << 16) | (uint32_t(p_data[i + 1]) << 8);
		out += (char32_t)B64URL_ALPHABET[(n >> 18) & 63];
		out += (char32_t)B64URL_ALPHABET[(n >> 12) & 63];
		out += (char32_t)B64URL_ALPHABET[(n >> 6) & 63];
	}
	return out;
}

String _b64url_encode_text(const String &p_text) {
	const CharString utf8 = p_text.utf8();
	return _b64url_encode_bytes((const uint8_t *)utf8.get_data(), utf8.length());
}

int _b64url_value(char32_t p_char) {
	if (p_char >= 'A' && p_char <= 'Z') {
		return p_char - 'A';
	}
	if (p_char >= 'a' && p_char <= 'z') {
		return p_char - 'a' + 26;
	}
	if (p_char >= '0' && p_char <= '9') {
		return p_char - '0' + 52;
	}
	if (p_char == '-') {
		return 62;
	}
	if (p_char == '_') {
		return 63;
	}
	return -1;
}

// Strict decoding: only the URL-safe alphabet, optional "=" padding at the end,
// and no stray bits in the last character.
bool _b64url_decode_bytes(const String &p_text, Vector<uint8_t> &r_out) {
	r_out.clear();
	int length = p_text.length();
	while (length > 0 && p_text[length - 1] == '=' && p_text.length() - length < 2) {
		length--;
	}
	if (length % 4 == 1) {
		return false;
	}
	uint32_t buffer = 0;
	int bits = 0;
	for (int i = 0; i < length; i++) {
		const int value = _b64url_value(p_text[i]);
		if (value < 0) {
			return false;
		}
		buffer = (buffer << 6) | uint32_t(value);
		bits += 6;
		if (bits >= 8) {
			bits -= 8;
			r_out.push_back(uint8_t((buffer >> bits) & 0xFF));
		}
	}
	if (bits > 0 && (buffer & ((1u << bits) - 1)) != 0) {
		return false;
	}
	return true;
}

bool _b64url_decode_text(const String &p_text, String &r_out) {
	Vector<uint8_t> bytes;
	if (!_b64url_decode_bytes(p_text, bytes)) {
		return false;
	}
	if (bytes.is_empty()) {
		r_out = String();
		return true;
	}
	String text;
	if (text.append_utf8((const char *)bytes.ptr(), bytes.size()) != OK) {
		return false;
	}
	r_out = text;
	return true;
}

struct Token {
	Dictionary header;
	Dictionary payload;
	String header_part;
	String payload_part;
	String signature_part;
};

bool _parse_object(const String &p_b64, Dictionary &r_out) {
	String text;
	if (!_b64url_decode_text(p_b64, text)) {
		return false;
	}
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(text) != OK || json->get_data().get_type() != Variant::DICTIONARY) {
		return false;
	}
	r_out = json->get_data();
	return true;
}

// Splits "header.payload.signature" and decodes header and payload.
bool _parse_token(const String &p_jwt, Token &r_token) {
	const String text = p_jwt.strip_edges();
	if (text.is_empty() || text.length() > MAX_TOKEN_LENGTH) {
		return false;
	}
	const Vector<String> parts = text.split(".", true);
	if (parts.size() != 3 || parts[0].is_empty() || parts[1].is_empty()) {
		return false;
	}
	if (!_parse_object(parts[0], r_token.header) || !_parse_object(parts[1], r_token.payload)) {
		return false;
	}
	r_token.header_part = parts[0];
	r_token.payload_part = parts[1];
	r_token.signature_part = parts[2];
	return true;
}

enum Algorithm {
	ALG_UNSUPPORTED,
	ALG_HS256,
	ALG_RS256,
};

Algorithm _algorithm_from_name(const String &p_name) {
	if (p_name == "HS256") {
		return ALG_HS256;
	}
	if (p_name == "RS256") {
		return ALG_RS256;
	}
	return ALG_UNSUPPORTED; // includes "none" and every other spelling
}

// Whole numbers are written without a fraction so tokens stay compact.
Variant _normalize(const Variant &p_value) {
	switch (p_value.get_type()) {
		case Variant::FLOAT: {
			const double number = p_value;
			if (Math::is_finite(number) && number == Math::floor(number) && Math::abs(number) < 1e15) {
				return (int64_t)number;
			}
			return p_value;
		}
		case Variant::DICTIONARY: {
			const Dictionary source = p_value;
			Dictionary out;
			const Array keys = source.keys();
			for (int i = 0; i < keys.size(); i++) {
				out[keys[i]] = _normalize(source[keys[i]]);
			}
			return out;
		}
		case Variant::ARRAY: {
			const Array source = p_value;
			Array out;
			for (int i = 0; i < source.size(); i++) {
				out.push_back(_normalize(source[i]));
			}
			return out;
		}
		default:
			return p_value;
	}
}

String _json_text(const Dictionary &p_dict) {
	return JSON::stringify(_normalize(p_dict), "", false, true);
}

Ref<Crypto> _crypto() {
	return Ref<Crypto>(Crypto::create());
}

PackedByteArray _to_bytes(const Vector<uint8_t> &p_in) {
	PackedByteArray out;
	out = p_in;
	return out;
}

bool _is_number(const Variant &p_value) {
	return p_value.get_type() == Variant::INT || p_value.get_type() == Variant::FLOAT;
}

bool _claim_matches(const Variant &p_actual, const Variant &p_expected) {
	if (_is_number(p_actual) && _is_number(p_expected)) {
		return double(p_actual) == double(p_expected);
	}
	if (p_actual.get_type() == Variant::ARRAY && p_expected.get_type() != Variant::ARRAY) {
		return Array(p_actual).has(p_expected); // "aud" may be a list that contains the expected value
	}
	return p_actual.get_type() == p_expected.get_type() && p_actual == p_expected;
}

PackedStringArray _failed_claims(const Dictionary &p_actual, const Dictionary &p_expected) {
	PackedStringArray failed;
	const Array keys = p_expected.keys();
	for (int i = 0; i < keys.size(); i++) {
		if (!p_actual.has(keys[i]) || !_claim_matches(p_actual[keys[i]], p_expected[keys[i]])) {
			failed.push_back(String(keys[i]));
		}
	}
	return failed;
}

double _number_claim(const Dictionary &p_dict, const String &p_key) {
	if (!p_dict.has(p_key) || !_is_number(p_dict[p_key])) {
		return 0.0;
	}
	return p_dict[p_key];
}

} //namespace

// ---------------------------------------------------------------- DecodedJWT

void DecodedJWT::parse(const String &p_jwt) {
	header = Dictionary();
	payload = Dictionary();
	signature = String();
	Token token;
	if (_parse_token(p_jwt, token)) {
		header = token.header;
		payload = token.payload;
		signature = token.signature_part;
	}
}

String DecodedJWT::get_algorithm() const {
	return get_header_claim_as_string("alg");
}

String DecodedJWT::get_kid() const {
	return get_header_claim_as_string("kid");
}

Variant DecodedJWT::get_header_claim(const String &p_key) const {
	return header.get(p_key, Variant());
}

String DecodedJWT::get_header_claim_as_string(const String &p_key) const {
	return header.has(p_key) ? String(header[p_key]) : String();
}

bool DecodedJWT::has_header_claim(const String &p_key) const {
	return header.has(p_key);
}

Variant DecodedJWT::get_claim(const String &p_key) const {
	return payload.get(p_key, Variant());
}

bool DecodedJWT::has_claim(const String &p_key) const {
	return payload.has(p_key);
}

String DecodedJWT::get_claim_as_string(const String &p_key) const {
	return payload.has(p_key) ? String(payload[p_key]) : String();
}

int64_t DecodedJWT::get_claim_as_int(const String &p_key) const {
	if (!payload.has(p_key)) {
		return 0;
	}
	const Variant value = payload[p_key];
	if (value.get_type() == Variant::INT) {
		return value;
	}
	if (value.get_type() == Variant::FLOAT) {
		const double number = value;
		return Math::is_finite(number) ? (int64_t)number : 0;
	}
	const String text = String(value).strip_edges();
	return text.is_valid_int() ? text.to_int() : 0;
}

bool DecodedJWT::get_claim_as_bool(const String &p_key) const {
	if (!payload.has(p_key)) {
		return false;
	}
	const Variant value = payload[p_key];
	if (value.get_type() == Variant::BOOL) {
		return value;
	}
	if (_is_number(value)) {
		return double(value) != 0.0;
	}
	const String text = String(value).strip_edges().to_lower();
	return text == "true" || text == "1";
}

Array DecodedJWT::get_claim_as_array(const String &p_key) const {
	if (payload.has(p_key) && payload[p_key].get_type() == Variant::ARRAY) {
		return payload[p_key];
	}
	return Array();
}

Dictionary DecodedJWT::get_claim_as_dictionary(const String &p_key) const {
	if (payload.has(p_key) && payload[p_key].get_type() == Variant::DICTIONARY) {
		return payload[p_key];
	}
	return Dictionary();
}

String DecodedJWT::get_issuer() const {
	return get_claim_as_string("iss");
}

String DecodedJWT::get_subject() const {
	return get_claim_as_string("sub");
}

Variant DecodedJWT::get_audience() const {
	return get_claim("aud");
}

String DecodedJWT::get_jwt_id() const {
	return get_claim_as_string("jti");
}

double DecodedJWT::get_expiration_time() const {
	return _number_claim(payload, "exp");
}

double DecodedJWT::get_not_before() const {
	return _number_claim(payload, "nbf");
}

double DecodedJWT::get_issued_at() const {
	return _number_claim(payload, "iat");
}

bool DecodedJWT::is_expired() const {
	if (!payload.has("exp")) {
		return false;
	}
	if (!_is_number(payload["exp"])) {
		return true; // a malformed expiry is never treated as "still valid"
	}
	return OS::get_singleton()->get_unix_time() >= double(payload["exp"]);
}

void DecodedJWT::_bind_methods() {
	ClassDB::bind_method(D_METHOD("parse", "jwt"), &DecodedJWT::parse);
	ClassDB::bind_method(D_METHOD("get_header"), &DecodedJWT::get_header);
	ClassDB::bind_method(D_METHOD("get_payload"), &DecodedJWT::get_payload);
	ClassDB::bind_method(D_METHOD("get_signature"), &DecodedJWT::get_signature);
	ClassDB::bind_method(D_METHOD("get_algorithm"), &DecodedJWT::get_algorithm);
	ClassDB::bind_method(D_METHOD("get_kid"), &DecodedJWT::get_kid);
	ClassDB::bind_method(D_METHOD("get_header_claim", "key"), &DecodedJWT::get_header_claim);
	ClassDB::bind_method(D_METHOD("get_header_claim_as_string", "key"), &DecodedJWT::get_header_claim_as_string);
	ClassDB::bind_method(D_METHOD("has_header_claim", "key"), &DecodedJWT::has_header_claim);
	ClassDB::bind_method(D_METHOD("get_claim", "key"), &DecodedJWT::get_claim);
	ClassDB::bind_method(D_METHOD("has_claim", "key"), &DecodedJWT::has_claim);
	ClassDB::bind_method(D_METHOD("get_claim_as_string", "key"), &DecodedJWT::get_claim_as_string);
	ClassDB::bind_method(D_METHOD("get_claim_as_int", "key"), &DecodedJWT::get_claim_as_int);
	ClassDB::bind_method(D_METHOD("get_claim_as_bool", "key"), &DecodedJWT::get_claim_as_bool);
	ClassDB::bind_method(D_METHOD("get_claim_as_array", "key"), &DecodedJWT::get_claim_as_array);
	ClassDB::bind_method(D_METHOD("get_claim_as_dictionary", "key"), &DecodedJWT::get_claim_as_dictionary);
	ClassDB::bind_method(D_METHOD("get_issuer"), &DecodedJWT::get_issuer);
	ClassDB::bind_method(D_METHOD("get_subject"), &DecodedJWT::get_subject);
	ClassDB::bind_method(D_METHOD("get_audience"), &DecodedJWT::get_audience);
	ClassDB::bind_method(D_METHOD("get_jwt_id"), &DecodedJWT::get_jwt_id);
	ClassDB::bind_method(D_METHOD("get_expiration_time"), &DecodedJWT::get_expiration_time);
	ClassDB::bind_method(D_METHOD("get_not_before"), &DecodedJWT::get_not_before);
	ClassDB::bind_method(D_METHOD("get_issued_at"), &DecodedJWT::get_issued_at);
	ClassDB::bind_method(D_METHOD("is_expired"), &DecodedJWT::is_expired);
}

// ----------------------------------------------------------------------- JWT

String JWT::base64url_encode(const String &p_text) {
	return _b64url_encode_text(p_text);
}

String JWT::base64url_decode(const String &p_text) {
	String out;
	return _b64url_decode_text(p_text, out) ? out : String();
}

String JWT::create_token(const Dictionary &p_header, const Dictionary &p_payload, const Variant &p_key) {
	const bool string_key = p_key.get_type() == Variant::STRING || p_key.get_type() == Variant::STRING_NAME;
	Ref<CryptoKey> crypto_key;
	if (p_key.get_type() == Variant::OBJECT) {
		crypto_key = p_key;
	}
	ERR_FAIL_COND_V_MSG(!string_key && crypto_key.is_null(), String(), "JWT: the key must be a String (HS256) or a CryptoKey (RS256).");

	Dictionary header = p_header.duplicate();
	String algorithm_name = header.has("alg") ? String(header["alg"]) : String(string_key ? "HS256" : "RS256");
	const Algorithm algorithm = _algorithm_from_name(algorithm_name);
	ERR_FAIL_COND_V_MSG(algorithm == ALG_UNSUPPORTED, String(), vformat("JWT: the algorithm '%s' is not supported (use HS256 or RS256).", algorithm_name));
	ERR_FAIL_COND_V_MSG((algorithm == ALG_HS256) != string_key, String(), "JWT: the key type does not match the algorithm.");
	header["alg"] = algorithm_name;
	if (!header.has("typ")) {
		header["typ"] = "JWT";
	}

	const String signing_input = _b64url_encode_text(_json_text(header)) + "." + _b64url_encode_text(_json_text(p_payload));
	Ref<Crypto> crypto = _crypto();
	ERR_FAIL_COND_V_MSG(crypto.is_null(), String(), "JWT: no crypto backend available.");

	if (algorithm == ALG_HS256) {
		const String secret = p_key;
		ERR_FAIL_COND_V_MSG(secret.is_empty(), String(), "JWT: the secret must not be empty.");
		const PackedByteArray mac = crypto->hmac_digest(HashingContext::HASH_SHA256, secret.to_utf8_buffer(), signing_input.to_utf8_buffer());
		ERR_FAIL_COND_V_MSG(mac.is_empty(), String(), "JWT: signing failed.");
		return signing_input + "." + _b64url_encode_bytes(mac.ptr(), mac.size());
	}
	const Vector<uint8_t> signature = crypto->sign(HashingContext::HASH_SHA256, signing_input.sha256_buffer(), crypto_key);
	ERR_FAIL_COND_V_MSG(signature.is_empty(), String(), "JWT: signing failed (is it a private key?).");
	return signing_input + "." + _b64url_encode_bytes(signature.ptr(), signature.size());
}

String JWT::create_jwt(const Dictionary &p_header, const Dictionary &p_payload, const Variant &p_key) {
	return create_token(p_header, p_payload, p_key);
}

String JWT::create_jwt_hs256(const Dictionary &p_header, const Dictionary &p_payload, const String &p_secret) {
	Dictionary header = p_header.duplicate();
	header["alg"] = "HS256";
	return create_token(header, p_payload, p_secret);
}

String JWT::create_jwt_rs256(const Dictionary &p_header, const Dictionary &p_payload, const Ref<CryptoKey> &p_key) {
	Dictionary header = p_header.duplicate();
	header["alg"] = "RS256";
	return create_token(header, p_payload, p_key);
}

String JWT::create_jwt_timed(const Dictionary &p_header, const Dictionary &p_payload, const Variant &p_key, double p_validity_seconds) {
	Dictionary payload = p_payload.duplicate();
	payload["exp"] = Math::floor(OS::get_singleton()->get_unix_time() + p_validity_seconds);
	return create_token(p_header, payload, p_key);
}

Dictionary JWT::decode(const String &p_jwt) {
	return get_payload(p_jwt);
}

Dictionary JWT::get_header(const String &p_jwt) {
	Token token;
	return _parse_token(p_jwt, token) ? token.header : Dictionary();
}

Dictionary JWT::get_payload(const String &p_jwt) {
	Token token;
	return _parse_token(p_jwt, token) ? token.payload : Dictionary();
}

String JWT::get_algorithm(const String &p_jwt) {
	const Dictionary header = get_header(p_jwt);
	return header.has("alg") ? String(header["alg"]) : String();
}

String JWT::get_kid(const String &p_jwt) {
	const Dictionary header = get_header(p_jwt);
	return header.has("kid") ? String(header["kid"]) : String();
}

String JWT::get_signature(const String &p_jwt) {
	Token token;
	return _parse_token(p_jwt, token) ? token.signature_part : String();
}

Variant JWT::get_claim(const String &p_jwt, const String &p_claim) {
	return get_payload(p_jwt).get(p_claim, Variant());
}

bool JWT::has_claim(const String &p_jwt, const String &p_claim) {
	return get_payload(p_jwt).has(p_claim);
}

bool JWT::is_expired(const String &p_jwt) {
	Token token;
	if (!_parse_token(p_jwt, token)) {
		return true;
	}
	Ref<DecodedJWT> decoded = parse(p_jwt);
	return decoded->is_expired();
}

Ref<DecodedJWT> JWT::parse(const String &p_jwt) {
	Ref<DecodedJWT> decoded;
	decoded.instantiate();
	decoded->parse(p_jwt);
	return decoded;
}

String JWT::_check_signature(const String &p_jwt, const Variant &p_key, String *r_algorithm) const {
	Token token;
	if (!_parse_token(p_jwt, token)) {
		return "malformed token";
	}
	const String algorithm_name = token.header.has("alg") && token.header["alg"].get_type() == Variant::STRING ? String(token.header["alg"]) : String();
	if (r_algorithm) {
		*r_algorithm = algorithm_name;
	}
	// The algorithm comes from our side: the key type decides, the header must agree.
	const bool string_key = p_key.get_type() == Variant::STRING || p_key.get_type() == Variant::STRING_NAME;
	Ref<CryptoKey> crypto_key;
	if (p_key.get_type() == Variant::OBJECT) {
		crypto_key = p_key;
	}
	if (!string_key && crypto_key.is_null()) {
		return "unsupported key type";
	}
	const Algorithm algorithm = _algorithm_from_name(algorithm_name);
	if (algorithm == ALG_UNSUPPORTED) {
		return "unsupported algorithm";
	}
	if ((algorithm == ALG_HS256) != string_key) {
		return "algorithm does not match the key type";
	}
	Vector<uint8_t> signature;
	if (!_b64url_decode_bytes(token.signature_part, signature) || signature.is_empty()) {
		return "missing or malformed signature";
	}
	Ref<Crypto> crypto = _crypto();
	if (crypto.is_null()) {
		return "no crypto backend available";
	}
	const String signing_input = token.header_part + "." + token.payload_part;
	bool valid = false;
	if (algorithm == ALG_HS256) {
		const String secret = p_key;
		if (secret.is_empty()) {
			return "empty secret";
		}
		const PackedByteArray expected = crypto->hmac_digest(HashingContext::HASH_SHA256, secret.to_utf8_buffer(), signing_input.to_utf8_buffer());
		valid = !expected.is_empty() && crypto->constant_time_compare(expected, _to_bytes(signature));
	} else {
		valid = crypto->verify(HashingContext::HASH_SHA256, signing_input.sha256_buffer(), signature, crypto_key);
	}
	if (!valid) {
		return "signature does not match";
	}
	if (token.payload.has("jti") && is_revoked(String(token.payload["jti"]))) {
		return "token has been revoked";
	}
	return String();
}

bool JWT::validate(const String &p_jwt, const Variant &p_key) {
	return _check_signature(p_jwt, p_key).is_empty();
}

bool JWT::validate_any(const String &p_jwt, const Array &p_keys) {
	for (int i = 0; i < p_keys.size(); i++) {
		if (validate(p_jwt, p_keys[i])) {
			return true;
		}
	}
	return false;
}

bool JWT::validate_with_map(const String &p_jwt, const Dictionary &p_key_map) {
	const Dictionary header = get_header(p_jwt);
	if (!header.has("kid")) {
		return false;
	}
	const String kid = header["kid"];
	return p_key_map.has(kid) && validate(p_jwt, p_key_map[kid]);
}

bool JWT::validate_signature_hs256(const String &p_jwt, const String &p_secret) {
	return validate(p_jwt, p_secret);
}

bool JWT::validate_signature_rs256(const String &p_jwt, const Ref<CryptoKey> &p_key) {
	return p_key.is_valid() && validate(p_jwt, p_key);
}

Dictionary JWT::validate_diagnostic(const String &p_jwt, const Variant &p_key) {
	String algorithm;
	const String error = _check_signature(p_jwt, p_key, &algorithm);
	Dictionary result;
	result["valid"] = error.is_empty();
	result["error"] = error;
	result["algorithm"] = algorithm;
	result["expired"] = is_expired(p_jwt);
	return result;
}

bool JWT::validate_claims(const String &p_jwt, const Dictionary &p_expected) {
	return validate_claims_diagnostic(p_jwt, p_expected).is_empty();
}

PackedStringArray JWT::validate_claims_diagnostic(const String &p_jwt, const Dictionary &p_expected) {
	Token token;
	if (!_parse_token(p_jwt, token)) {
		PackedStringArray all;
		const Array keys = p_expected.keys();
		for (int i = 0; i < keys.size(); i++) {
			all.push_back(String(keys[i]));
		}
		return all;
	}
	return _failed_claims(token.payload, p_expected);
}

bool JWT::validate_header_claims(const String &p_jwt, const Dictionary &p_expected) {
	Token token;
	return _parse_token(p_jwt, token) && _failed_claims(token.header, p_expected).is_empty();
}

bool JWT::validate_timing(const String &p_jwt, double p_leeway_seconds) {
	Token token;
	if (!_parse_token(p_jwt, token)) {
		return false;
	}
	const double leeway = Math::is_finite(p_leeway_seconds) ? MAX(p_leeway_seconds, 0.0) : 0.0;
	const double now = OS::get_singleton()->get_unix_time();
	if (token.payload.has("exp")) {
		if (!_is_number(token.payload["exp"]) || now >= double(token.payload["exp"]) + leeway) {
			return false;
		}
	}
	if (token.payload.has("nbf")) {
		if (!_is_number(token.payload["nbf"]) || now < double(token.payload["nbf"]) - leeway) {
			return false;
		}
	}
	return true;
}

void JWT::revoke_jti(const String &p_jti) {
	MutexLock lock(mutex);
	revoked.insert(p_jti);
}

bool JWT::is_revoked(const String &p_jti) const {
	MutexLock lock(mutex);
	return revoked.has(p_jti);
}

void JWT::clear_revoked() {
	MutexLock lock(mutex);
	revoked.clear();
}

void JWT::_bind_methods() {
	ClassDB::bind_method(D_METHOD("base64url_encode", "str"), &JWT::base64url_encode);
	ClassDB::bind_method(D_METHOD("base64url_decode", "b64url"), &JWT::base64url_decode);
	ClassDB::bind_method(D_METHOD("create_jwt", "header", "payload", "key"), &JWT::create_jwt);
	ClassDB::bind_method(D_METHOD("create_jwt_hs256", "header", "payload", "secret"), &JWT::create_jwt_hs256);
	ClassDB::bind_method(D_METHOD("create_jwt_rs256", "header", "payload", "key"), &JWT::create_jwt_rs256);
	ClassDB::bind_method(D_METHOD("create_jwt_timed", "header", "payload", "key", "validity_seconds"), &JWT::create_jwt_timed);
	ClassDB::bind_method(D_METHOD("decode", "jwt"), &JWT::decode);
	ClassDB::bind_method(D_METHOD("get_header", "jwt"), &JWT::get_header);
	ClassDB::bind_method(D_METHOD("get_payload", "jwt"), &JWT::get_payload);
	ClassDB::bind_method(D_METHOD("get_algorithm", "jwt"), &JWT::get_algorithm);
	ClassDB::bind_method(D_METHOD("get_kid", "jwt"), &JWT::get_kid);
	ClassDB::bind_method(D_METHOD("get_signature", "jwt"), &JWT::get_signature);
	ClassDB::bind_method(D_METHOD("get_claim", "jwt", "claim"), &JWT::get_claim);
	ClassDB::bind_method(D_METHOD("has_claim", "jwt", "claim"), &JWT::has_claim);
	ClassDB::bind_method(D_METHOD("is_expired", "jwt"), &JWT::is_expired);
	ClassDB::bind_method(D_METHOD("parse", "jwt"), &JWT::parse);
	ClassDB::bind_method(D_METHOD("validate", "jwt", "key"), &JWT::validate);
	ClassDB::bind_method(D_METHOD("validate_any", "jwt", "keys"), &JWT::validate_any);
	ClassDB::bind_method(D_METHOD("validate_with_map", "jwt", "key_map"), &JWT::validate_with_map);
	ClassDB::bind_method(D_METHOD("validate_signature_hs256", "jwt", "secret"), &JWT::validate_signature_hs256);
	ClassDB::bind_method(D_METHOD("validate_signature_rs256", "jwt", "key"), &JWT::validate_signature_rs256);
	ClassDB::bind_method(D_METHOD("validate_diagnostic", "jwt", "key"), &JWT::validate_diagnostic);
	ClassDB::bind_method(D_METHOD("validate_claims", "jwt", "expected_claims"), &JWT::validate_claims);
	ClassDB::bind_method(D_METHOD("validate_claims_diagnostic", "jwt", "expected_claims"), &JWT::validate_claims_diagnostic);
	ClassDB::bind_method(D_METHOD("validate_header_claims", "jwt", "expected_claims"), &JWT::validate_header_claims);
	ClassDB::bind_method(D_METHOD("validate_timing", "jwt", "leeway_seconds"), &JWT::validate_timing, DEFVAL(0.0));
	ClassDB::bind_method(D_METHOD("revoke_jti", "jti"), &JWT::revoke_jti);
	ClassDB::bind_method(D_METHOD("is_revoked", "jti"), &JWT::is_revoked);
	ClassDB::bind_method(D_METHOD("clear_revoked"), &JWT::clear_revoked);
}

JWT::JWT() {
	if (!singleton) {
		singleton = this;
	}
}

JWT::~JWT() {
	if (singleton == this) {
		singleton = nullptr;
	}
}

// ----------------------------------------------------------------- JWTBuilder

Ref<JWTBuilder> JWTBuilder::set_algorithm(const String &p_alg) {
	algorithm = p_alg;
	return Ref<JWTBuilder>(this);
}

Ref<JWTBuilder> JWTBuilder::set_issuer(const String &p_iss) {
	return add_claim("iss", p_iss);
}

Ref<JWTBuilder> JWTBuilder::set_subject(const String &p_sub) {
	return add_claim("sub", p_sub);
}

Ref<JWTBuilder> JWTBuilder::set_audience(const String &p_aud) {
	return add_claim("aud", p_aud);
}

Ref<JWTBuilder> JWTBuilder::set_jwt_id(const String &p_jti) {
	return add_claim("jti", p_jti);
}

Ref<JWTBuilder> JWTBuilder::set_expiration(double p_seconds_from_now) {
	expiration_seconds = p_seconds_from_now;
	has_expiration = true;
	return Ref<JWTBuilder>(this);
}

Ref<JWTBuilder> JWTBuilder::add_claim(const String &p_key, const Variant &p_value) {
	claims[p_key] = p_value;
	return Ref<JWTBuilder>(this);
}

String JWTBuilder::sign(const Variant &p_key) {
	Dictionary header;
	header["alg"] = algorithm;
	Dictionary payload = claims.duplicate();
	if (has_expiration) {
		payload["exp"] = Math::floor(OS::get_singleton()->get_unix_time() + expiration_seconds);
	}
	return JWT::create_token(header, payload, p_key);
}

void JWTBuilder::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_algorithm", "alg"), &JWTBuilder::set_algorithm);
	ClassDB::bind_method(D_METHOD("set_issuer", "iss"), &JWTBuilder::set_issuer);
	ClassDB::bind_method(D_METHOD("set_subject", "sub"), &JWTBuilder::set_subject);
	ClassDB::bind_method(D_METHOD("set_audience", "aud"), &JWTBuilder::set_audience);
	ClassDB::bind_method(D_METHOD("set_jwt_id", "jti"), &JWTBuilder::set_jwt_id);
	ClassDB::bind_method(D_METHOD("set_expiration", "seconds_from_now"), &JWTBuilder::set_expiration);
	ClassDB::bind_method(D_METHOD("add_claim", "key", "val"), &JWTBuilder::add_claim);
	ClassDB::bind_method(D_METHOD("sign", "key"), &JWTBuilder::sign);
}
