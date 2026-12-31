/**************************************************************************/
/*  test_jwttool.h                                                        */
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

#include "../jwt.h"

#include "core/crypto/crypto.h"
#include "core/os/os.h"
#include "tests/test_macros.h"

// Written from the documented behaviour of JWT, JWTBuilder and DecodedJWT
// (doc_classes/*.xml), RFC 7519 (JWT) and RFC 7515/7518 (JWS, HS256/RS256).
namespace TestJwtTool {

// The widely used HS256 example: secret "your-256-bit-secret".
static const char *EXAMPLE_TOKEN = "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJzdWIiOiIxMjM0NTY3ODkwIiwibmFtZSI6IkpvaG4gRG9lIiwiaWF0IjoxNTE2MjM5MDIyfQ.SflKxwRJSMeKKF2QT4fwpMeJf36POk6yJV_adQssw5c";

static String b64(const String &p_text) {
	JWT jwt;
	return jwt.base64url_encode(p_text);
}

static String make_unsigned(const String &p_header, const String &p_payload, const String &p_signature = "") {
	return b64(p_header) + "." + b64(p_payload) + "." + p_signature;
}

TEST_CASE("[Modules][JWT] base64url") {
	JWT jwt;
	CHECK(jwt.base64url_encode("") == "");
	CHECK(jwt.base64url_encode("f") == "Zg");
	CHECK(jwt.base64url_encode("fo") == "Zm8");
	CHECK(jwt.base64url_encode("foo") == "Zm9v");
	CHECK(jwt.base64url_encode("foob") == "Zm9vYg");
	CHECK(jwt.base64url_encode(">>>???") == "Pj4-Pz8_");
	CHECK(jwt.base64url_decode("Zm9vYg") == "foob");
	CHECK(jwt.base64url_decode("Zm9vYg==") == "foob"); // padding is tolerated
	CHECK(jwt.base64url_decode("Pj4-Pz8_") == ">>>???");
	CHECK(jwt.base64url_decode(jwt.base64url_encode(String::utf8("äöü€😀"))) == String::utf8("äöü€😀"));
	// bad input gives an empty string, never garbage
	CHECK(jwt.base64url_decode("Zm9vY").is_empty()); // length % 4 == 1
	CHECK(jwt.base64url_decode("Zm9+Yg").is_empty()); // "+" is not URL safe
	CHECK(jwt.base64url_decode("Zm 9v").is_empty());
	CHECK(jwt.base64url_decode("Zh").is_empty()); // stray bits
}

TEST_CASE("[Modules][JWT] HS256: known token and round trip") {
	JWT jwt;
	CHECK(jwt.validate(EXAMPLE_TOKEN, "your-256-bit-secret"));
	CHECK(jwt.validate_signature_hs256(EXAMPLE_TOKEN, "your-256-bit-secret"));
	CHECK(!jwt.validate(EXAMPLE_TOKEN, "wrong secret"));
	CHECK(!jwt.validate(EXAMPLE_TOKEN, ""));
	CHECK(jwt.get_algorithm(EXAMPLE_TOKEN) == "HS256");
	CHECK(String(jwt.get_claim(EXAMPLE_TOKEN, "name")) == "John Doe");
	CHECK(jwt.has_claim(EXAMPLE_TOKEN, "sub"));
	CHECK(!jwt.has_claim(EXAMPLE_TOKEN, "exp"));
	CHECK(!jwt.is_expired(EXAMPLE_TOKEN));

	Dictionary header;
	header["alg"] = "HS256";
	header["typ"] = "JWT";
	Dictionary payload;
	payload["sub"] = "1234567890";
	payload["name"] = "John Doe";
	payload["iat"] = 1516239022;
	CHECK(jwt.create_jwt_hs256(header, payload, "your-256-bit-secret") == EXAMPLE_TOKEN);
	CHECK(jwt.create_jwt(header, payload, "your-256-bit-secret") == EXAMPLE_TOKEN);

	// a header without alg/typ is filled in
	const String made = jwt.create_jwt(Dictionary(), payload, "your-256-bit-secret");
	CHECK(jwt.get_algorithm(made) == "HS256");
	CHECK(jwt.validate(made, "your-256-bit-secret"));
	CHECK(String(jwt.get_header(made)["typ"]) == "JWT");

	// non-ASCII and nested payloads survive
	Dictionary rich;
	rich["name"] = String::utf8("Jörg 😀");
	rich["roles"] = Array({ "a", "b" });
	rich["meta"] = Dictionary();
	const String token = jwt.create_jwt_hs256(Dictionary(), rich, "k");
	CHECK(String(jwt.decode(token)["name"]) == String::utf8("Jörg 😀"));
	CHECK(Array(jwt.decode(token)["roles"]).size() == 2);
}

TEST_CASE("[Modules][JWT] tampering and malformed tokens are rejected") {
	JWT jwt;
	const String good = EXAMPLE_TOKEN;
	const Vector<String> parts = good.split(".");
	REQUIRE(parts.size() == 3);

	// changed payload with the old signature
	CHECK(!jwt.validate(parts[0] + "." + b64("{\"sub\":\"admin\"}") + "." + parts[2], "your-256-bit-secret"));
	// changed header with the old signature
	CHECK(!jwt.validate(b64("{\"alg\":\"HS256\",\"typ\":\"X\"}") + "." + parts[1] + "." + parts[2], "your-256-bit-secret"));
	// last character of the signature changed, truncated, extended
	CHECK(!jwt.validate(good.substr(0, good.length() - 1) + "d", "your-256-bit-secret"));
	CHECK(!jwt.validate(good.substr(0, good.length() - 2), "your-256-bit-secret"));
	CHECK(!jwt.validate(good + "A", "your-256-bit-secret"));

	const char *malformed[] = { "", " ", ".", "..", "a.b", "a.b.c.d", "....", "not a token", "###.###.###" };
	for (const char *text : malformed) {
		CHECK(!jwt.validate(text, "your-256-bit-secret"));
		CHECK(jwt.decode(text).is_empty());
		CHECK(jwt.get_header(text).is_empty());
		CHECK(jwt.get_algorithm(text).is_empty());
		CHECK(jwt.is_expired(text));
		CHECK(!jwt.validate_timing(text));
		CHECK(!jwt.has_claim(text, "sub"));
	}

	// header or payload that is not a JSON object
	CHECK(!jwt.validate("e30.e30.", "k")); // structurally fine, but unsigned
	CHECK(!jwt.validate(make_unsigned("[1]", "{}", "AAAA"), "k"));
	CHECK(!jwt.validate(make_unsigned("{}", "\"text\"", "AAAA"), "k"));
	CHECK(!jwt.validate(make_unsigned("{broken", "{}", "AAAA"), "k"));

	// surrounding whitespace is tolerated, inner whitespace is not
	CHECK(jwt.validate(String("  ") + good + "\n", "your-256-bit-secret"));
	CHECK(!jwt.validate(parts[0] + " ." + parts[1] + "." + parts[2], "your-256-bit-secret"));

	// very large input is refused quickly
	String huge;
	for (int i = 0; i < 300000; i++) {
		huge += "A";
	}
	CHECK(!jwt.validate(huge + "." + huge + "." + huge, "k"));
}

TEST_CASE("[Modules][JWT] algorithm none and algorithm confusion are refused") {
	JWT jwt;
	const String secret = "your-256-bit-secret";

	// "none" in every spelling, with and without a signature
	const char *names[] = { "none", "None", "NONE", "nOnE", "", "hs256", "HS512", "RS512", "ES256", "HS256 " };
	for (const char *name : names) {
		const String header = String("{\"alg\":\"") + name + "\",\"typ\":\"JWT\"}";
		CHECK(!jwt.validate(make_unsigned(header, "{\"sub\":\"admin\"}"), secret));
		CHECK(!jwt.validate(make_unsigned(header, "{\"sub\":\"admin\"}", "AAAA"), secret));
		CHECK(!jwt.validate_any(make_unsigned(header, "{\"sub\":\"admin\"}"), Array({ secret })));
	}
	// header without alg, or with a non-string alg
	CHECK(!jwt.validate(make_unsigned("{\"typ\":\"JWT\"}", "{}", "AAAA"), secret));
	CHECK(!jwt.validate(make_unsigned("{\"alg\":null}", "{}", "AAAA"), secret));
	CHECK(!jwt.validate(make_unsigned("{\"alg\":5}", "{}", "AAAA"), secret));

	// a correctly signed HS256 token is not accepted with the wrong kind of key
	Ref<Crypto> crypto = Ref<Crypto>(Crypto::create());
	REQUIRE(crypto.is_valid());
	Ref<CryptoKey> key = crypto->generate_rsa(1024);
	REQUIRE(key.is_valid());
	CHECK(!jwt.validate(EXAMPLE_TOKEN, key));
	CHECK(!jwt.validate(EXAMPLE_TOKEN, Variant()));
	CHECK(!jwt.validate(EXAMPLE_TOKEN, 5));
	CHECK(!jwt.validate(EXAMPLE_TOKEN, Array()));

	// the public key text used as an HMAC secret (classic RS256 -> HS256 attack)
	const String public_text = key->save_to_string(true);
	Dictionary header;
	header["alg"] = "HS256";
	const String forged = jwt.create_jwt_hs256(header, Dictionary(), public_text);
	CHECK(!jwt.validate(forged, key));
	// and an RS256 token never validates against a plain string
	const String rs = jwt.create_jwt_rs256(Dictionary(), Dictionary(), key);
	CHECK(!rs.is_empty());
	CHECK(!jwt.validate(rs, public_text));
	CHECK(!jwt.validate(rs, "secret"));

	// creating a token with "none" or an unsupported algorithm is refused
	Dictionary none_header;
	none_header["alg"] = "none";
	ERR_PRINT_OFF;
	CHECK(jwt.create_jwt(none_header, Dictionary(), "secret").is_empty());
	CHECK(jwt.create_jwt(Dictionary(), Dictionary(), Variant()).is_empty());
	CHECK(jwt.create_jwt(Dictionary(), Dictionary(), "").is_empty());
	Dictionary mismatch;
	mismatch["alg"] = "RS256";
	CHECK(jwt.create_jwt(mismatch, Dictionary(), "secret").is_empty());
	Ref<JWTBuilder> none_builder;
	none_builder.instantiate();
	CHECK(none_builder->set_algorithm("none")->sign("secret").is_empty());
	ERR_PRINT_ON;
}

TEST_CASE("[Modules][JWT] RS256 round trip") {
	JWT jwt;
	Ref<Crypto> crypto = Ref<Crypto>(Crypto::create());
	REQUIRE(crypto.is_valid());
	Ref<CryptoKey> key = crypto->generate_rsa(1024);
	REQUIRE(key.is_valid());
	Ref<CryptoKey> other = crypto->generate_rsa(1024);
	Ref<CryptoKey> public_key = Ref<CryptoKey>(CryptoKey::create());
	REQUIRE(public_key->load_from_string(key->save_to_string(true), true) == OK);

	Dictionary payload;
	payload["sub"] = "u1";
	const String token = jwt.create_jwt_rs256(Dictionary(), payload, key);
	REQUIRE(!token.is_empty());
	CHECK(jwt.get_algorithm(token) == "RS256");
	CHECK(jwt.validate(token, key));
	CHECK(jwt.validate(token, public_key));
	CHECK(jwt.validate_signature_rs256(token, public_key));
	CHECK(!jwt.validate(token, other));
	CHECK(!jwt.validate_signature_rs256(token, Ref<CryptoKey>()));

	// tampered payload
	const Vector<String> parts = token.split(".");
	CHECK(!jwt.validate(parts[0] + "." + b64("{\"sub\":\"admin\"}") + "." + parts[2], public_key));
	// a public-only key cannot sign
	ERR_PRINT_OFF;
	CHECK(jwt.create_jwt_rs256(Dictionary(), payload, public_key).is_empty());
	ERR_PRINT_ON;
}

TEST_CASE("[Modules][JWT] key lists, key maps and diagnostics") {
	JWT jwt;
	Dictionary header;
	header["kid"] = "k2";
	const String token = jwt.create_jwt_hs256(header, Dictionary(), "two");

	CHECK(jwt.get_kid(token) == "k2");
	CHECK(jwt.validate_any(token, Array({ "one", "two" })));
	CHECK(!jwt.validate_any(token, Array({ "one", "three" })));
	CHECK(!jwt.validate_any(token, Array()));

	Dictionary map;
	map["k1"] = "one";
	map["k2"] = "two";
	CHECK(jwt.validate_with_map(token, map));
	map["k2"] = "wrong";
	CHECK(!jwt.validate_with_map(token, map));
	CHECK(!jwt.validate_with_map(token, Dictionary()));
	// without a kid no key is tried
	CHECK(!jwt.validate_with_map(EXAMPLE_TOKEN, Dictionary({ { "k", "your-256-bit-secret" } })));

	Dictionary good = jwt.validate_diagnostic(token, "two");
	CHECK(bool(good["valid"]));
	CHECK(String(good["error"]).is_empty());
	CHECK(String(good["algorithm"]) == "HS256");
	Dictionary bad = jwt.validate_diagnostic(token, "nope");
	CHECK(!bool(bad["valid"]));
	CHECK(!String(bad["error"]).is_empty());
	CHECK(!bool(jwt.validate_diagnostic("garbage", "x")["valid"]));
}

TEST_CASE("[Modules][JWT] claims, timing and revocation") {
	JWT jwt;
	const double now = OS::get_singleton()->get_unix_time();
	Dictionary payload;
	payload["iss"] = "auth";
	payload["admin"] = true;
	payload["level"] = 3;
	payload["aud"] = Array({ "web", "api" });
	payload["exp"] = now + 100;
	payload["nbf"] = now - 100;
	payload["jti"] = "id-1";
	const String token = jwt.create_jwt_hs256(Dictionary(), payload, "s");

	Dictionary expected;
	expected["iss"] = "auth";
	expected["level"] = 3;
	expected["admin"] = true;
	expected["aud"] = "api"; // a list that contains the value matches
	CHECK(jwt.validate_claims(token, expected));
	expected["iss"] = "other";
	expected["missing"] = 1;
	const PackedStringArray failed = jwt.validate_claims_diagnostic(token, expected);
	CHECK(failed.size() == 2);
	CHECK(failed.has("iss"));
	CHECK(failed.has("missing"));
	CHECK(!jwt.validate_claims(token, expected));
	CHECK(jwt.validate_claims(token, Dictionary())); // nothing expected
	CHECK(!jwt.validate_claims("garbage", Dictionary({ { "a", 1 } })));
	CHECK(jwt.validate_claims_diagnostic("garbage", Dictionary({ { "a", 1 } })).size() == 1);

	CHECK(jwt.validate_header_claims(token, Dictionary({ { "alg", "HS256" }, { "typ", "JWT" } })));
	CHECK(!jwt.validate_header_claims(token, Dictionary({ { "alg", "RS256" } })));

	CHECK(jwt.validate_timing(token));
	CHECK(!jwt.is_expired(token));

	const String expired = jwt.create_jwt_hs256(Dictionary(), Dictionary({ { "exp", now - 10 } }), "s");
	CHECK(jwt.is_expired(expired));
	CHECK(!jwt.validate_timing(expired));
	CHECK(jwt.validate_timing(expired, 60.0));
	CHECK(!jwt.validate_timing(expired, -60.0)); // a negative leeway counts as none
	const String early = jwt.create_jwt_hs256(Dictionary(), Dictionary({ { "nbf", now + 50 } }), "s");
	CHECK(!jwt.validate_timing(early));
	CHECK(jwt.validate_timing(early, 120.0));
	const String odd = jwt.create_jwt_hs256(Dictionary(), Dictionary({ { "exp", "tomorrow" } }), "s");
	CHECK(!jwt.validate_timing(odd));
	CHECK(jwt.is_expired(odd));

	const String timed = jwt.create_jwt_timed(Dictionary(), Dictionary(), "s", 30);
	CHECK(!jwt.is_expired(timed));
	CHECK(double(jwt.get_claim(timed, "exp")) > now);

	CHECK(jwt.validate(token, "s"));
	CHECK(!jwt.is_revoked("id-1"));
	jwt.revoke_jti("id-1");
	CHECK(jwt.is_revoked("id-1"));
	CHECK(!jwt.validate(token, "s"));
	CHECK(!bool(jwt.validate_diagnostic(token, "s")["valid"]));
	jwt.clear_revoked();
	CHECK(!jwt.is_revoked("id-1"));
	CHECK(jwt.validate(token, "s"));
}

TEST_CASE("[Modules][JWT] DecodedJWT") {
	JWT jwt;
	Dictionary header;
	header["kid"] = "key-1";
	Dictionary payload;
	payload["iss"] = "me";
	payload["sub"] = "you";
	payload["jti"] = "j";
	payload["aud"] = "everyone";
	payload["exp"] = 4102444800.0; // year 2100
	payload["nbf"] = 100;
	payload["iat"] = 200;
	payload["n"] = 42;
	payload["flag"] = true;
	payload["list"] = Array({ 1, 2 });
	payload["obj"] = Dictionary({ { "a", 1 } });
	payload["text"] = "7";
	const String token = jwt.create_jwt_hs256(header, payload, "s");

	Ref<DecodedJWT> decoded = jwt.parse(token);
	REQUIRE(decoded.is_valid());
	CHECK(decoded->get_algorithm() == "HS256");
	CHECK(decoded->get_kid() == "key-1");
	CHECK(decoded->has_header_claim("kid"));
	CHECK(!decoded->has_header_claim("nope"));
	CHECK(decoded->get_header_claim_as_string("typ") == "JWT");
	CHECK(decoded->get_signature() == jwt.get_signature(token));
	CHECK(decoded->get_issuer() == "me");
	CHECK(decoded->get_subject() == "you");
	CHECK(decoded->get_jwt_id() == "j");
	CHECK(String(decoded->get_audience()) == "everyone");
	CHECK(decoded->get_expiration_time() == doctest::Approx(4102444800.0));
	CHECK(decoded->get_not_before() == doctest::Approx(100));
	CHECK(decoded->get_issued_at() == doctest::Approx(200));
	CHECK(!decoded->is_expired());
	CHECK(decoded->get_claim_as_int("n") == 42);
	CHECK(decoded->get_claim_as_int("text") == 7);
	CHECK(decoded->get_claim_as_int("missing") == 0);
	CHECK(decoded->get_claim_as_bool("flag"));
	CHECK(!decoded->get_claim_as_bool("missing"));
	CHECK(decoded->get_claim_as_array("list").size() == 2);
	CHECK(decoded->get_claim_as_array("n").is_empty());
	CHECK(decoded->get_claim_as_dictionary("obj").size() == 1);
	CHECK(decoded->get_claim_as_dictionary("list").is_empty());
	CHECK(decoded->get_claim_as_string("missing").is_empty());
	CHECK(decoded->get_claim("missing").get_type() == Variant::NIL);

	Ref<DecodedJWT> broken = jwt.parse("garbage");
	REQUIRE(broken.is_valid());
	CHECK(broken->get_payload().is_empty());
	CHECK(broken->get_expiration_time() == 0.0);
	CHECK(!broken->is_expired());
}

TEST_CASE("[Modules][JWT] JWTBuilder") {
	JWT jwt;
	Ref<JWTBuilder> builder;
	builder.instantiate();
	Ref<JWTBuilder> chained = builder->set_issuer("auth.local")->set_subject("admin")->set_audience("web")->set_jwt_id("x1")->add_claim("role", "root")->set_expiration(60);
	CHECK(chained == builder);
	const String token = builder->sign("my_secret");
	REQUIRE(!token.is_empty());
	CHECK(jwt.validate(token, "my_secret"));
	CHECK(jwt.get_algorithm(token) == "HS256");
	CHECK(String(jwt.get_claim(token, "iss")) == "auth.local");
	CHECK(String(jwt.get_claim(token, "role")) == "root");
	CHECK(!jwt.is_expired(token));
	CHECK(jwt.validate_timing(token));
	// whole numbers are written as integers
	CHECK(!String(JWT().base64url_decode(token.split(".")[1])).contains(".0"));

	Ref<JWTBuilder> expiring;
	expiring.instantiate();
	expiring->set_expiration(-5);
	CHECK(jwt.is_expired(expiring->sign("my_secret")));

	// no expiry unless asked for
	Ref<JWTBuilder> plain;
	plain.instantiate();
	CHECK(!jwt.has_claim(plain->sign("k"), "exp"));
}

} // namespace TestJwtTool
