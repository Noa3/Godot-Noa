# Memory Profiler

Shows how much memory a running game uses, by type and by resource (textures, meshes, audio, script resources, nodes), and compares two measurements to find leaks (snapshots and comparison).

## Existing tools in Godot

- **Video RAM** (debugger): textures and meshes with their GPU size, but no comparison and no main memory.
- **Monitors**: numbers over time (memory, objects, nodes, video RAM), without a breakdown.
- **ObjectDB Profiler**: snapshots with comparison, but only by object class and count, without bytes.

The Memory Profiler combines the three: bytes in main memory and on the GPU, broken down by resource, with a comparison.

## Use

1. Run the game from the editor and open the **Memory** tab in the debugger.
2. Press **Take Snapshot**. Each snapshot is named with its time.
3. Later (for example after a level change) take a second snapshot. The new one is compared with the previous one automatically (**Compare with** changes that); the biggest increases are listed first.
4. Three views:
   - **Summary**: totals (memory, peak, GPU, objects, nodes, nodes outside the tree) with their change, and an estimate of how much memory belongs to no resource.
   - **By Type**: resources, nodes in the tree, nodes outside the tree and GPU memory without a resource, per type with count, main memory, GPU, sum and change.
   - **Resources**: single resources (path, or "built-in" with the type), filterable, with the status New/Removed/Grown/Shrunk. "Only changes" hides what is unchanged.

**Nodes outside the tree** (orphan nodes) are nodes that were created but never added, or removed from the tree and not freed: the most common leak.

## How it measures

- Main memory per resource is an **estimate**: image data, packed arrays and strings in stored properties, animations by key count. Resources under 1 KiB are grouped per type.
- GPU memory per resource comes from the rendering server (textures and meshes), matched by the resource's RID. What cannot be matched appears as "GPU memory without a resource".
- Script resources carry the script name in the type, for example `Resource ("level.gd".Blob)`.
- **Memory in use** is the engine's counter (`OS.get_static_memory_usage()`), filled only in debug builds.
- A snapshot walks all objects and takes a moment in very large games.

## From a script

Only in the editor and debug builds (release templates do not have the class; check `OS.is_debug_build()` first):

```gdscript
var before := MemoryProfiler.take_snapshot()
load_level()
unload_level()
var changes := MemoryProfiler.compare_snapshots(before, MemoryProfiler.take_snapshot())
for entry in changes.slice(0, 5):
    print(entry.change, " ", entry.name, " ", entry.delta, " bytes")
```

Handy for automatic tests ("nothing is left behind after the level change"). Details are in the class reference (`MemoryProfiler`).

## Not in exports

The `memory_profiler` module is built only for the editor and debug templates. Release templates contain neither the class nor the tab.

## Change in the core

`texture_debug_usage` (RenderingDevice and GLES3 memory) did not record the texture's RID although the field exists; now it does. This is needed to match GPU memory to a resource and changes nothing for Video RAM.

## Limits

- An estimate, not an image of the heap: scripts, nodes, caches and engine data appear under "belongs to no resource".
- Nodes have counts only, no bytes.
- A breakdown by holder (who keeps the resource?) is missing; the ObjectDB Profiler (references) is for that.
- Not checked on a real GPU or with the Compatibility renderer.
