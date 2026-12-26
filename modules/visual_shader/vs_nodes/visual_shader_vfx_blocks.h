/**************************************************************************/
/*  visual_shader_vfx_blocks.h                                            */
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

// Godot-Noa: blocks of Unity's VFX Graph as visual shader nodes for particle shaders.
//
// A VFX Graph block writes an attribute of the particle (position, velocity, alive ...). Here a block is a node that
// returns the value; wire it to the particle output. Ports that Unity fills from the particle itself (position, velocity)
// use the particle's own value while they are not connected.
class VisualShaderNodeVFXBlock : public VisualShaderNode {
	GDCLASS(VisualShaderNodeVFXBlock, VisualShaderNode);

public:
	struct PortDef {
		const char *name;
		PortType type;
		Variant default_value;
		const char *fallback; // Shader expression used while the port is not connected (may be empty).
	};

	struct BlockDef {
		String caption;
		Vector<PortDef> inputs;
		Vector<PortDef> outputs;
		String code; // {iN} input N, {oN} output N, {id} node id.
	};

protected:
	virtual const BlockDef &_get_def() const = 0;
	void _apply_defaults();
	static void _bind_methods() {}

public:
	virtual String get_caption() const override;
	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int p_port) const override;
	virtual String get_input_port_name(int p_port) const override;
	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int p_port) const override;
	virtual String get_output_port_name(int p_port) const override;
	virtual Category get_category() const override { return CATEGORY_PARTICLE; }
	virtual String generate_code(Shader::Mode p_mode, VisualShader::Type p_type, int p_id, const String *p_input_vars, const String *p_output_vars, bool p_for_preview = false) const override;
};

class VisualShaderNodeVFXSetPositionSphere : public VisualShaderNodeVFXBlock {
	GDCLASS(VisualShaderNodeVFXSetPositionSphere, VisualShaderNodeVFXBlock);

protected:
	virtual const BlockDef &_get_def() const override;

public:
	VisualShaderNodeVFXSetPositionSphere();
};

class VisualShaderNodeVFXSetPositionCone : public VisualShaderNodeVFXBlock {
	GDCLASS(VisualShaderNodeVFXSetPositionCone, VisualShaderNodeVFXBlock);

protected:
	virtual const BlockDef &_get_def() const override;

public:
	VisualShaderNodeVFXSetPositionCone();
};

class VisualShaderNodeVFXSetPositionBox : public VisualShaderNodeVFXBlock {
	GDCLASS(VisualShaderNodeVFXSetPositionBox, VisualShaderNodeVFXBlock);

protected:
	virtual const BlockDef &_get_def() const override;

public:
	VisualShaderNodeVFXSetPositionBox();
};

class VisualShaderNodeVFXSetPositionCircle : public VisualShaderNodeVFXBlock {
	GDCLASS(VisualShaderNodeVFXSetPositionCircle, VisualShaderNodeVFXBlock);

protected:
	virtual const BlockDef &_get_def() const override;

public:
	VisualShaderNodeVFXSetPositionCircle();
};

class VisualShaderNodeVFXVelocityFromDirectionSpeedSpherical : public VisualShaderNodeVFXBlock {
	GDCLASS(VisualShaderNodeVFXVelocityFromDirectionSpeedSpherical, VisualShaderNodeVFXBlock);

protected:
	virtual const BlockDef &_get_def() const override;

public:
	VisualShaderNodeVFXVelocityFromDirectionSpeedSpherical();
};

class VisualShaderNodeVFXConformToSphere : public VisualShaderNodeVFXBlock {
	GDCLASS(VisualShaderNodeVFXConformToSphere, VisualShaderNodeVFXBlock);

protected:
	virtual const BlockDef &_get_def() const override;

public:
	VisualShaderNodeVFXConformToSphere();
};

class VisualShaderNodeVFXCollisionPlane : public VisualShaderNodeVFXBlock {
	GDCLASS(VisualShaderNodeVFXCollisionPlane, VisualShaderNodeVFXBlock);

protected:
	virtual const BlockDef &_get_def() const override;

public:
	VisualShaderNodeVFXCollisionPlane();
};

class VisualShaderNodeVFXCollisionSphere : public VisualShaderNodeVFXBlock {
	GDCLASS(VisualShaderNodeVFXCollisionSphere, VisualShaderNodeVFXBlock);

protected:
	virtual const BlockDef &_get_def() const override;

public:
	VisualShaderNodeVFXCollisionSphere();
};

class VisualShaderNodeVFXKillSphere : public VisualShaderNodeVFXBlock {
	GDCLASS(VisualShaderNodeVFXKillSphere, VisualShaderNodeVFXBlock);

protected:
	virtual const BlockDef &_get_def() const override;

public:
	VisualShaderNodeVFXKillSphere();
};

class VisualShaderNodeVFXKillBox : public VisualShaderNodeVFXBlock {
	GDCLASS(VisualShaderNodeVFXKillBox, VisualShaderNodeVFXBlock);

protected:
	virtual const BlockDef &_get_def() const override;

public:
	VisualShaderNodeVFXKillBox();
};

class VisualShaderNodeVFXGravity : public VisualShaderNodeVFXBlock {
	GDCLASS(VisualShaderNodeVFXGravity, VisualShaderNodeVFXBlock);

protected:
	virtual const BlockDef &_get_def() const override;

public:
	VisualShaderNodeVFXGravity();
};

class VisualShaderNodeVFXLinearDrag : public VisualShaderNodeVFXBlock {
	GDCLASS(VisualShaderNodeVFXLinearDrag, VisualShaderNodeVFXBlock);

protected:
	virtual const BlockDef &_get_def() const override;

public:
	VisualShaderNodeVFXLinearDrag();
};

class VisualShaderNodeVFXTurbulence : public VisualShaderNodeVFXBlock {
	GDCLASS(VisualShaderNodeVFXTurbulence, VisualShaderNodeVFXBlock);

protected:
	virtual const BlockDef &_get_def() const override;

public:
	VisualShaderNodeVFXTurbulence();
	virtual String generate_global_per_node(Shader::Mode p_mode, int p_id) const override;
};

class VisualShaderNodeVFXUpdateAge : public VisualShaderNodeVFXBlock {
	GDCLASS(VisualShaderNodeVFXUpdateAge, VisualShaderNodeVFXBlock);

protected:
	virtual const BlockDef &_get_def() const override;

public:
	VisualShaderNodeVFXUpdateAge();
};

class VisualShaderNodeVFXSetColorOverLife : public VisualShaderNodeVFXBlock {
	GDCLASS(VisualShaderNodeVFXSetColorOverLife, VisualShaderNodeVFXBlock);

protected:
	virtual const BlockDef &_get_def() const override;

public:
	VisualShaderNodeVFXSetColorOverLife();
};

class VisualShaderNodeVFXSetSizeOverLife : public VisualShaderNodeVFXBlock {
	GDCLASS(VisualShaderNodeVFXSetSizeOverLife, VisualShaderNodeVFXBlock);

protected:
	virtual const BlockDef &_get_def() const override;

public:
	VisualShaderNodeVFXSetSizeOverLife();
};

class VisualShaderNodeVFXSetAlphaOverLife : public VisualShaderNodeVFXBlock {
	GDCLASS(VisualShaderNodeVFXSetAlphaOverLife, VisualShaderNodeVFXBlock);

protected:
	virtual const BlockDef &_get_def() const override;

public:
	VisualShaderNodeVFXSetAlphaOverLife();
};
