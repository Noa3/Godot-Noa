/**************************************************************************/
/*  post_process_profile.h                                                */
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

#include "post_process_overrides.h"

#include "core/variant/typed_array.h"

// A set of post-processing overrides (at most one per class), saved as a resource.
class PostProcessProfile : public Resource {
	GDCLASS(PostProcessProfile, Resource);

	TypedArray<PostProcessOverride> overrides;

	void _overrides_changed();

protected:
	static void _bind_methods();

public:
	void set_overrides(const TypedArray<PostProcessOverride> &p_overrides);
	TypedArray<PostProcessOverride> get_overrides() const;

	void add_override(const Ref<PostProcessOverride> &p_override);
	void remove_override(const Ref<PostProcessOverride> &p_override);
	Ref<PostProcessOverride> get_override(const StringName &p_class_name) const;

	// Sets every override to its neutral state (class defaults, intensity 0), creating missing ones.
	void reset_to_neutral();
	// Moves this profile towards p_other by p_weight (0..1). Overrides that are not active in p_other are skipped.
	void blend_towards(const Ref<PostProcessProfile> &p_other, float p_weight);

	// Lerps numeric, colour and vector values; anything else switches at weight 0.5.
	static Variant blend_values(const Variant &p_from, const Variant &p_to, float p_weight);

	~PostProcessProfile();
};
