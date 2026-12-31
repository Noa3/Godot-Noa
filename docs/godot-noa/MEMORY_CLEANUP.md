# Cleaning up memory without frame spikes

Godot-Noa, 2026-12-26. Measured with a release template build on 4 CPU cores in a cloud container (no GPU, dummy rendering server), so the numbers show the CPU side only.

## What "garbage collection" means in Godot

| | GDScript | C# |
|---|---|---|
| Collector | **none.** Objects and resources are reference counted and freed the moment the last reference goes away | the .NET garbage collector, plus the engine's own reference counting |
| Can the developer trigger it? | nothing to trigger | `GC.Collect()`, or `GD.CollectGarbage()` (new, see below) |
| Where pauses come from | freeing a big node tree or a big resource at once; reference cycles never free (a leak, not a pause) | the .NET collector, and the garbage that code produces per frame |

Nodes are never collected: they live until `free()` / `queue_free()`. Resources are freed when nothing references them. In C#, the managed wrapper of a resource keeps the native object alive until the .NET collector has finalized the wrapper.

## What we measured

Freeing a tree of 20000 to 40000 nodes (`bench` scripts in the cloud session, release template):

| Node type | Leaving the tree (`_exit_tree`, signals, notifications) | `free()` after leaving |
|---|---|---|
| `Node3D` | 0.2 µs per node | 0.35 µs per node |
| `Node2D` | 5 to 13 µs per node (was 13 µs, see below) | 0.6 to 1 µs per node |
| `Control` | 7 to 16 µs per node | 3 to 5 µs per node |

So the engine part of freeing is small for 3D nodes, and large for 2D and UI nodes. Whatever the game adds on top (scripts, physics bodies, GPU resources) comes in addition and could not be measured in the cloud.

Removing a `CanvasItem` from its parent in the rendering server searched the parent's child list from the front (`Vector::erase`), which made tearing down a big 2D or UI tree quadratic. It now searches from both ends (master got the same fix from PR 63, so this branch uses master's version). The result is identical. 40000 `Node2D` left the tree in 290 ms instead of 515 ms. The rest of the cost is the many signal connections and notifications each `CanvasItem` has.

Measured again on master of 2026-12-30 (which has the PR 63 and other speedups): 40000 `Node2D` leave the tree in 62 ms. A 24000 node tree with `queue_free()` is one frame of 79 ms; `free_gradually(node)` is a 45 ms call plus 12 frames of at most 9 ms; `free_gradually(node, false)` is an 8 ms call, 22 frames, worst frame 31 ms. The earlier numbers below are from before those speedups.

## What is new

### `SceneTree.free_gradually(node, leave_tree_now = true)`

Takes a node tree apart over several frames, children before parents, spending about `gradual_free_budget_ms` (default 2 ms) per frame. Emits `gradual_free_finished` at the end. `flush_gradual_free()` frees everything left right away (for a loading screen). Nothing changes for code that does not call it.

- `leave_tree_now = true`: the node leaves the tree at once, exactly like `queue_free()` would do at the end of the frame (`_exit_tree`, `tree_exiting`, groups). Only the taking apart is spread. For a 20000 node `Node2D` tree: one 162 ms frame becomes a 106 ms call plus about 16 frames of at most 10 ms.
- `leave_tree_now = false`: the node stays in the tree but is switched off (`process_mode` disabled, which also removes physics bodies from the space; hidden) and its children leave the tree one by one. For the same tree: a 10 ms call and about 80 frames; the worst frame was 40 to 50 ms (the first one, which switches the subtree off), against 160 to 250 ms. Nodes still belong to their groups and `is_inside_tree()` stays true until they are freed. Playing sounds are not stopped.

Both ways: the nodes stay valid objects until freed, and scripts must not use them after handing them over.

Setting `godot_noa/memory/gradual_free_on_scene_change` (off by default) makes `change_scene_to_*()` free the old scene this way. The old scene already left the tree at the call, so nothing changes for scripts except that the object lives a few frames longer. With a 30000 node scene the worst frame after the change went from 63 ms to 31 ms.

### `NodePool`

Keeps finished nodes (bullets, effects, enemies, list entries) and hands them out again, so nothing is freed or instantiated while playing. Hooks `_pool_acquire()` and `_pool_release()` on the node reset its state. See the class reference.

### C#

- `"text"` converted to `StringName` or `NodePath` (`Input.IsActionPressed("jump")`, `GetNode("Player/Sprite")`, `AddToGroup("enemies")`) used to create a wrapper object with a finalizer, a weak reference and a registry entry on **every call**. These conversions are now cached for strings up to 64 characters (4096 entries). `Dispose()` on a cached instance does nothing while the game runs. `new StringName("x")` is not cached.

  | Call | before | after |
  |---|---|---|
  | `Input.IsActionPressed("ui_accept")` | 630 ns, 168 B | 44 ns, 0 B |
  | `GetNode<Node>("Child")` | 712 ns, 104 B | 81 ns, 0 B |
  | `IsInGroup("enemies")` | 483 ns, 104 B | 37 ns, 0 B |
  | `Input.GetVector(4 names)` | 3218 ns, 673 B | 128 ns, 0 B |

  Still allocating: `GetChildren()` (164 B), `Call("name")` (166 B), `new Godot.Collections.Array()` (96 B), every new `GodotObject` wrapper (about 100 B). Keep results in fields.
- `GD.CollectGarbage(compactLargeObjects = false)`: collect, wait for the finalizers, collect again. Call it behind a loading screen. This is also what frees the native memory of resources that no script uses anymore.

How to tune the .NET collector for a game (in the `.csproj`, no engine change needed):

```xml
<PropertyGroup>
  <ConcurrentGarbageCollection>true</ConcurrentGarbageCollection>  <!-- default: gen 2 collections run in the background -->
  <TieredPGO>true</TieredPGO>
</PropertyGroup>
```

```csharp
using System.Runtime;
GCSettings.LatencyMode = GCLatencyMode.SustainedLowLatency;   // avoid blocking gen 2 collections while playing
// Before a short section that must not pause at all (needs enough free memory):
if (GC.TryStartNoGCRegion(100_000_000)) { /* ... */ GC.EndNoGCRegion(); }
```

Unity's "Incremental GC" spreads the work of its Boehm collector over frames. .NET's background GC does the same for gen 2; gen 0 and 1 collections stop the game for well under a millisecond when the garbage per frame is small, which is why avoiding per-frame allocations matters more than any setting.

## Finding leaks from reference cycles (GDScript)

Two `RefCounted` objects that reference each other are never freed. The **ObjectDB Profiler** (editor, `modules/objectdb_profiler`) already lists reference cycles per object ("ObjectDB Cycles" column), so we built nothing new.

## Not done, on purpose

- Spreading the work of `queue_free()` for everyone: scripts see when a node leaves the tree, so this stays an explicit call or a setting.
- A C# project setting for the .NET GC mode: the `.csproj` properties above already do it.

## Test

`tools/godot-noa/tests/gradual_free/test_gradual_free.gd` (`godot --headless --path tools/godot-noa/tests/gradual_free -s test_gradual_free.gd`) checks both modes, the order, the signal, freeing while pending, and the `NodePool`.
