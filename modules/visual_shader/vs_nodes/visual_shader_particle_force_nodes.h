/**************************************************************************/
/*  visual_shader_particle_force_nodes.h                                  */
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

#include "../visual_shader.h"

// Building blocks for the process function of particle shaders. Each force node gives a vector that is meant to be
// multiplied by DELTA and added to the velocity.

class VisualShaderNodeParticleForce : public VisualShaderNode {
	GDCLASS(VisualShaderNodeParticleForce, VisualShaderNode);

protected:
	struct InputSpec {
		const char *name;
		PortType type;
	};

	String caption;
	Vector<InputSpec> inputs;

	static void _bind_methods() {}

	void _add_input(const char *p_name, PortType p_type, const Variant &p_default);
	String _in(int p_index, const String *p_input_vars) const;

public:
	virtual String get_caption() const override { return caption; }

	virtual int get_input_port_count() const override { return inputs.size(); }
	virtual PortType get_input_port_type(int p_port) const override;
	virtual String get_input_port_name(int p_port) const override;

	virtual int get_output_port_count() const override { return 1; }
	virtual PortType get_output_port_type(int p_port) const override { return PORT_TYPE_VECTOR_3D; }
	virtual String get_output_port_name(int p_port) const override { return "force"; }
	virtual bool has_output_port_preview(int p_port) const override { return false; }

	virtual Category get_category() const override { return CATEGORY_PARTICLE; }
	virtual bool is_available(Shader::Mode p_mode, VisualShader::Type p_type) const override { return p_mode == Shader::MODE_PARTICLES; }

	VisualShaderNodeParticleForce() { simple_decl = false; }
};

// Smooth swirling push from a 3D noise field (curl noise: it never gathers particles in one spot, like smoke).
class VisualShaderNodeParticleTurbulence : public VisualShaderNodeParticleForce {
	GDCLASS(VisualShaderNodeParticleTurbulence, VisualShaderNodeParticleForce);

protected:
	static void _bind_methods() {}

public:
	virtual String generate_global_per_node(Shader::Mode p_mode, int p_id) const override;
	virtual String generate_code(Shader::Mode p_mode, VisualShader::Type p_type, int p_id, const String *p_input_vars, const String *p_output_vars, bool p_for_preview = false) const override;

	VisualShaderNodeParticleTurbulence();
};

// Slows the particle down in proportion to its speed (air or water resistance).
class VisualShaderNodeParticleDrag : public VisualShaderNodeParticleForce {
	GDCLASS(VisualShaderNodeParticleDrag, VisualShaderNodeParticleForce);

protected:
	static void _bind_methods() {}

public:
	virtual String generate_code(Shader::Mode p_mode, VisualShader::Type p_type, int p_id, const String *p_input_vars, const String *p_output_vars, bool p_for_preview = false) const override;

	VisualShaderNodeParticleDrag();
};

// Pushes the particle around an axis through the emitter (a whirl).
class VisualShaderNodeParticleVortex : public VisualShaderNodeParticleForce {
	GDCLASS(VisualShaderNodeParticleVortex, VisualShaderNodeParticleForce);

protected:
	static void _bind_methods() {}

public:
	virtual String generate_code(Shader::Mode p_mode, VisualShader::Type p_type, int p_id, const String *p_input_vars, const String *p_output_vars, bool p_for_preview = false) const override;

	VisualShaderNodeParticleVortex();
};

// Pulls the particle towards a point relative to the emitter.
class VisualShaderNodeParticleAttractPoint : public VisualShaderNodeParticleForce {
	GDCLASS(VisualShaderNodeParticleAttractPoint, VisualShaderNodeParticleForce);

protected:
	static void _bind_methods() {}

public:
	virtual String generate_code(Shader::Mode p_mode, VisualShader::Type p_type, int p_id, const String *p_input_vars, const String *p_output_vars, bool p_for_preview = false) const override;

	VisualShaderNodeParticleAttractPoint();
};

// Counts the particle's age. "age" runs from 0 (just born) to 1 (end of life) and is meant for curves and gradients;
// "alive" is true until the end of life and goes into the Active port of the output so the particle ends.
// Uses CUSTOM.y, so do not write Custom.y yourself when you use this node.
class VisualShaderNodeParticleAge : public VisualShaderNode {
	GDCLASS(VisualShaderNodeParticleAge, VisualShaderNode);

protected:
	static void _bind_methods() {}

public:
	virtual String get_caption() const override { return "ParticleAge"; }

	virtual int get_input_port_count() const override { return 0; }
	virtual PortType get_input_port_type(int p_port) const override { return PORT_TYPE_SCALAR; }
	virtual String get_input_port_name(int p_port) const override { return String(); }

	virtual int get_output_port_count() const override { return 2; }
	virtual PortType get_output_port_type(int p_port) const override { return p_port == 0 ? PORT_TYPE_SCALAR : PORT_TYPE_BOOLEAN; }
	virtual String get_output_port_name(int p_port) const override { return p_port == 0 ? "age" : "alive"; }
	virtual bool has_output_port_preview(int p_port) const override { return false; }

	virtual String generate_code(Shader::Mode p_mode, VisualShader::Type p_type, int p_id, const String *p_input_vars, const String *p_output_vars, bool p_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_PARTICLE; }
	virtual bool is_available(Shader::Mode p_mode, VisualShader::Type p_type) const override { return p_mode == Shader::MODE_PARTICLES; }

	VisualShaderNodeParticleAge() { simple_decl = false; }
};

// Colour, opacity and size over the life of a particle, from the age (0 to 1). Meant for the Color, Alpha and
// Scale ports of the process output.
class VisualShaderNodeParticleOverLife : public VisualShaderNodeParticleForce {
	GDCLASS(VisualShaderNodeParticleOverLife, VisualShaderNodeParticleForce);

protected:
	static void _bind_methods() {}

public:
	virtual int get_output_port_count() const override { return 3; }
	virtual PortType get_output_port_type(int p_port) const override { return p_port == 0 ? PORT_TYPE_VECTOR_3D : PORT_TYPE_SCALAR; }
	virtual String get_output_port_name(int p_port) const override;

	virtual String generate_code(Shader::Mode p_mode, VisualShader::Type p_type, int p_id, const String *p_input_vars, const String *p_output_vars, bool p_for_preview = false) const override;

	VisualShaderNodeParticleOverLife();
};
