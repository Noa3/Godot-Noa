# Lossless compression of the exported pack: measure first

A `.pck` stores every file as it is, without compression. Before the format is changed to compress files, the
size has to be measured on real games. This tool does that without changing anything:

    python3 tools/godot-noa/measure_pck_compression.py game.pck
    python3 tools/godot-noa/measure_pck_compression.py game.pck --levels 3 19 --min-size 0

For each file type it prints how much smaller the files get with Zstandard (default levels 1, 3, 9, 19), how fast
they unpack, and how much of the whole pack would be saved if only files that shrink by at least 10% were
compressed. It reads a `.pck` or an executable with an embedded pack; encrypted files are counted but not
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

Whole pack: 7% at zstd 3, 15% at zstd 19. Unpacking runs at about 700 to 1200 MB/s per core at zstd 3 for
textures, so load time is not the problem; the open question is files that are read with seek or streamed
(audio, video, texture streaming) and PCK encryption, patch packs and Steam updates (Steam compresses
downloads itself, and a compressed pack changes more bytes between versions). **These numbers come from
noise images and are only a guide; the real answer needs packs of real games.**
