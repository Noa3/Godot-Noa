# Lossless compression of the exported pack

Export option **Compress Files** (off by default) stores files in the `.pck` compressed with Zstandard, losslessly.
Measure beforehand what it would save with the tool described at the end.

## Compress Files (export preset > Options > `Godot Noa`)

| Option | What it does |
| --- | --- |
| `Compress Files` (off) | Compress files inside the pack. Only files that get at least 10% smaller are stored compressed, the others stay as they are (and load as fast as before). |
| `Compress Files Level` | `Fast` (Zstd 3), `Balanced` (9), `Strong` (19, default), `Maximum` (22). Strong costs time only when exporting; unpacking is about as fast at every level. |
| `Compress Files Cache` (on) | Keeps compressed files in the editor's cache folder (`godot_noa_pack_compression`, never in the project, at most 4 GiB). A second export takes unchanged files from there instead of compressing again. |
| `Compress Files Small Blocks` (off) | Small text-like files share compressed blocks (method 5), see below. |
| `Compress Files Exclude` | Patterns of files that stay uncompressed. Default: video (`*.ogv, *.webm, *.mp4, *.mkv, *.mov`) and the files of audio that is streamed from disk (`*.audiodata`, see [AUDIO_STREAMING.md](AUDIO_STREAMING.md)); MP3 and Ogg gain next to nothing, and a streamed file is read in small pieces. |

**New presets in template projects.** The 2D project templates set the project setting
`export/compress_files/default_for_new_presets` to on. Every export preset you add to such a project then starts with
`Compress Files` on (level `Strong`); you can still switch it off per preset. The setting is off in all other projects,
so existing projects and presets do not change.

What to know:

- **Only GodotN can read such a pack.** The pack gets format version 5 (same layout as version 4 plus a flag per
  file) and only when at least one file is compressed. Stock Godot refuses it with "Pack version unsupported: 5"
  instead of reading compressed bytes as if they were the files. Packs without compressed files stay version 4 and
  load everywhere. Old version 2 to 4 packs load in GodotN as before.
- **Small files** (under 1 MiB) are one Zstandard block that is unpacked into memory when the game opens the file.
  **Bigger files** are stored as independent chunks (compression method 3). A read unpacks only the chunks it
  touches, and a read that covers several chunks unpacks them at the same time on the worker threads, straight into the
  buffer of the caller. Seeking, partial reads and streaming therefore work on big files without unpacking the whole
  file first, and loading a big texture uses all cores. Chunk size is a trade between size and the granularity of a
  read (measured on 13 CC0 material sets, Zstd 19, whole mip chains):

  | Chunk size | BC1 | BC7 |
  | --- | --- | --- |
  | 256 KiB (before) | 61.6 % | 74.8 % |
  | 1 MiB | 59.6 % | 73.0 % |
  | 4 MiB | 58.5 % | 70.9 % |
  | whole file | 58.5 % | 70.5 % |

  Files that are not textures use chunks of about 1 MiB. **GPU textures (`.ctex` with mip levels) use chunks of up to
  4 MiB and a new chunk starts at every mip level of 64 KiB and more**, so a game that streams mip levels (reads from
  one level to the end of the file) never unpacks anything before that level, while the big top level, which is
  three quarters of the file, gets the big chunks. Mip levels under 64 KiB share a chunk with the levels after them. A
  file of up to 32 MiB (not a texture) is also compressed as one block, and that is stored instead (method 1) when it is at least 10%
  smaller than the chunks (audio samples and big tables that repeat over long distances). Files over 1 GiB are not
  compressed. Video is still excluded by default, because it gains little and is read in many small pieces.
- **Texture transform (method 4, optional, off by default).** Export option `godot_noa/compress_files_texture_transform`
  (in the export dialog under Compress Files; it only appears in a build that has `modules/texture_transform`). Block
  textures are re-ordered before Zstandard: BC1, BC3, BC4, BC5 and ETC2 always; BC7 only in a build made with
  `noa_texture_transform_bc7=yes` (off by default, its patent question is open, BC7 then stays plain Zstandard chunks).
  Each chunk of the texture holds whole blocks and keeps the plain frame when the transform does not win, so nothing gets
  bigger. Chunks are the same as for method 3 (a new chunk at every mip level of 64 KiB and more), only cut on block
  borders; the 52 byte header of the `.ctex` is a chunk of its own. The pack only gets method 4 for a file where at least
  one chunk used the transform; everything else stays method 3. The table keeps the transform of a chunk in the top
  4 bits of its unpacked size. Several chunks are unpacked at the same time on the loading threads, as before.
  A build without the module (or without BC7) refuses such a file with a message that names what is missing; an older
  build says "unknown method 4". Measured on the 13 material sets (Zstd 19), % of raw: BC1 58.9 -> 54.6, BC4 65.9 -> 61.1,
  BC5 77.1 -> 71.5, ETC2 61.7 -> 58.1 (BC7 71.1 -> 66.4 in a build with BC7). Unpacking on one core: 680-840 MB/s
  (BC7 about 250 MB/s). Study and tests: https://github.com/Noa3/Noa-Compression (`docs/STUDY.md`).
- **Small files in shared blocks (method 5, optional, off by default).** Export option
  `godot_noa/compress_files_small_blocks` (needs Compress Files). A script, a scene or a config file of a few hundred bytes
  compresses badly alone, because every file starts with an empty dictionary. With this option files of 16 bytes to 64 KiB
  of text-like kinds (`gd cs tscn tres json cfg import remap godot gdshader shader md txt csv xml yml yaml ini uxml uss svg
  html js css translation po gdextension uid`) that follow each other in the pack are compressed together in blocks of up
  to 256 KiB (Zstd, same level). The file itself keeps its directory entry, its path and its size; its stored record is a
  36 byte reference (header, distance to the block, block sizes, start inside the block). The block is written right before
  its first file as a record of its own, **compressed first and then encrypted** like every file, and it is not listed in
  the directory. A group is only used when block plus references are at least 8% smaller than the files compressed alone, and
  files with different encryption settings never share a block.
  Reading one file unpacks its block (up to 256 KiB, about 0.2 ms) and copies the file out; the last 8 blocks (up to 1 MiB each)
  are kept, so scenes and scripts that load together unpack their block once. Measured on 2540 real text files (10 MB), % of
  the original, Zstd 19: each file alone 29.2, blocks of 16 KiB 26.5, 64 KiB 23.8, **256 KiB 21.4**, 1 MiB 19.9, 4 MiB 18.9,
  everything in one block 18.3. Sorting the files by kind first gains 0.2 points (the folders already group them), a
  dictionary per kind (64 KB each) gains about 2 points at 64 KiB blocks but costs more than that to store, so neither is
  used. A change in one small file rewrites its block (at most 256 KiB); a patch pack groups only the files it holds. Not
  used with a load order file, sparse packs, delta patches or ZIP. An older build refuses such a file with "unknown method 5".
  Study: https://github.com/Noa3/Noa-Compression (`docs/MAX_MODE.md`).
- Packs written before the chunks existed (method 1) and packs with 256 KiB chunks (method 2) still load. An older build
  of the fork refuses a file with method 3 with "it was compressed with method 3, which this build does not know".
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

Chunk plan of textures, measured on the same 13 material sets (Zstd 19, release-grade `zstandard` library, 4 threads;
whole mip chain of a 2048x2048 texture, so the top level is a single 2-4 MiB chunk):

| | size | decode one texture, 1 thread | decode one texture, 4 threads |
| --- | --- | --- | --- |
| BC1, 256 KiB chunks (before) | 61.6 % | 680 MB/s | 1360 MB/s |
| BC1, mip-aligned, up to 4 MiB | 58.9 % | 670 MB/s | 760 MB/s |
| BC7, 256 KiB chunks (before) | 74.8 % | 840 MB/s | 1950 MB/s |
| BC7, mip-aligned, up to 4 MiB | 71.1 % | 710 MB/s | 780 MB/s |

Bigger chunks take 3 points off the size and cost parallelism inside one texture (a 2K texture is a few chunks, so
about 3 ms instead of 1.5 ms more to unpack); many textures loading at the same time still use all cores. A mip
streaming step unpacks as many bytes as before (1.0x of what it reads from the second level on), which is what the
mip-aligned borders buy: with 4 MiB chunks at arbitrary borders it would be up to 16x. Needs a check on a real PC:
`tests/bench_load.gd`.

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

## Running the tests

`tools/godot-noa/test_compress_files.py` and the measuring tool need the Python package `zstandard`
(`pip install zstandard`); without it they stop at once and say so.
