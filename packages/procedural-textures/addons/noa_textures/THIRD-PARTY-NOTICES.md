# Third-party code inside the node library

The node library (`nodes/*.mmg`) comes from Material Maker (MIT, see `LICENSE-MATERIAL-MAKER.md`).
A few nodes contain GLSL that Material Maker's authors took from other people, each with a licence
line in the code. Those lines are kept in the node files and repeated here. Every notice below is
MIT or BSD-2-Clause; the licence text must travel with the package, so keep this file.

Nodes whose code names a source **without** a licence or with a share-alike / non-commercial one were
removed from this package (see `CHANGES-FROM-MATERIAL-MAKER.md`, "Removed for licence reasons").

## MIT

| Copyright | Nodes |
|---|---|
| Copyright (c) 2013-2019 Inigo Quilez (code from shadertoy.com/user/iq, each marked "The MIT License" in the node) | `fbm2`, `fbm3`, `fbm4`, `voronoi`, `voronoi2`, `tex3d_voronoi`, `sdarrow`, `sdellipse`, `sdstairs`, `sdstar`, `sdtunnel`, `sdf3d_box_frame`, `sdf3d_cut_sphere`, `sdf3d_ellipsoid`, `sdf3d_link`, `sdf3d_octahedron`, `sdf3d_pyramid`, `sdf3d_solid_angle` |
| Copyright (c) 2014 David Hoskins | `tex3d_fbm_3` (hash33) |
| Copyright (c) 2022 Garrett Gunnell | `anisotropic_kuwahara`, `classic_kuwahara`, `generalized_kuwahara` |
| Copyright (c) 2017 fiveko.com | `symmetric_nearest_neighbor` |

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and
associated documentation files (the "Software"), to deal in the Software without restriction,
including without limitation the rights to use, copy, modify, merge, publish, distribute,
sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or
substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT
NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT
OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## BSD 2-Clause

`denoiser` and `denoiser_shader` contain glslSmartDeNoise, https://github.com/BrutPitt/glslSmartDeNoise/

Copyright (c) 2018-2019 Michele Morrone. All rights reserved.

Redistribution and use in source and binary forms, with or without modification, are permitted
provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this list of conditions
   and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice, this list of
   conditions and the following disclaimer in the documentation and/or other materials provided
   with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR
IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND
FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR
CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER
IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

(The node's own comment says "BSD 2-Clause license"; the licence text above is the standard one.)

## Formulas without code of their own

`normal_blend` and `normal_blend2` implement the blending formulas from "Blending in Detail" (Barré-Brisebois
and Hill, 2012) and `convert_colorspace` uses the ITU-R BT.709 coefficients; these are published
mathematics, no code was copied from them.

## Examples

`examples/rusted_metal.ptex` and `examples/marble.ptex` are graphs written for this package
(`tools/build_examples.py`) and use only nodes of the library. The other examples are Material Maker's
demo graphs (MIT) with colours changed for this package. `rock`, `dirt`, `cobble`, `bark` and `sand` were written for
this package (`tools/build_surfaces.py`); their colour stops come from brightness percentiles of CC0 scans from Poly Haven
(cliff_side, dirt_floor, cobblestone_floor_01, bark_brown_02, coast_sand_01); no scan pixels are included.
