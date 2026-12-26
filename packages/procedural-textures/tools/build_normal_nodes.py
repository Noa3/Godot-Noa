#!/usr/bin/env python3
"""Writes the normal map nodes that are new in this package (not in Material Maker) into nodes/.

Usage: python3 tools/build_normal_nodes.py

Material Maker keeps normal maps internally as (1 - r, g, 1 - b) of an OpenGL map: x and z are flipped.
Scaling and rotation do not care about the flips; the curvature nodes decode x and z themselves.
The nodes are original work of this package (MIT, same as the rest).
"""

import json
import os

NODES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "addons", "noa_textures", "nodes")
FLAT = "vec3(0.5, 0.5, 0.0)"  # a flat normal map in the internal format


def param_float(name, label, default, lo, hi, step, text):
    return {
        "control": "None",
        "default": default,
        "label": label,
        "longdesc": text,
        "max": hi,
        "min": lo,
        "name": name,
        "shortdesc": label,
        "step": step,
        "type": "float",
    }


def param_size(name, label, default, first, last, text):
    return {
        "default": default,
        "first": first,
        "label": label,
        "last": last,
        "longdesc": text,
        "name": name,
        "shortdesc": label,
        "type": "size",
    }


def shader_node(name, title, text, inputs, outputs, parameters, instance="", code=""):
    model = {
        "code": code,
        "global": "",
        "inputs": inputs,
        "instance": instance,
        "longdesc": text,
        "name": title,
        "outputs": outputs,
        "parameters": parameters,
        "shortdesc": title,
    }
    params = {p["name"]: p["default"] for p in parameters}
    data = {
        "name": name,
        "node_position": {"x": 0, "y": 0},
        "parameters": params,
        "seed_int": 0,
        "shader_model": model,
        "type": "shader",
    }
    with open(os.path.join(NODES, name + ".mmg"), "w") as f:
        json.dump(data, f, indent="\t", sort_keys=True)
        f.write("\n")


def normal_in(function=False, text="The normal map (Material Maker's internal format, see Texture Input)"):
    d = {"default": FLAT, "label": "", "longdesc": text, "name": "in", "shortdesc": "Normal map", "type": "rgb"}
    if function:
        d["function"] = True
    return d


def strength():
    shader_node(
        "normal_strength",
        "Normal Strength",
        "Makes the relief of a normal map stronger or weaker",
        [normal_in()],
        [{"longdesc": "The changed normal map", "rgb": "$(name_uv)_n", "shortdesc": "Output", "type": "rgb"}],
        [
            param_float(
                "strength", "Strength", 1.0, 0.0, 8.0, 0.01, "1 keeps the map, 0 makes it flat, 2 doubles the slopes"
            )
        ],
        code=[
            "vec3 $(name_uv)_in = $in($uv) * 2.0 - 1.0;",
            "vec3 $(name_uv)_n = normalize(vec3($(name_uv)_in.xy * $strength, $(name_uv)_in.z)) * 0.5 + 0.5;",
        ],
    )


def rotate():
    # The picture is turned by `angle` around its centre and the slopes are turned with it.
    shader_node(
        "normal_rotate",
        "Normal Rotate",
        "Turns a normal map and its slopes together. Only multiples of 90 degrees tile",
        [normal_in(function=True)],
        [{"longdesc": "The turned normal map", "rgb": "$(name_uv)_n", "shortdesc": "Output", "type": "rgb"}],
        [param_float("angle", "Angle", 0.0, -180.0, 180.0, 0.1, "Rotation in degrees")],
        instance=[
            "vec3 $(name)_turn(vec2 uv, float angle) {",
            "\tfloat a = -radians(angle);   // same sense as the Transform node",
            "\tvec2 c = vec2(cos(a), sin(a));",
            "\tvec2 p = uv - vec2(0.5);",
            "\tvec3 n = $in(vec2(c.x * p.x - c.y * p.y, c.y * p.x + c.x * p.y) + vec2(0.5)) * 2.0 - 1.0;",
            "\t// the picture is sampled with the turn R, so what it shows is turned by R^-1, and so are the slopes",
            "\tvec2 s = vec2(c.x * n.x + c.y * n.y, -c.y * n.x + c.x * n.y);",
            "\treturn vec3(s, n.z) * 0.5 + 0.5;",
            "}",
        ],
        code=["vec3 $(name_uv)_n = $(name)_turn($uv, $angle);"],
    )


def curvature():
    # Divergence of the slopes; the signs make "bulging out" positive (checked against the height's Laplacian in the tests).
    shader_node(
        "normal_curvature",
        "Normal Curvature",
        "Edges (convex) and hollows (concave) of a normal map, for edge wear and dirt",
        [normal_in(function=True)],
        [
            {
                "f": "clamp($(name_uv)_c * 0.5 + 0.5, 0.0, 1.0)",
                "longdesc": "Both, 0.5 where the surface is flat",
                "shortdesc": "Curvature",
                "type": "f",
            },
            {
                "f": "clamp($(name_uv)_c, 0.0, 1.0)",
                "longdesc": "Only the parts that bulge out",
                "shortdesc": "Edges",
                "type": "f",
            },
            {
                "f": "clamp(-$(name_uv)_c, 0.0, 1.0)",
                "longdesc": "Only the parts that sink in",
                "shortdesc": "Hollows",
                "type": "f",
            },
        ],
        [
            param_size("size", "Size", 10, 6, 12, "Resolution the slopes are compared at (a power of two)"),
            param_float("width", "Width", 1.0, 0.25, 16.0, 0.05, "Distance of the two samples, in pixels"),
            param_float("strength", "Strength", 1.0, 0.0, 16.0, 0.01, "How strongly curvature shows"),
        ],
        instance=[
            "float $(name)_curv(vec2 uv) {",
            "\tfloat e = $width / $size;",
            "\tfloat dx = $in(uv + vec2(e, 0.0)).x - $in(uv - vec2(e, 0.0)).x;",
            "\tfloat dy = $in(uv + vec2(0.0, e)).y - $in(uv - vec2(0.0, e)).y;",
            "\t// x and y of the internal format both rise with the height, so a bulge makes them fall away from it",
            "\treturn (-dx - dy) * $strength * 0.5 / max($width, 0.001);",
            "}",
        ],
        code=["float $(name_uv)_c = $(name)_curv($uv);"],
    )


def roughness():
    shader_node(
        "normal_roughness",
        "Normal to Roughness",
        "Roughness that follows the fine detail of a normal map: rough where the surface is busy, smooth where it is calm",
        [normal_in(function=True)],
        [
            {
                "f": "clamp($base + $amount * $(name_uv)_d, 0.0, 1.0)",
                "longdesc": "The roughness",
                "shortdesc": "Roughness",
                "type": "f",
            }
        ],
        [
            param_size("size", "Size", 10, 6, 12, "Resolution the detail is measured at"),
            param_float(
                "radius", "Radius", 2.0, 0.5, 32.0, 0.1, "How far, in pixels, a pixel is compared with its surroundings"
            ),
            param_float("base", "Base", 0.4, 0.0, 1.0, 0.01, "Roughness of a calm surface"),
            param_float("amount", "Amount", 0.6, 0.0, 4.0, 0.01, "How much the detail adds"),
        ],
        instance=[
            "float $(name)_detail(vec2 uv) {",
            "\tfloat e = $radius / $size;",
            "\tvec3 c = $in(uv);",
            "\tvec3 s = $in(uv + vec2(e, 0.0)) + $in(uv - vec2(e, 0.0)) + $in(uv + vec2(0.0, e)) + $in(uv - vec2(0.0, e));",
            "\treturn clamp(length(s * 0.25 - c) * 8.0, 0.0, 1.0);",
            "}",
        ],
        code=["float $(name_uv)_d = $(name)_detail($uv);"],
    )


def to_occlusion():
    """A graph node: normal map -> height (Normal to Height) -> ambient occlusion (Occlusion)."""

    def widget(name, label, node, target, text):
        return {
            "label": label,
            "linked_widgets": [{"node": node, "widget": target}],
            "longdesc": text,
            "name": name,
            "shortdesc": label,
            "type": "linked_control",
        }

    nodes = [
        {
            "name": "gen_inputs",
            "node_position": {"x": -600, "y": 0},
            "parameters": {},
            "seed": 0,
            "type": "ios",
            "ports": [
                {
                    "group_size": 0,
                    "longdesc": "The normal map",
                    "name": "port0",
                    "shortdesc": "Normal map",
                    "type": "rgb",
                }
            ],
        },
        {
            "name": "gen_outputs",
            "node_position": {"x": 400, "y": 0},
            "parameters": {},
            "seed": 0,
            "type": "ios",
            "ports": [
                {
                    "group_size": 0,
                    "longdesc": "The ambient occlusion map",
                    "name": "port0",
                    "shortdesc": "Occlusion",
                    "type": "f",
                }
            ],
        },
        {"name": "height", "node_position": {"x": -300, "y": 0}, "parameters": {}, "seed": 0, "type": "normal2height"},
        {"name": "occlusion", "node_position": {"x": 100, "y": 0}, "parameters": {}, "seed": 0, "type": "occlusion2"},
        {
            "name": "gen_parameters",
            "node_position": {"x": -300, "y": -300},
            "seed": 0,
            "type": "remote",
            "parameters": {"param0": 10, "param1": 20, "param2": 1.5},
            "widgets": [
                widget("param0", "Resolution", "height", "param2", "Resolution used to rebuild the height"),
                widget("param1", "Radius", "occlusion", "param1", "How far the shadowing reaches"),
                widget("param2", "Strength", "occlusion", "param2", "How dark the hollows get"),
            ],
        },
    ]
    connections = [
        {"from": "gen_inputs", "from_port": 0, "to": "height", "to_port": 0},
        {"from": "height", "from_port": 0, "to": "occlusion", "to_port": 0},
        {"from": "occlusion", "from_port": 0, "to": "gen_outputs", "to_port": 0},
    ]
    data = {
        "connections": connections,
        "label": "Normal to Occlusion",
        "longdesc": "Ambient occlusion from a normal map: the height is rebuilt first, then shadowed",
        "name": "normal_to_ao",
        "node_position": {"x": 0, "y": 0},
        "nodes": nodes,
        "parameters": {"param0": 10, "param1": 20, "param2": 1.5},
        "seed_int": 0,
        "shortdesc": "Normal to Occlusion",
        "type": "graph",
    }
    with open(os.path.join(NODES, "normal_to_ao.mmg"), "w") as f:
        json.dump(data, f, indent="\t", sort_keys=True)
        f.write("\n")


if __name__ == "__main__":
    to_occlusion()
    strength()
    rotate()
    curvature()
    roughness()
