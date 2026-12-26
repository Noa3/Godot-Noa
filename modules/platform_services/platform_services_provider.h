/**************************************************************************/
/*  platform_services_provider.h                                          */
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

#include "core/object/gdvirtual.gen.h"
#include "core/object/ref_counted.h"
#include "core/variant/typed_array.h"

// The place where a platform port (a console port, a store, a game's own backend) plugs into the generic platform services.
// The engine itself talks to no service. Every virtual has a harmless meaning when it is not overridden (see the base
// implementations in platform_services_provider.cpp), so a provider only implements what its platform has.
// All calls happen on the main thread and must not block: start the work, return, and report the result through the
// PlatformServices.notify_* methods.
class PlatformServicesProvider : public RefCounted {
	GDCLASS(PlatformServicesProvider, RefCounted);

protected:
	static void _bind_methods();

	GDVIRTUAL0RC(String, _get_provider_name)
	GDVIRTUAL0RC(PackedStringArray, _get_capabilities)
	GDVIRTUAL0(_initialize)
	GDVIRTUAL0(_shutdown)

	// Users.
	GDVIRTUAL0RC(TypedArray<Dictionary>, _get_users)
	GDVIRTUAL1(_request_sign_in, bool)
	GDVIRTUAL1(_request_user_switch, int)

	// Save data.
	GDVIRTUAL0RC(Dictionary, _get_save_limits)

	// Achievements.
	GDVIRTUAL1RC(TypedArray<Dictionary>, _get_achievements, String)
	GDVIRTUAL3(_set_achievement_progress, String, String, float)

	// Presence.
	GDVIRTUAL3(_set_presence, String, String, Dictionary)

	// On-screen keyboard.
	GDVIRTUAL1(_request_text_input, Dictionary)

	// Language, age and permissions.
	GDVIRTUAL0RC(PackedStringArray, _get_preferred_languages)
	GDVIRTUAL1RC(Dictionary, _get_content_restrictions, String)
	GDVIRTUAL2RC(int, _check_permission, String, String)
	GDVIRTUAL0RC(Rect2, _get_safe_area)

public:
	virtual String get_provider_name() const;
	virtual PackedStringArray get_capabilities() const;
	virtual void initialize();
	virtual void shutdown();

	virtual bool provides_users() const { return GDVIRTUAL_IS_OVERRIDDEN(_get_users); }
	virtual bool provides_achievements() const { return GDVIRTUAL_IS_OVERRIDDEN(_get_achievements); }
	virtual TypedArray<Dictionary> get_users() const;
	virtual bool request_sign_in(bool p_interactive); // Returns false when the provider does not implement it.
	virtual bool request_user_switch(int p_controller); // Returns false when the provider does not implement it.

	virtual Dictionary get_save_limits() const;

	virtual TypedArray<Dictionary> get_achievements(const String &p_user_id) const;
	virtual bool set_achievement_progress(const String &p_user_id, const String &p_achievement, float p_percent); // Returns false when the provider does not implement it.

	virtual bool set_presence(const String &p_user_id, const String &p_status, const Dictionary &p_data); // Returns false when the provider does not implement it.

	virtual bool request_text_input(const Dictionary &p_request); // Returns false when the provider does not implement it.

	virtual PackedStringArray get_preferred_languages() const;
	virtual Dictionary get_content_restrictions(const String &p_user_id) const;

	// Safe area as fractions of the window (position and size, 0 to 1). The default is the whole window.
	virtual Rect2 get_safe_area() const;
	virtual int check_permission(const String &p_user_id, const String &p_permission) const;
};
