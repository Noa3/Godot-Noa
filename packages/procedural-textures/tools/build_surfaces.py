#!/usr/bin/env python3
"""Writes the five natural-surface examples (rock, dirt, cobblestones, bark, sand) as .ptex files.

Usage: python3 tools/build_surfaces.py [output folder] [name ...]

The graphs are built from Material Maker's own nodes. How they were made: each surface is looked at
next to a CC0 Poly Haven scan (cliff_side, dirt_floor, cobblestone_floor_01, bark_brown_02, coast_sand_01)
and tuned with tools/texture_judge.py until the numbers are close. From the scans only the colour stops of the
gradients (brightness percentiles of the scan's albedo) and the judge numbers were used; no scan pixels, and
nothing from any other generator, are in the files.

Every surface is made of the same layers real surfaces have: structure at several sizes (large shapes, mid-size
shapes, fine grain), colour that follows the height and the cavities, debris on top (pebbles, flakes), and a
normal strength that matches the measured slope energy.

How close they get: dirt, cobble and bark are near their scans; rock (layered slabs with cracks) and sand (pale pebbles)
are stylised rather than scan-like.
"""

import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("build_examples", os.path.join(HERE, "build_examples.py"))
be = importlib.util.module_from_spec(spec)
spec.loader.exec_module(be)
Graph = be.Graph
color = be.color

# Blend modes of Material Maker's blend node.
NORMAL, MULTIPLY, SCREEN, OVERLAY, SOFT, LIGHTEN, DARKEN, ADD = 0, 2, 3, 4, 6, 9, 10, 12


class Surface(Graph):
    """A Graph with the helpers the surfaces share."""

    def noise(self, name, sx, sy=None, iterations=5, persistence=0.55, kind=1, folds=0.0):
        self.add(name, "fbm", noise=kind, scale_x=sx, scale_y=sy or sx, folds=folds, iterations=iterations, persistence=persistence)
        return name

    def mix(self, name, background, foreground, amount=0.5, mode=NORMAL, mask=None):
        self.add(name, "blend", amount=amount, blend_type=mode)
        self.connect(foreground, name, 0)
        self.connect(background, name, 1)
        if mask:
            self.connect(mask, name, 2)
        return name

    def grey(self, name, source, points, interpolation=1, port=0):
        return self.colorize(name, source, points, interpolation, port)

    def warp(self, name, source, by, amount):
        self.add(name, "warp", amount=amount, eps=0.045, mode=0)
        self.connect(source, name, 0)
        self.connect(by, name, 1)
        return name

    def cells(self, name, scale, randomness=1.0, stretch_x=1.0, stretch_y=1.0):
        """Voronoi cells. Ports: 0 distance field, 1 borders, 2 random colour per cell, 3 fill."""
        self.add(name, "voronoi", scale_x=scale, scale_y=scale, stretch_x=stretch_x, stretch_y=stretch_y, intensity=1, randomness=randomness)
        return name

    def pebbles(self, name, scale, domed=0.35, cover=0.6, randomness=1.0, stretch_y=1.0):
        """Scattered stones: one dome per Voronoi cell, a random share of the cells left empty."""
        cell = self.cells(name + "_cells", scale, randomness, 1.0, stretch_y)
        self.grey(name + "_dome", cell, [(0.0, 0.0), (domed, 1.0)], 2, 1)
        self.add(name + "_id", "fill_to_random_grey", edgecolor=1.0)
        self.connect(cell, name + "_id", 0, 3)
        self.grey(name + "_pick", name + "_id", [(1.0 - cover, 0.0), (1.0 - cover + 0.02, 1.0)], 0)
        # Size of each stone varies with its random value.
        self.grey(name + "_size", name + "_id", [(0.0, 0.45), (1.0, 1.0)])
        self.mix(name + "_sized", name + "_dome", name + "_size", 1.0, MULTIPLY)
        self.mix(name, "uniform_zero", name + "_sized", 1.0, NORMAL, name + "_pick")
        return name

    def scatter(self, name, scale, cover, hard=0.14, stretch_y=1.0, randomness=1.0):
        """Hard-edged flakes: returns (mask, id) where mask is 1 inside a flake and id a random grey per flake."""
        cell = self.cells(name + "_cells", scale, randomness, 1.0, stretch_y)
        self.add(name + "_id", "fill_to_random_grey", edgecolor=1.0)
        self.connect(cell, name + "_id", 0, 3)
        self.grey(name + "_edge", cell, [(hard, 0.0), (hard + 0.04, 1.0)], 1, 1)
        self.grey(name + "_pick", name + "_id", [(1.0 - cover, 0.0), (1.0 - cover + 0.02, 1.0)], 0)
        self.mix(name, "uniform_zero", name + "_edge", 1.0, NORMAL, name + "_pick")
        self.grey(name + "_shade", name + "_id", [(1.0 - cover, 0.0), (1.0, 1.0)])
        return name, name + "_shade"

    def tinted(self, name, base, mask, shade, dark, light, amount=1.0):
        """Paints the flakes of `mask` over `base` with a colour between dark and light chosen by `shade`."""
        self.colorize(name + "_col", shade, [(0.0, dark), (1.0, light)])
        return self.mix(name, base, name + "_col", amount, NORMAL, mask)

    def uniform_zero(self):
        self.add("uniform_zero", "uniform_greyscale", color=0.0)

    def finish(self, albedo, roughness, height, normal_strength, ao, depth, dither=0.03):
        """Writes the material. `dither` adds a trace of pixel-size noise to the height: smooth ramps are stored in
        steps (8 bit buffers), the steps turn into stripes in the normal map when the texture is magnified, and
        noise of about one step hides that."""
        if dither:
            self.noise("dither_n", 300, iterations=3, persistence=0.6)
            self.mix("height_d", height, "dither_n", dither, ADD)
            height = "height_d"
        self.add("not_metal", "uniform_greyscale", color=0.0)
        self.normal_map("normal", height, normal_strength)
        self.material(albedo, "not_metal", roughness, "normal", ao, height, depth)


def gradient_points(stops):
    return [(p, c) for p, c in stops]


# Colour stops (position along the surface's own height/tone range, sRGB), from brightness percentiles of the CC0 scans.
DIRT = [(0.0, (0.62, 0.456, 0.307)), (0.25, (0.673, 0.506, 0.353)), (0.5, (0.716, 0.547, 0.392)), (0.75, (0.762, 0.592, 0.432)), (1.0, (0.805, 0.636, 0.472))]
ROCK = [(0.0, (0.33, 0.189, 0.106)), (0.2, (0.388, 0.244, 0.145)), (0.45, (0.477, 0.319, 0.192)), (0.7, (0.591, 0.405, 0.24)), (1.0, (0.671, 0.476, 0.294))]
STONE = [(0.0, (0.418, 0.373, 0.295)), (0.3, (0.472, 0.428, 0.355)), (0.55, (0.566, 0.516, 0.441)), (0.8, (0.644, 0.59, 0.501)), (1.0, (0.692, 0.632, 0.535))]
BARK = [(0.0, (0.149, 0.129, 0.066)), (0.25, (0.254, 0.226, 0.137)), (0.5, (0.377, 0.338, 0.239)), (0.75, (0.485, 0.446, 0.369)), (1.0, (0.571, 0.535, 0.473))]
SAND = [(0.0, (0.383, 0.325, 0.239)), (0.25, (0.45, 0.389, 0.299)), (0.5, (0.514, 0.453, 0.361)), (0.75, (0.569, 0.509, 0.419)), (1.0, (0.61, 0.552, 0.464))]


def ground(palette, rough, strength, depth, crumb_dark, crumb_light, litter_dark, litter_light, stone_cover=0.12,
           stone_colour=None, stone_scale=26, crumb_scale=44, litter_cover=0.05, speckle=70, tone_span=(0.2, 0.8),
           hump_scale=6, hump_weight=0.5, blotch_scale=9, blotch_weight=0.15, relief_persistence=0.62, crumb_height=0.07, warp_amount=0.03, stone_dome=0.4, stone_height=0.25, finish=True):
    """Dry ground: soil, sand, gravel. Fractal relief (equal slope energy per octave), crumbs of two sizes,
    some stones and litter, colour that is nearly flat over the tile and busy at small sizes."""
    g = Surface()
    g.uniform_zero()
    g.noise("relief", 2, iterations=10, persistence=relief_persistence)
    g.noise("hump", hump_scale, iterations=4, persistence=0.55)
    g.noise("speckle", speckle, iterations=3, persistence=0.8)
    g.noise("blotch", blotch_scale, iterations=3, persistence=0.5)
    g.noise("shape", 12, iterations=3, persistence=0.5)
    g.grey("relief_n", "relief", [(0.3, 0.0), (0.7, 1.0)])
    g.grey("hump_n", "hump", [(0.3, 0.0), (0.7, 1.0)])
    g.mix("h0", "relief_n", "hump_n", hump_weight)
    g.pebbles("stones", stone_scale, stone_dome, stone_cover)
    g.noise("shape_f", stone_scale * 2.5, iterations=3, persistence=0.55)
    g.warp("stones_w", "stones", "shape_f", 0.25 / stone_scale)
    g.mix("h1", "h0", "stones_w", stone_height, ADD)
    # Crumbs and litter are round: small domed stones of several sizes (no hard polygon outlines).
    g.pebbles("crumbs", crumb_scale, 0.5, 0.4, 1.0)
    g.pebbles("crumbs2", crumb_scale * 2.5, 0.5, 0.35, 1.0)
    g.pebbles("litter_p", 26, 0.5, litter_cover, 1.0, 0.6)
    c1w = g.warp("crumbs_w", "crumbs", "shape", warp_amount)
    c2w = g.warp("crumbs2_w", "crumbs2", "shape", warp_amount * 0.6)
    g.mix("h2", "h1", c1w, crumb_height * 1.6, ADD)
    g.mix("h3", "h2", c2w, crumb_height * 0.9, ADD)
    g.grey("height", "h3", [(0.0, 0.0), (1.0, 1.0)])
    g.mix("tone", "speckle", "blotch", blotch_weight)
    g.grey("tone_s", "tone", [(tone_span[0], 0.0), (tone_span[1], 1.0)])
    g.colorize("soil", "tone_s", gradient_points(palette))
    g.grey("c1_mask", c1w, [(0.03, 0.0), (0.12, 1.0)])
    g.grey("c1_shade", c1w, [(0.0, 0.0), (0.8, 1.0)])
    g.grey("c2_mask", c2w, [(0.03, 0.0), (0.12, 1.0)])
    g.grey("c2_shade", c2w, [(0.0, 0.0), (0.8, 1.0)])
    g.tinted("albedo_c", "soil", "c1_mask", "c1_shade", crumb_dark, crumb_light, 0.85)
    g.tinted("albedo_d", "albedo_c", "c2_mask", "c2_shade", crumb_dark, crumb_light, 0.8)
    albedo = "albedo_d"
    if stone_colour:
        g.add("stone_col", "uniform", color=color(*stone_colour))
        g.grey("stones_mask", "stones_w", [(0.0, 0.0), (0.25, 1.0)])
        g.mix("albedo_s", albedo, "stone_col", 0.8, NORMAL, "stones_mask")
        albedo = "albedo_s"
    g.grey("litter_mask", "litter_p", [(0.03, 0.0), (0.12, 1.0)])
    g.grey("litter_shade", "litter_p", [(0.0, 0.0), (0.8, 1.0)])
    g.tinted("albedo", albedo, "litter_mask", "litter_shade", litter_dark, litter_light, 0.95)
    g.grey("roughness", "speckle", [(0.0, rough[0]), (1.0, rough[1])])
    g.grey("ao", "height", [(0.15, 0.8), (0.65, 1.0)])
    if finish:
        g.finish("albedo", "roughness", "height", strength, "ao", depth)
    return g


def dirt():
    return ground(DIRT, (0.89, 0.95), 0.24, 0.02, (0.60, 0.44, 0.31), (0.80, 0.64, 0.47), (0.33, 0.20, 0.12), (0.58, 0.33, 0.17), crumb_height=0.07, warp_amount=0.02)


def sand():
    return ground(SAND, (0.94, 0.98), 0.24, 0.02, (0.40, 0.34, 0.26), (0.62, 0.56, 0.47), (0.30, 0.27, 0.15), (0.45, 0.42, 0.25),
                  stone_cover=0.3, stone_colour=(0.6, 0.56, 0.49), stone_scale=60, stone_dome=0.55, stone_height=0.17, crumb_scale=110, litter_cover=0.03, hump_weight=0.2,
                  blotch_scale=4, blotch_weight=0.7, tone_span=(0.25, 0.75), crumb_height=0.015, warp_amount=0.015)


def rock():
    # Layered rock: slabs of different sizes with dark joints, strata bands in the colour, rough surface from the
    # same dry-ground relief (it supplies the fine and mid-size roughness) and crumbs.
    g = ground(ROCK, (0.82, 0.9), 1.0, 0.06, (0.30, 0.17, 0.09), (0.60, 0.40, 0.24), (0.25, 0.15, 0.08), (0.45, 0.30, 0.18),
               stone_cover=0.15, stone_colour=(0.38, 0.27, 0.18), stone_scale=22, crumb_scale=30, litter_cover=0.0, hump_weight=1.0,
               blotch_scale=4, blotch_weight=0.5, relief_persistence=0.7, crumb_height=0.05, finish=False)
    # Layers: long flat slabs with straight edges, each at its own level, so the breaks are sharp and stepped.
    g.add("slabs", "voronoi", scale_x=4, scale_y=7, stretch_x=1.0, stretch_y=0.3, intensity=1, randomness=1.0)
    g.grey("slabs_b", "slabs", [(0.0, 0.0), (0.3, 1.0)], 1, 1)
    g.warp("slabs_w", "slabs_b", "shape", 0.012)
    g.grey("on_slab", "slabs_w", [(0.0, 0.0), (0.02, 1.0)])
    g.add("slab_id_raw", "fill_to_random_grey", edgecolor=1.0)
    g.connect("slabs", "slab_id_raw", 0, 3)
    g.grey("slab_id", "slab_id_raw", [(0.0, 0.0), (1.0, 1.0)])
    g.noise("slab_detail", 8, 8, 6, 0.65)
    # Cracks across the slabs: thin dark lines along the borders of a second, coarser cell pattern.
    g.add("cracks", "voronoi", scale_x=3, scale_y=4, stretch_x=1.0, stretch_y=0.8, intensity=1, randomness=1.0)
    g.grey("crack_b", "cracks", [(0.0, 1.0), (0.012, 0.0)], 1, 1)
    g.warp("crack_w", "crack_b", "shape", 0.02)
    # Height: slab tops at their own level, rough from the ground relief; joints and cracks low.
    g.grey("level", "slab_id", [(0.0, 0.2), (1.0, 0.75)])
    g.mix("top1", "level", "height", 0.7, ADD)
    g.mix("top2", "top1", "slab_detail", 0.2, ADD)
    g.grey("top_n", "top2", [(0.0, 0.1), (1.4, 0.8)])
    g.grey("joint_h", "height", [(0.0, 0.0), (1.0, 0.1)])
    g.mix("height_s", "joint_h", "top_n", 1.0, NORMAL, "on_slab")
    g.grey("crack_depth", "crack_w", [(0.0, 1.0), (1.0, 0.55)])
    g.mix("height_c", "height_s", "crack_depth", 1.0, MULTIPLY)
    g.add("height_b", "gaussian_blur", param0=11, param1=2.5, param2=0, param3=False)
    g.connect("height_c", "height_b")
    # Colour: one tone per layer (hard steps, not a soft gradient), fine speckle, dark joints and cracks.
    g.noise("strata_raw", 1, 24, 4, 0.5)
    g.warp("strata_n", "strata_raw", "shape", 0.02)
    g.mix("tone00", "slab_id", "strata_n", 0.5)
    g.mix("tone0", "tone00", "slab_detail", 0.25)
    g.grey("tone_n", "tone0", [(0.15, 0.1), (0.85, 0.95)])
    g.colorize("rock_col", "tone_n", gradient_points(ROCK))
    g.grey("cavity", "height_b", [(0.0, 0.8), (0.5, 1.0)])
    g.mix("rock_c0", "rock_col", "cavity", 0.6, MULTIPLY)
    g.grey("speck_g", "speckle", [(0.2, 0.78), (0.8, 1.18)])
    g.mix("rock_c1", "rock_c0", "speck_g", 0.7, MULTIPLY)
    g.grey("crack_dark", "crack_w", [(0.0, 1.0), (1.0, 0.35)])
    g.mix("rock_c", "rock_c1", "crack_dark", 1.0, MULTIPLY)
    g.grey("joint_dark", "slabs_w", [(0.0, 0.35), (0.15, 1.0)])
    g.mix("joint_col", "albedo", "joint_dark", 1.0, MULTIPLY)
    g.mix("albedo_c", "joint_col", "rock_c", 1.0, NORMAL, "on_slab")
    g.grey("ao_c", "height_b", [(0.0, 0.6), (0.5, 1.0)])
    g.finish("albedo_c", "roughness", "height_b", 0.55, "ao_c", 0.06)
    return g


def cobble():
    # Sandy joints between the stones are the same dry ground as the sand and dirt surfaces.
    g = ground([(p, tuple(min(c * 1.0, 1.0) for c in col)) for p, col in SAND], (0.9, 0.97), 1.0, 0.05,
               (0.40, 0.34, 0.26), (0.62, 0.56, 0.47), (0.30, 0.27, 0.15), (0.45, 0.42, 0.25), stone_cover=0.2,
               stone_colour=(0.42, 0.39, 0.34), stone_scale=70, stone_dome=0.5, stone_height=0.4, crumb_scale=90, litter_cover=0.0, hump_weight=0.3,
               blotch_scale=5, blotch_weight=0.5, crumb_height=0.05, finish=False)
    # Stones are irregular Voronoi cells (sizes and outlines differ); the joints are the cell borders.
    g.add("pavers", "bricks", pattern=0, repeat=1, rows=6, columns=5, row_offset=0.5, mortar=0.07, bevel=0.3, round=0.15, corner=0.15)
    g.noise("wobble", 4, iterations=4, persistence=0.55)
    g.noise("chip", 60, iterations=3, persistence=0.6)
    g.grey("border", "pavers", [(0.0, 0.0), (1.0, 1.0)])
    g.warp("border_w0", "border", "wobble", 0.075)
    g.warp("border_w", "border_w0", "chip", 0.006)
    g.grey("on_stone", "border_w", [(0.0, 0.0), (0.03, 1.0)])
    # The edge wears unevenly: the ramp of each stone starts at a slightly different place along its outline.
    g.noise("wear", 28, iterations=4, persistence=0.6)
    g.noise("wear2", 70, iterations=3, persistence=0.6)
    g.mix("border_v0", "border_w", "wear", 0.05, ADD)
    g.mix("border_v", "border_v0", "wear2", 0.025, ADD)
    g.grey("on_stone_soft", "border_v", [(0.02, 0.0), (0.11, 1.0)], 2)
    g.grey("dome", "border_v", [(0.02, 0.0), (0.17, 1.0)], 2)
    g.add("stone_rgb", "greyscale")
    g.connect("pavers", "stone_rgb", 0, 1)
    g.grey("stone_id", "stone_rgb", [(0.0, 0.0), (1.0, 1.0)])
    g.noise("stone_detail", 10, iterations=7, persistence=0.6)
    g.noise("stone_wave", 9, iterations=3, persistence=0.5)
    # Height: every stone has its own level, a rounded edge, a slow undulation (worn tilt) and fine texture; joints are
    # lower and filled with grit (the ground relief).
    g.mix("dome_id", "dome", "stone_id", 0.55, NORMAL)
    g.mix("stone_top0", "dome_id", "stone_wave", 0.35, ADD)
    g.mix("stone_top", "stone_top0", "stone_detail", 0.45, ADD)
    g.grey("stone_top_n", "stone_top", [(0.1, 0.25), (1.2, 0.65)])
    g.grey("joint_h", "height", [(0.0, 0.0), (1.0, 0.3)])
    g.mix("height_c", "joint_h", "stone_top_n", 1.0, NORMAL, "on_stone_soft")
    # Colour: one tone per stone, pale and rusty patches, fine speckle; edges a bit darker; joints dark, sandy grit.
    g.noise("stain", 5, iterations=5, persistence=0.6)
    g.mix("stone_tone0", "stone_id", "stone_detail", 0.2)
    g.mix("stone_tone", "stone_tone0", "stain", 0.25)
    g.grey("stone_tone_n", "stone_tone", [(0.2, 0.0), (0.8, 1.0)])
    g.colorize("stone_col", "stone_tone_n", [(0.0, (0.5, 0.49, 0.46)), (0.35, (0.58, 0.56, 0.51)), (0.62, (0.62, 0.59, 0.52)), (0.74, (0.66, 0.58, 0.45)), (0.9, (0.7, 0.62, 0.5)), (1.0, (0.72, 0.64, 0.52))])
    g.grey("edge_dark", "dome", [(0.0, 0.7), (0.3, 1.0)])
    g.mix("stone_shaded", "stone_col", "edge_dark", 0.85, MULTIPLY)
    g.grey("joint_dark", "border_w", [(0.0, 0.55), (0.1, 1.0)])
    g.mix("joint_col", "albedo", "joint_dark", 1.0, MULTIPLY)
    g.mix("albedo_c", "joint_col", "stone_shaded", 1.0, NORMAL, "on_stone")
    g.grey("rough_c", "stone_detail", [(0.0, 0.65), (1.0, 0.82)])
    g.mix("roughness_c", "roughness", "rough_c", 1.0, NORMAL, "on_stone")
    g.add("height_b", "gaussian_blur", param0=11, param1=5.0, param2=0, param3=False)
    g.connect("height_c", "height_b")
    g.grey("ao_c", "height_b", [(0.1, 0.5), (0.5, 1.0)])
    g.finish("albedo_c", "roughness_c", "height_b", 0.3, "ao_c", 0.05)
    return g


def bark():
    g = Surface()
    g.uniform_zero()
    g.noise("sway", 3, 5, 4, 0.5)
    g.noise("shape", 12, iterations=3, persistence=0.5)
    # Plates of bark are long cells that run along the trunk; the borders between them are the furrows.
    for name, scale, stretch, weight in (("big", 7, 0.2, 1.0), ("small", 17, 0.14, 0.6)):
        g.add(name + "_cells", "voronoi", scale_x=scale, scale_y=scale, stretch_x=stretch, stretch_y=1.0, intensity=1, randomness=1.0)
        g.grey(name + "_dome", name + "_cells", [(0.0, 0.0), (0.12, 1.0)], 2, 1)
        g.add(name + "_id", "fill_to_random_grey", edgecolor=1.0)
        g.connect(name + "_cells", name + "_id", 0, 3)
        g.grey(name + "_soft", name + "_cells", [(0.0, 0.0), (0.5, 1.0)], 2, 1)
        g.mix(name + "_both", name + "_soft", name + "_dome", 0.5)
        g.mix(name + "_plate", name + "_both", name + "_id", 0.4, MULTIPLY)
    g.mix("plates0", "big_plate", "small_plate", 0.5)
    g.warp("plates", "plates0", "sway", 0.03)
    g.noise("rough_n", 60, iterations=5, persistence=0.6)
    g.mix("furrow_a", "plates", "rough_n", 0.12, ADD)
    g.grey("furrow", "furrow_a", [(0.0, 0.0), (1.0, 1.0)])
    g.add("height_b", "gaussian_blur", param0=11, param1=2.0, param2=0, param3=False)
    g.connect("furrow", "height_b")
    chips, chip_shade = g.scatter("chips", 40, 0.2, 0.14, 0.35)
    chips_w = g.warp("chips_w", chips, "shape", 0.03)
    g.mix("height_c", "height_b", chips_w, 0.06, ADD)
    g.grey("height", "height_c", [(0.0, 0.0), (1.0, 1.0)])
    g.noise("tone", 8, 2, 5, 0.6)
    g.noise("speckle", 60, 60, 3, 0.8)
    g.mix("tone2", "tone", "speckle", 0.3)
    g.grey("tone_s", "tone2", [(0.2, 0.0), (0.8, 1.0)])
    g.colorize("bark_col", "tone_s", gradient_points(BARK))
    # Colour follows the height: dark in the furrows, pale on the ridges.
    g.grey("furrow_dark", "height", [(0.05, 0.3), (0.4, 1.4)])
    g.mix("albedo_c", "bark_col", "furrow_dark", 0.95, MULTIPLY)
    g.noise("moss_n", 6, 2, 5, 0.6)
    g.mix("moss_h", "moss_n", "height", 0.3, ADD)
    g.grey("moss_mask", "moss_h", [(0.78, 0.0), (0.95, 1.0)], 2)
    g.add("moss_col", "uniform", color=color(0.22, 0.26, 0.11))
    g.mix("albedo", "albedo_c", "moss_col", 0.4, NORMAL, "moss_mask")
    g.grey("roughness", "speckle", [(0.0, 0.84), (1.0, 0.97)])
    g.grey("ao", "height", [(0.05, 0.35), (0.6, 1.0)])
    g.finish("albedo", "roughness", "height", 0.38, "ao", 0.08)
    return g


SURFACES = {"rock": rock, "dirt": dirt, "cobble": cobble, "bark": bark, "sand": sand}


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else be.OUT
    names = sys.argv[2:] or list(SURFACES)
    be.OUT = out
    os.makedirs(out, exist_ok=True)
    for n in names:
        g = SURFACES[n]()
        g.save(n + ".ptex")
        print("wrote", os.path.join(out, n + ".ptex"))


if __name__ == "__main__":
    main()
