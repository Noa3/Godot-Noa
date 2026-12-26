# Rooms and portals (module `room_culling`)

Godot 3 had rooms and portals. Godot 4 does not. The module `room_culling` brings them back in a smaller form: you mark rooms as boxes, put portals into doors and windows, and the engine draws only the rooms that the camera can see through open portals. It is optional. Without a `RoomCulling3D` node in the scene nothing changes, and a project that does not use the classes does not get the module in its export template.

Occlusion culling (`OccluderInstance3D`) is a different tool: it hides objects behind occluder meshes after the fact. Rooms decide before that, per room, and cost almost nothing. They work together, an object in a hidden room is not even tested for occlusion.

## Nodes

| Node | What it is |
| --- | --- |
| `Room3D` | A box. Everything below it (`VisualInstance3D`: meshes, lights, particles, decals, probes) belongs to the room. |
| `Portal3D` | A rectangle in the local XY plane, normal = local +Z. Put it into a doorway. `open` closes it like a door. |
| `RoomCulling3D` | The one node that does the work. Needs to be somewhere in the scene tree, once. |

Walk-through: add a `RoomCulling3D`, add a `Room3D` per room (the box is drawn in the editor, drag the handles), put the room's meshes and lights below it, add a `Portal3D` per door and window. The rooms on the two sides of a portal are found from its position (the arrow in the editor points to room A). Set `room_a` / `room_b` by hand if the wall is thicker than `link_margin` (0.5 m on each side).

Rules the developer can set:

- `Room3D.never_show_rooms`: from this room, never show these rooms.
- `Room3D.always_show_rooms`: from this room, always show these rooms.
- `Room3D.hide_lights`: lights below the room hide with it (default) or stay on.
- `Room3D.pause_when_hidden`: also stop scripts, animations and CPU particles below a hidden room (sets `process_mode` to disabled and restores it). GPU particles already stop when they are not drawn.
- `Portal3D.open`: `false` for a closed door. Cheap, can change every frame.

Things that are not below any `Room3D` (the outer walls of a building, terrain, the sky) are always drawn. Put the outside shell of a building outside of the rooms, or it is hidden when the player is outside.

Moving objects: nodes in the group `room_dynamic` are put into the room they are in, every 0.25 s. `RoomCulling3D.assign_object()` pins an object to a room.

A non-box room: use several `Room3D` boxes and join them with a large open `Portal3D`.

## How it works

Every frame before drawing (`RenderingServer.frame_pre_draw`):

1. Find the room that contains the camera (smallest box wins). A camera in no room is outside. A camera in the opening of a portal in a thick wall starts from both rooms of the portal.
2. Follow the open portals out of that room. A portal is passed if the camera is on the right side of it and the portal polygon is inside the current view. The polygon is clipped by the planes of the view, and the planes of its edges become the view for the next portal (the classic portal technique). Depth is limited by `max_depth` (6), a room is entered at most 4 times per update, and at most 1024 portals are followed.
3. Rooms that were reached are shown at once. Rooms that were not reached are hidden after `hide_delay_frames` (8) frames. A room that flips again soon waits longer (up to 60 frames), so a room at the edge of a portal does not flicker and the per-object cost of switching is paid rarely.

Hiding uses the new server call `RenderingServer.instance_set_cull_hidden(instance, hidden)`. It is a separate flag on the instance, so `visible` of a node is never touched and nothing a script sets is overwritten. A hidden instance is skipped when the camera and the sun are culled, and as a shadow caster of omni and spot lights. It is **not** skipped for SDFGI, BBLight and path tracing, which need the geometry that the camera does not see, so the lighting does not change when a room is hidden.
**Limits:** reflection probes and extra viewports (`SubViewport` cameras, mirrors) are culled with the same flag. A probe that updates only once, or a second camera that is not in `cameras`, does not see rooms that are hidden at that moment. Add such cameras to `RoomCulling3D.cameras`, or keep what they must see outside of rooms.

Not handled (everything is shown instead, never the other way round): orthogonal cameras, no camera at all, rooms without any portal.

## Load check

The work of `RoomCulling3D` is measured. The average time of the visibility update (without rebuilding the room tables, which only happens when something changes) must stay under `max_update_ms` (0.5 ms). If it does not, the node updates every 2nd, then 4th, then 8th frame, and goes back when the load falls below half. `get_statistics()` shows `update_us` and `update_interval`. The typical update takes 10 to 25 µs in the test levels.

## Tests

- `tests/room_culling/main.tscn`: 19 checks of the logic (looking through, closed doors, never/always show, outside with and without a window, moving objects, taking a room out of the tree, switching off, `pause_when_hidden`). Run with a renderer (`--rendering-method mobile`), not `--headless`, because the manager runs before drawing and a headless run does not draw.
- `tests/room_culling/compare.tscn`: four closed rooms with walls and doorways, 15 camera positions (inside, in a doorway, outside, looking down). For each the picture with room culling on is compared with the picture with it off. They must be identical, since room culling must only hide what cannot be seen. Run with `godot --path tests/room_culling res://compare.tscn --rendering-method mobile --resolution 320x200`. Result: 15 of 15 identical pictures with Mobile and Forward+ (software Vulkan). The test found two real mistakes while it was written (standing in a doorway, and the outer wall being part of a room).

Measured (cloud, 4 cores, software Vulkan, 4 rooms with 200 boxes each, 320x200): looking through all open portals draws 677 objects, looking away 66, with the first portal closed 77.

## Unity

Unity's Occlusion Portal (a door that blocks occlusion when it is closed) maps to `Portal3D.open`. Unity's Occlusion Area has no direct counterpart: it only limits where baked data is computed. The Unity import does not create rooms or portals yet.

## Not done

- No automatic room and portal generation from level geometry. Rooms are set by hand.
- One camera position per camera, no portals that see through mirrors or cameras into other scenes.
- Per-room shadow-only mode (hidden rooms that still cast sun shadows through windows).
- Importing Unity occlusion data.
