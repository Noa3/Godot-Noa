# Compress Meshes (mesh codec)

Export option `godot_noa/compress_meshes` (off by default). It stores the imported scenes and meshes of an export
(`.scn` and `.mesh` results of glTF, FBX, OBJ and other importers) with the byte arrays of every surface packed. The
project files and the import results on disk stay as they are, and a mesh loads **bit-identical** to before.

## What it does

Each array of a surface (vertex data, attribute data, skin data, index data, LOD index data) is packed with the best of

- the [meshoptimizer](https://github.com/zeux/meshoptimizer) vertex codec, then Zstandard (level 19),
- the same for index lists (the index *sequence* codec, because the index buffer codec may rotate the corners of a
  triangle and the result has to be identical),
- the bytes of each element split into planes, then Zstandard,
- plain Zstandard, or the bytes as they were when nothing is smaller.

The vertex data of a surface holds the positions and then the normals and tangents, which have different element
sizes, so the two parts are packed separately. Every result is unpacked again by the encoder and compared with the
original before it is used.

A packed surface has the key `noa_codec` and its arrays under `<name>_enc`; the plain arrays are not in it. Engines
that do not know the codec therefore refuse the mesh instead of loading wrong data. The loader unpacks on the loading
thread (`ArrayMesh::_set_surfaces`), so loading several meshes at the same time decodes them in parallel.

## Compatibility

- Existing projects and packs are unaffected. Nothing changes unless the option is on.
- A pack with packed meshes is written as **pack version 5** (the version of packs with compressed files), so other
  Godot builds say "Pack version unsupported" and GodotN builds before this change refuse the mesh. A GodotN build
  without the `mesh_codec` module says that the mesh was packed with a codec this build does not contain.
- Packed meshes are only made for imported resources (`.scn`, `.mesh`, `.res` in `.godot/imported`). Meshes saved by
  hand in the project (`.tres`/`.res` of your own) are not touched.
- A build without the module (`module_mesh_codec_enabled=no`) does not contain the codec; the two small hooks in
  `ArrayMesh` stay empty. The module needs the `meshoptimizer` module.

## Numbers

15 CC0 models from Poly Haven (1k glTF, 107 meshes, 12.3 MB of surface data), headless export, Compress Files off:

| | pack | load all 15 files 5 times (editor build without optimisation) |
|---|---|---|
| plain | 13.05 MB | 0.94 s |
| Compress Meshes | 9.94 MB (-24 %) | 1.18 s |

The gain is about a quarter of the mesh bytes (vertex data about 35 %, indices and LODs about 40 to 55 %). It is a
share of the pack only as large as the meshes are in it: a pack with 10 % meshes gets about 2.5 % smaller. Measure the
share of your project with `tools/godot-noa/measure_mesh_share.gd`:

    <godot editor> --headless --path <project> --script tools/godot-noa/measure_mesh_share.gd

It prints the byte totals per array kind, the number of meshes and the size of the files that contain them (numbers
only). The export log of any export also lists the biggest files and the size per file type (`Export Size`).

Not done (it would change the order of triangles and vertices, so meshes would no longer be identical): vertex cache
and vertex fetch optimisation (1 to 2 more points in an earlier measurement), quantised positions or UVs.

## Test

    python3 tools/godot-noa/test_mesh_codec.py --editor bin/godot.linuxbsd.editor.x86_64

Exports `tools/godot-noa/tests/mesh_codec_project` with and without the option, compares what the engine loads from
both packs (surface arrays and node tree), and round-trips every surface through `GodotNoaMeshCodec` plus 3000 runs
of damaged surfaces (changed bytes, cut off arrays, wrong header, wrong counts), which must be refused or give some
surface and never crash.
