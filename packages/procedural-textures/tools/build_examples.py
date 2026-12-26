#!/usr/bin/env python3
"""Writes the example graphs that are built in code (rusted_metal, marble) as .ptex files.

Usage: python3 tools/build_examples.py
The other examples come from Material Maker's demo library (MIT); see CHANGES-FROM-MATERIAL-MAKER.md.
"""

import json
import os

OUT = os.path.join(os.path.dirname(__file__), "..", "addons", "noa_textures", "examples")

BLEND = {
    "normal": 0,
    "multiply": 2,
    "screen": 3,
    "overlay": 4,
    "soft_light": 6,
    "lighten": 9,
    "darken": 10,
    "difference": 11,
}


def color(r, g, b, a=1.0):
    return {"a": a, "b": b, "g": g, "r": r, "type": "Color"}


def gradient(points, interpolation=1):
    """points: [(position, grey)] or [(position, (r, g, b))]; interpolation 0 constant, 1 linear, 2 smooth, 3 cubic."""
    pts = []
    for pos, c in points:
        r, g, b = (c, c, c) if isinstance(c, (int, float)) else c
        pts.append({"a": 1, "b": b, "g": g, "pos": pos, "r": r})
    return {"interpolation": interpolation, "points": pts, "type": "Gradient"}


class Graph:
    def __init__(self):
        self.nodes = []
        self.connections = []

    def add(self, name, type_, **params):
        self.nodes.append({"name": name, "node_position": {"x": 0, "y": 0}, "parameters": params, "type": type_})
        return name

    def connect(self, source, target, target_port=0, source_port=0):
        self.connections.append({"from": source, "from_port": source_port, "to": target, "to_port": target_port})

    def colorize(self, name, source, points, interpolation=1, source_port=0):
        self.add(name, "colorize", gradient=gradient(points, interpolation))
        self.connect(source, name, 0, source_port)
        return name

    def blend(self, name, background, foreground, mode="normal", amount=1.0, mask=None):
        self.add(name, "blend", amount=amount, blend_type=BLEND[mode])
        # Material Maker's blend node: input 0 is the foreground, input 1 the background, input 2 the opacity mask.
        self.connect(foreground, name, 0)
        self.connect(background, name, 1)
        if mask:
            self.connect(mask, name, 2)
        return name

    def normal_map(self, name, height, strength):
        self.add(name, "normal_map", param0=11, param1=strength, param2=0, param4=1)
        self.connect(height, name)
        return name

    def material(self, albedo, metallic, roughness, normal, ao, height, depth_scale):
        self.add(
            "Material",
            "material",
            albedo_color=color(1, 1, 1),
            ao=1,
            depth_scale=depth_scale,
            emission_energy=1,
            metallic=1,
            normal=1,
            roughness=1,
            size=11,
            sss=0,
        )
        for port, source in ((0, albedo), (1, metallic), (2, roughness), (4, normal), (5, ao), (6, height)):
            if source is not None:
                self.connect(source, "Material", port)
        # The material node carries one more entry in the files Material Maker writes.
        next(n for n in self.nodes if n["name"] == "Material")["export_paths"] = {}

    def layout(self):
        depth = {n["name"]: 0 for n in self.nodes}
        for _ in self.nodes:
            for c in self.connections:
                depth[c["to"]] = max(depth[c["to"]], depth[c["from"]] + 1)
        rows = {}
        for n in self.nodes:
            d = depth[n["name"]]
            n["node_position"] = {"x": d * 260, "y": rows.get(d, 0) * 150}
            rows[d] = rows.get(d, 0) + 1

    def save(self, filename):
        self.layout()
        data = {
            "connections": self.connections,
            "label": "Graph",
            "name": os.path.splitext(filename)[0],
            "node_position": {"x": 0, "y": 0},
            "nodes": self.nodes,
            "parameters": {},
            "type": "graph",
        }
        with open(os.path.join(OUT, filename), "w") as f:
            json.dump(data, f, indent="\t", sort_keys=True)
            f.write("\n")


def rusted_metal():
    g = Graph()
    # Where the rust sits: two sizes of cloudy noise, pushed through a soft threshold.
    g.add("rust_large", "perlin", iterations=6, persistence=0.55, scale_x=3, scale_y=3)
    g.add("rust_medium", "perlin", iterations=6, persistence=0.6, scale_x=9, scale_y=9)
    g.add("rust_grain", "perlin", iterations=7, persistence=0.7, scale_x=32, scale_y=32)
    g.blend("rust_shape", "rust_large", "rust_medium", "normal", 0.4)
    g.colorize("rust_mask_soft", "rust_shape", [(0.5, 0.0), (0.68, 1.0)], 2)
    # A rough edge: the grain eats into the border of the patches.
    g.blend("rust_mask", "rust_mask_soft", "rust_grain", "soft_light", 0.7)
    # Bare steel: fine brushed lines.
    g.add("brushed", "noise_anisotropic", scale_x=4, scale_y=512, smoothness=1, interpolation=1)
    g.colorize("steel_albedo", "brushed", [(0.0, (0.40, 0.41, 0.43)), (1.0, (0.56, 0.57, 0.59))])
    # Rust: dark brown to ochre, never orange-neon.
    g.add("rust_noise", "perlin", iterations=6, persistence=0.7, scale_x=20, scale_y=20)
    g.colorize(
        "rust_albedo", "rust_noise", [(0.0, (0.15, 0.07, 0.04)), (0.5, (0.30, 0.15, 0.07)), (1.0, (0.42, 0.23, 0.11))]
    )
    g.blend("albedo", "steel_albedo", "rust_albedo", "normal", 1.0, "rust_mask")
    g.colorize("metallic", "rust_mask", [(0.0, 1.0), (1.0, 0.1)])
    g.colorize("steel_roughness", "brushed", [(0.0, 0.28), (1.0, 0.46)])
    g.colorize("rust_roughness", "rust_noise", [(0.0, 0.82), (1.0, 0.96)])
    g.blend("roughness", "steel_roughness", "rust_roughness", "normal", 1.0, "rust_mask")
    g.colorize("steel_height", "brushed", [(0.0, 0.495), (1.0, 0.505)])
    g.colorize("rust_height", "rust_noise", [(0.0, 0.35), (1.0, 0.8)])
    g.blend("height", "steel_height", "rust_height", "normal", 1.0, "rust_mask")
    g.normal_map("normal", "height", 0.5)
    g.colorize("ao", "height", [(0.3, 0.55), (0.6, 1.0)])
    g.material("albedo", "metallic", "roughness", "normal", "ao", "height", 0.08)
    g.save("rusted_metal.ptex")


def marble():
    g = Graph()
    # Veins are the contour lines of two noises: thin bands where the noise crosses one level.
    g.add("vein_base_a", "perlin", iterations=5, persistence=0.55, scale_x=2, scale_y=2)
    g.add("vein_base_b", "perlin", iterations=6, persistence=0.6, scale_x=5, scale_y=5)
    g.colorize("veins_wide", "vein_base_a", [(0.476, 0.0), (0.5, 1.0), (0.524, 0.0)], 2)
    g.colorize("veins_thin", "vein_base_b", [(0.49, 0.0), (0.5, 1.0), (0.51, 0.0)], 2)
    g.blend("veins_all", "veins_wide", "veins_thin", "lighten", 1.0)
    g.colorize("veins_strength", "veins_all", [(0.0, 0.0), (1.0, 0.8)])
    g.add("cloud", "perlin", iterations=8, persistence=0.7, scale_x=3, scale_y=3)
    g.colorize("stone", "cloud", [(0.0, (0.56, 0.54, 0.52)), (1.0, (0.72, 0.70, 0.67))])
    g.add("vein_color", "uniform", color=color(0.27, 0.27, 0.29))
    g.blend("slab", "stone", "vein_color", "normal", 1.0, "veins_strength")
    # Square tiles with a narrow joint.
    g.add(
        "tiles",
        "bricks",
        bevel=0.008,
        columns=4,
        corner=0,
        mortar=0.02,
        pattern=0,
        repeat=1,
        round=0,
        row_offset=0,
        rows=4,
    )
    g.colorize("joint_mask", "tiles", [(0.0, 1.0), (1.0, 0.0)])
    g.add("joint_color", "uniform", color=color(0.36, 0.34, 0.31))
    g.blend("albedo", "slab", "joint_color", "normal", 1.0, "joint_mask")
    g.colorize("roughness", "tiles", [(0.0, 0.85), (0.15, 0.12)])
    g.add("not_metal", "uniform_greyscale", color=0.0)
    g.colorize("height", "tiles", [(0.0, 0.0), (0.2, 1.0)], 2)
    g.normal_map("normal", "height", 1.0)
    g.colorize("ao", "tiles", [(0.0, 0.45), (0.2, 1.0)], 2)
    g.material("albedo", "not_metal", "roughness", "normal", "ao", "height", 0.02)
    g.save("marble.ptex")


def normal_worn():
    """Your own normal map in, a worn painted metal out: paint wears off the edges, dirt sits in the hollows."""
    g = Graph()
    g.add(
        "normal_in",
        "texture_input",
        texture="res://addons/noa_textures/examples/inputs/brick_normal.png",
        kind=1,
        clamp=False,
        filter=True,
    )
    g.add("curvature", "normal_curvature", size=9, width=4.0, strength=4.0)
    g.connect("normal_in", "curvature")
    g.colorize("wear", "curvature", [(0.08, 0.0), (0.4, 1.0)], 2, source_port=1)  # output 1: edges only
    g.add("hollow_source", "normal_curvature", size=9, width=4.0, strength=4.0)
    g.connect("normal_in", "hollow_source")
    g.add("dirt", "colorize", gradient=gradient([(0.2, 0.0), (0.6, 0.7)], 2))
    g.connect("hollow_source", "dirt", 0, 2)
    g.add("paint", "uniform", color=color(0.30, 0.09, 0.07))
    g.add("metal", "uniform", color=color(0.52, 0.52, 0.54))
    g.add("dirt_color", "uniform", color=color(0.09, 0.07, 0.05))
    g.blend("worn_paint", "paint", "metal", "normal", 1.0, "wear")
    g.blend("albedo", "worn_paint", "dirt_color", "normal", 1.0, "dirt")
    g.colorize("metallic", "wear", [(0.0, 0.0), (1.0, 1.0)])
    g.add("detail_roughness", "normal_roughness", size=9, radius=2.0, base=0.45, amount=0.7)
    g.connect("normal_in", "detail_roughness")
    g.add("metal_roughness", "uniform_greyscale", color=0.35)
    g.blend("roughness", "detail_roughness", "metal_roughness", "normal", 1.0, "wear")
    g.add("normal", "normal_strength", strength=1.0)
    g.connect("normal_in", "normal")
    g.add("ao", "normal_to_ao")
    g.connect("normal_in", "ao")
    g.material("albedo", "metallic", "roughness", "normal", "ao", None, 0.0)
    g.save("normal_worn.ptex")


if __name__ == "__main__":
    normal_worn()
    rusted_metal()
    marble()
