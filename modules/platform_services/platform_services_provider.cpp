/**************************************************************************/
/*  platform_services_provider.cpp                                        */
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

#include "platform_services_provider.h"

#include "core/object/class_db.h"
#include "core/os/os.h"

void PlatformServicesProvider::_bind_methods() {
	GDVIRTUAL_BIND(_get_provider_name);
	GDVIRTUAL_BIND(_get_capabilities);
	GDVIRTUAL_BIND(_initialize);
	GDVIRTUAL_BIND(_shutdown);
	GDVIRTUAL_BIND(_get_users);
	GDVIRTUAL_BIND(_request_sign_in, "interactive");
	GDVIRTUAL_BIND(_request_user_switch, "controller");
	GDVIRTUAL_BIND(_get_save_limits);
	GDVIRTUAL_BIND(_get_achievements, "user_id");
	GDVIRTUAL_BIND(_set_achievement_progress, "user_id", "achievement", "percent");
	GDVIRTUAL_BIND(_set_presence, "user_id", "status", "data");
	GDVIRTUAL_BIND(_request_text_input, "request");
	GDVIRTUAL_BIND(_get_preferred_languages);
	GDVIRTUAL_BIND(_get_content_restrictions, "user_id");
	GDVIRTUAL_BIND(_check_permission, "user_id", "permission");
	GDVIRTUAL_BIND(_get_safe_area);
}

String PlatformServicesProvider::get_provider_name() const {
	String ret;
	if (GDVIRTUAL_CALL(_get_provider_name, ret)) {
		return ret;
	}
	return "Unnamed provider";
}

PackedStringArray PlatformServicesProvider::get_capabilities() const {
	PackedStringArray ret;
	GDVIRTUAL_CALL(_get_capabilities, ret);
	return ret;
}

void PlatformServicesProvider::initialize() {
	GDVIRTUAL_CALL(_initialize);
}

void PlatformServicesProvider::shutdown() {
	GDVIRTUAL_CALL(_shutdown);
}

TypedArray<Dictionary> PlatformServicesProvider::get_users() const {
	TypedArray<Dictionary> ret;
	GDVIRTUAL_CALL(_get_users, ret);
	return ret;
}

bool PlatformServicesProvider::request_sign_in(bool p_interactive) {
	return GDVIRTUAL_CALL(_request_sign_in, p_interactive);
}

bool PlatformServicesProvider::request_user_switch(int p_controller) {
	return GDVIRTUAL_CALL(_request_user_switch, p_controller);
}

Dictionary PlatformServicesProvider::get_save_limits() const {
	Dictionary ret;
	GDVIRTUAL_CALL(_get_save_limits, ret);
	return ret;
}

TypedArray<Dictionary> PlatformServicesProvider::get_achievements(const String &p_user_id) const {
	TypedArray<Dictionary> ret;
	GDVIRTUAL_CALL(_get_achievements, p_user_id, ret);
	return ret;
}

bool PlatformServicesProvider::set_achievement_progress(const String &p_user_id, const String &p_achievement, float p_percent) {
	return GDVIRTUAL_CALL(_set_achievement_progress, p_user_id, p_achievement, p_percent);
}

bool PlatformServicesProvider::set_presence(const String &p_user_id, const String &p_status, const Dictionary &p_data) {
	return GDVIRTUAL_CALL(_set_presence, p_user_id, p_status, p_data);
}

bool PlatformServicesProvider::request_text_input(const Dictionary &p_request) {
	return GDVIRTUAL_CALL(_request_text_input, p_request);
}

PackedStringArray PlatformServicesProvider::get_preferred_languages() const {
	PackedStringArray ret;
	if (GDVIRTUAL_CALL(_get_preferred_languages, ret) && !ret.is_empty()) {
		return ret;
	}
	return OS::get_singleton()->get_preferred_locales();
}

Dictionary PlatformServicesProvider::get_content_restrictions(const String &p_user_id) const {
	Dictionary ret;
	if (GDVIRTUAL_CALL(_get_content_restrictions, p_user_id, ret)) {
		return ret;
	}
	return Dictionary(); // Empty means: nothing is restricted and nothing is known.
}

int PlatformServicesProvider::check_permission(const String &p_user_id, const String &p_permission) const {
	int ret = 0;
	if (GDVIRTUAL_CALL(_check_permission, p_user_id, p_permission, ret)) {
		return ret;
	}
	return 0; // PlatformServices::PERMISSION_ALLOWED.
}

Rect2 PlatformServicesProvider::get_safe_area() const {
	Rect2 ret;
	if (GDVIRTUAL_CALL(_get_safe_area, ret) && ret.has_area()) {
		return ret;
	}
	return Rect2(0, 0, 1, 1);
}
