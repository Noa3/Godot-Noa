# Lossless compression of the exported pack

Export option **Compress Files** (off by default) stores files in the `.pck` compressed with Zstandard, losslessly.
Measure beforehand what it would save with the tool described at the end.

## Compress Files (export preset > Options > `Godot Noa`)

| Option | What it does |
| --- | --- |
| `Compress Files` (off) | Compress files inside the pack. Only files that get at least 10% smaller are stored compressed, the others stay as they are (and load as fast as before). |
| `Compress Files Level` | `Fast` (Zstd 3), `Balanced` (9), `Strong` (19, default), `Maximum` (22). Strong costs time only when exporting; unpacking is about as fast at every level. |
| `Compress Files Cache` (on) | Keeps compressed files in the editor's cache folder (`godot_noa_pack_compression`, never in the project, at most 4 GiB). A second export takes unchanged files from there instead of compressing again. |
| `Compress Files Exclude` | Patterns of files that stay uncompressed. Default: video (`*.ogv, *.webm, *.mp4, *.mkv, *.mov`). |

**New presets in template projects.** The 2D project templates set the project setting
`export/compress_files/default_for_new_presets` to on. Every export preset you add to such a project then starts with
`Compress Files` on (level `Strong`); you can still switch it off per preset. The setting is off in all other projects,
so existing projects and presets do not change.

What to know:

- **Only Godot-Noa can read such a pack.** The pack gets format version 5 (same layout as version 4 plus a flag per
  file) and only when at least one file is compressed. Stock Godot refuses it with "Pack version unsupported: 5"
  instead of reading compressed bytes as if they were the files. Packs without compressed files stay version 4 and
  load everywhere. Old version 2 to 4 packs load in Godot-Noa as before.
- **Small files** (under 1 MiB) are one Zstandard block that is unpacked into memory when the game opens the file.
  **Bigger files** are stored as independent blocks of 256 KiB (compression method 2, costs about one percentage
  point of compression). A read unpacks only the blocks it touches, and a read that covers several blocks
  unpacks them at the same time on the worker threads, straight into the buffer of the caller. Seeking, partial
  reads and streaming therefore work on big files without unpacking the whole file first, and loading a big
  texture uses all cores. Data that repeats over long distances (audio samples, big tables) loses much more in
  blocks, so a file of up to 32 MiB is also compressed as one block, and that is stored instead (method 1) when it
  is at least 10% smaller than the blocks. Files over 1 GiB are not compressed. Video is still excluded by default, because it
  gains little and is read in many small pieces.
- Packs written before the blocks existed (version 5 with method 1 only) still load. An older build of the fork
  refuses a file with method 2 with "damaged or uses an unknown method".
- Compression happens when the pack is written, after all export plugins (so after a sprite atlas, for example),
  and **before encryption**. Encrypted data does not compress, so the order matters: with PCK encryption on, files
  are compressed first and then encrypted.
- Patch packs (`--export-patch`) compress their changed files too and load on top of a compressed base. Delta-encoded
  patch files, sparse packs and ZIP exports are not compressed (ZIP deflates anyway). The web export has its own
  option (`Compress Download`, gzip of the whole download); with both on, files are compressed twice for little gain.
- Several files are compressed at the same time on all cores.
- **Steam** compresses its downloads itself, so players of a Steam game see little difference in download size; the
  gain there is install size. A compressed pack also changes more bytes between two versions, which can make Steam
  updates bigger than with a plain pack. Check with your own build before you decide.

## What it saves (PC measurement, four public demo projects, Zstd 3 / Zstd 19)

| Project | Pack | Saved |
| --- | --- | --- |
| truck_town | 5.7 MiB | 2% / ~3% |
| platformer | 2.6 MiB | 37% (audio samples and scenes) |
| material_testers | 158.9 MiB | 26% / 36% (textures 25% / 35%) |
| global_illumination | 50.8 MiB | 75% / 76% (lightmap texture arrays) |

GPU-compressed textures and lightmaps gain most; PNG, Ogg and fonts hardly shrink.

## Load time

A game pays for unpacking once per file, when it opens it. The PC measurement of the first version (one block per
file, one thread) showed small projects with a few milliseconds more, and big textures loading several times
slower (material_testers 92 ms raw, 339 ms Fast, 442 ms Strong), because unpacking one big file was limited to one
core. With blocks, loading scales with the cores. Cloud machine with four cores, unoptimized editor build (Zstd
about five times slower than in a release build), 8 textures of 2048x2048 in VRAM mode, 21 MiB:

| | load all textures |
| --- | --- |
| raw pack | 4 ms |
| one thread | 132 ms |
| two threads | 77 ms |
| four threads | 57 ms |

A release build and more cores are faster. Measure your own game with a release build:

    python3 tools/godot-noa/test_compress_files.py --editor <editor>      # correctness
    godot --headless --path <empty project> --script tools/godot-noa/tests/bench_load.gd -- game.pck 7

Run the last command on a plain and on a compressed pack and compare the milliseconds. If a game has to start as
fast as possible, use `Fast`, or leave the option off: the download is smaller, loading takes longer.

## The measuring tool

A `.pck` stores every file as it is unless Compress Files is on. This tool measures, without changing anything,
what compressing the files of a pack would save:

    python3 tools/godot-noa/measure_pck_compression.py game.pck
    python3 tools/godot-noa/measure_pck_compression.py game.pck --levels 3 19 --min-size 0

For each file type it prints how much smaller the files get with Zstandard (default levels 1, 3, 9, 19), how fast
they unpack, and how much of the whole pack would be saved if only files that shrink by at least 10% were
compressed. Files that are already compressed by Compress Files are listed but not measured again. It reads a `.pck` or an executable with an embedded pack; encrypted files are counted but not
measured (encrypted data does not compress). Needs `pip install zstandard`.

## What is already compressed in a pack

From reading the engine code: binary scenes and resources (`.scn`, `.res`) are saved with Zstandard when the
editor imports them, PNG/WebP/Ogg/MP3 and `.woff2` fonts are compressed formats, and `.sample` audio is ADPCM
or QOA. What is left raw: GPU-compressed textures (`.ctex` in VRAM mode), meshes saved without the compress flag
(for example from OBJ), text such as `.tscn`/`.json`/`.import`, and uncompressed `.wav` or exported data.

## A first measurement (synthetic, not a real game)

A project built here in the cloud: four 1024x1024 noise-photo textures in VRAM mode, a UI atlas, 1045 editor SVG
icons imported as textures, two glTF models, two fonts, 20 s of audio as WAV and as Ogg. In the pack (5.1 MiB):

| Type | Share | zstd 3 | zstd 19 | Comment |
| --- | --- | --- | --- | --- |
| `.ctex` | 3.0 MiB | 10% | 24% | the only type that gains clearly (noise textures: real ones will differ) |
| `.import` | 209 KiB | 13% | 15% | many tiny text files |
| `.scn`, `.fontdata`, `.sample`, `.oggvorbisstr` | 1.8 MiB | 0 to 4% | 0 to 4% | already compressed |

Whole pack: 7% at zstd 3, 15% at zstd 19. These numbers come from noise images and are only a guide; the PC
measurement above is from real projects.
