/**************************************************************************/
/*  post_process_overrides.h                                              */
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

#include "core/io/resource.h"

// One effect of a post-processing profile (like a "volume override" in other engines).
// Every override has an on/off switch and an intensity. An intensity of 0 means "no effect".
class PostProcessOverride : public Resource {
	GDCLASS(PostProcessOverride, Resource);

	bool active = true;
	float intensity = 0.0f;

protected:
	static void _bind_methods();

public:
	void set_active(bool p_active);
	bool is_active() const;

	void set_intensity(float p_intensity);
	float get_intensity() const;
};

class PostProcessVignette : public PostProcessOverride {
	GDCLASS(PostProcessVignette, PostProcessOverride);

	float smoothness = 0.4f;
	float roundness = 1.0f;
	Color color = Color(0, 0, 0, 1);

protected:
	static void _bind_methods();

public:
	void set_smoothness(float p_smoothness);
	float get_smoothness() const;
	void set_roundness(float p_roundness);
	float get_roundness() const;
	void set_color(const Color &p_color);
	Color get_color() const;

	PostProcessVignette();
};

class PostProcessChromaticAberration : public PostProcessOverride {
	GDCLASS(PostProcessChromaticAberration, PostProcessOverride);

protected:
	static void _bind_methods();

public:
	PostProcessChromaticAberration();
};

class PostProcessFilmGrain : public PostProcessOverride {
	GDCLASS(PostProcessFilmGrain, PostProcessOverride);

	float size = 1.0f;
	float response = 0.8f;

protected:
	static void _bind_methods();

public:
	void set_size(float p_size);
	float get_size() const;
	void set_response(float p_response);
	float get_response() const;

	PostProcessFilmGrain();
};
