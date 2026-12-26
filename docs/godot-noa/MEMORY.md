# Memory management in Godot-Noa

What the fork does about RAM and VRAM, what was measured, and what is still open.
Rule for everything here: what only gives memory back and changes nothing a player can see goes in without a switch.
Whatever can change the look or the behaviour is an option and off by default.

## 1. Built and measured

### Give freed memory back after a scene change (`OS.trim_memory()`)

After a level is freed, the C allocator keeps the pages inside the process. The memory counts as used even though the engine no longer uses it.

| Test (headless, Linux/glibc) | Process RAM |
| --- | --- |
| 200,000 nodes with data loaded on 4 threads | 740 MB |
| after the level was freed | **740 MB** (nothing came back) |
| after `OS.trim_memory()` | **159 MB** (took 20 ms) |
| through a real `change_scene_to_packed()` with the setting on | 741 MB loaded, **161 MB** after the change |

The same happens with only the main thread (459 MB stays, 159 MB after the trim, 8 ms for 100,000 nodes).

- `OS.trim_memory()` is new. It returns `true` if the platform supports it: Linux with glibc (`malloc_trim`), macOS (`malloc_zone_pressure_relief`), Android (`mallopt(M_PURGE_ALL)` or `M_PURGE`), Windows (`HeapCompact`). Only Linux was measured. Other platforms: **untested**.
- Project setting `godot_noa/memory/trim_after_scene_change` (on by default) calls it right after the old scene was freed by `change_scene_*`. The cost is a few milliseconds, once per scene change.
- Measuring tool: `tools/godot-noa/bench/memory` (`main.gd`, arguments `nodes= threads= trim= change=`; the project setting in its `project.godot` is off, so run it with both values).

### Compress imported animations, but only if a check passes

Imported bone animations store every key as 32-bit floats. Godot can pack them into 16-bit pages (`compression/enabled` in the scene import settings, off by default and applied blindly).

- New project setting `godot_noa/animation/compress_on_import` (off). When on, every imported animation that is not compressed already is tried with page sizes 64, 32 and 16 KiB, at the frame rate its keys sit on (24/30/60/120).
- Each try is compared with the original keys at every key time and halfway between. A result is only used if it stays inside `compress_max_position_error` (0.5 mm), `compress_max_rotation_error` (0.1 degree) and `compress_max_scale_error` (0.001), and is at least 10 % smaller. Otherwise the animation stays as it is. Animations under 4 KiB of keys are left alone.
- Finding on the way: the built-in `Animation.compress()` can be wrong by large amounts (0.2 radian in a test, depending on the page size). The check is the reason this is safe.
- Test (`tools/godot-noa/tests/animation_compress_project/test_animation_compress.py`, generated glTF with 40 bones, 2 s, 30 fps): imported file 97.5 KB to 44.6 KB (46 %), largest error 0.000016 m, 0.08 degree, 0.000001 scale. With error limits of 0 the animation stays uncompressed (the fall-back works).
- In RAM, the animation of the benchmark `anim_bench.gd` shrinks to about 30 % of its size.
- Only imported scenes (glTF, FBX, Blender). Animations you made yourself stay as they are.
- Not measured: real motion capture data (more noise, so less gain), the playback cost of decoding.

## 2. Found, not yet built

### Tile atlases take their size twice (largest finding)

`TileSetAtlasSource` builds a padded copy of the atlas at runtime (`use_texture_padding`, on by default) and keeps the original loaded too. The original is never drawn when padding is on.
Measured (2048x2048 RGBA8 atlas, 16 px tiles, Forward+ and Mobile, lavapipe): the atlas costs 19.7 MB, with the tile set **38.1 MB** (+18.4 MB, almost twice). With padding off: 17.9 MB.
With a VRAM-compressed atlas it is worse: the padded copy is decoded to RGBA8, so it can be 4 to 8 times the size of the original. The copy is also made by reading the texture back from the GPU while loading.
Not changed because a safe fix is a design question (see the list below).
Tool: `tools/godot-noa/bench/memory/tilemap`.

### Memory held per resource type

- Fonts (`FontFile` keeps the whole font file, large for CJK fonts), Ogg/WAV audio (packets or samples stay in RAM) and `PackedByteArray` resources are the only persistent copies of file bytes. Textures, meshes and shaders are not kept in RAM after the upload.
- `Texture2D.get_image()` caches a CPU copy only in the editor.
- The importers (glTF, OBJ, Collada) already set the mesh attribute compression flag. Animations and shadow meshes (a second, position-only copy of the vertices) are the open spots.

## 3. Ideas from LLM runtimes (Basalt, Strata) and what fits Godot

Basalt ([jesdga95/basalt](https://github.com/jesdga95/basalt), MIT, C++/Python) runs large language models on one GPU. It keeps what does not fit in VRAM in system RAM and shrinks everything with mixed-bit quantisation. Strata ([paper](https://arxiv.org/abs/2508.18572)) keeps cached data in three tiers (GPU, host RAM, storage) with different layouts per tier (layer-first on the GPU, page-first in RAM and on disk), loads ahead into RAM while a request still waits in the queue, cancels loads that are no longer needed, and writes back and evicts asynchronously. Nothing here is copied; the ideas are used and no code. No language model comes into the engine.

| Idea | Godot today | Verdict |
| --- | --- | --- |
| Memory tiers VRAM, RAM, disk with a budget and eviction by last use | Texture streaming (PR 215) and the shared texture budget (PR 274) do this for textures only | Worth extending to meshes (BBMesh clusters), audio and animation pages. Needs a PC measurement first. |
| Load ahead while the request waits | Streaming loads mips on request | Prefetch by camera movement and distance in own threads: promising, builds on the texture streaming loader. |
| Write-back and eviction in the background | Resources live until the last reference is gone | An eviction list by last use for resources that can be reloaded from disk (not for anything a script changed). |
| Smaller data types per tier | Lossless PCK compression (PR 163), texture scale per platform (PR 223) | Done for the files; animation (section 1) is new. |
| mmap | not used for the PCK | See below. |

### mmap for PCK files

- What it gives: the operating system can drop mapped pages of a file under memory pressure without writing them anywhere. That is an advantage on phones, where memory the app allocated itself counts against it more than file-backed pages do (to be confirmed by a measurement on the phone) and for fonts and audio, which stay in RAM for the whole game.
- What it does not give: for textures, meshes and scenes the data is parsed and uploaded, then thrown away. A copy through a mapping costs the same as `read()`. The benefit only exists for consumers that use the mapped bytes in place (fonts through FreeType, audio decoders).
- Conflicts: compressed and encrypted files cannot be mapped (they must be unpacked into RAM), so mmap only helps with `Compress Files` off. 32-bit processes run out of address space for large packs; Web has no mmap; page faults on the main or render thread can stall for as long as a disk read.
- Verdict: not as a general change. A small, measured step later: a read-only view for fonts and audio on Android and desktop, when the PCK is neither compressed nor encrypted.

## 4. Ranking (next steps)

1. Tile atlas duplicate (section 2): biggest identical-result saving for 2D games.
2. Extend the texture budget to BBMesh cluster data and audio, with eviction by last use.
3. Prefetch by camera movement.
4. Unused mesh streams (colours, second UV, tangents) left out of the export copy: option, off; first a Project Checker report. Not identical in the picture if a material is changed at run time.
5. mmap views for fonts and audio (only after a phone measurement).
6. Compact `Node` (sizeof 680 bytes): small gain, high risk, only with a measurement that shows it matters.
