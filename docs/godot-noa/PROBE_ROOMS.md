# Reflection probes tied to rooms

Part of the probe work ("Reflection Probes und Light Probes verbessern"). Item 3.

## The problem

A reflection probe lights everything inside its box. Walls are thin and probe boxes are measured roughly, so the box of a probe in one room often reaches into the room next to it. Everything there then shows the reflection of the wrong room (a red room shining in a green one). Godot has only the layer mask to keep this apart, and someone has to maintain it by hand.

## What it does

Project setting `rendering/reflections/reflection_probe/room_isolation` (off for existing projects, on for new ones). With a `RoomCulling3D` in the scene:

* A `ReflectionProbe` below a `Room3D` lights only the objects of that room.
* Probes below no room behave as before (they light everything).
* Objects below no room are lit only by such probes. A room without a probe of its own therefore shows only the sky and the ambient light in its reflections; give each room a probe.
* Rooms and probes are found the same way `RoomCulling3D` finds the contents of a room (nodes below the `Room3D`, or `assign_object()` for moving objects). Moving objects that change room get the bit of the new room.

## How it works

The renderer got `RenderingServer.instance_set_room_bits()`. There are 12 room bits. `RoomCulling3D` gives every room a bit, so that the box of a probe never reaches into a room with the same bit: the probe box of each room is compared with the boxes of the other rooms, and the rooms are coloured like a map (most neighbours first). An object gets the bit of its room, a probe the bit of its room, and a probe lights an object only when they share a bit. Rooms that are far apart can share a bit, so twelve bits are enough for big buildings. If one probe reaches into more than 11 other rooms, some rooms have to share a bit (the probe then lights them, as without the setting) and a warning is printed.

The bits travel in bits 20 to 31 of the geometry's layer mask and of the probe's reflection mask (the layer properties of the nodes have 20 bits, so nothing collides). Forward+ compares them in the shader (one more AND per probe and pixel, and only when a probe carries bits), Mobile and Compatibility when they pair an object with probes on the CPU. Nothing changes for scenes without the setting: no bits are set, so the test always passes.

The assignment is made when `RoomCulling3D` builds its room tables (room or portal changes, `rebuild()`, a probe entering or leaving a room). A probe that moves to another place does not trigger it: call `RoomCulling3D.rebuild()`.

## Tests

`tests/probe_rooms`: two rooms side by side, red ceiling in A and green ceiling in B, a metal sphere in each. Probe A is 20 m wide and reaches over sphere B. `--noprobe_b` removes the probe of room B, `--toggle` switches the setting on and off again while running (then `RoomCulling3D.rebuild()`). Cloud (software Vulkan, linear values, sphere B):

| Renderer | Setting off | Setting on | Setting off again |
|---|---|---|---|
| Forward+ | red (1.00, 0, 0) | grey (0.033) | red |
| Mobile | red (1.00, 0, 0) | grey (0.030) | red |
| Compatibility | red (0.95, 0, 0) | black (0) | red |

With a probe in room B as well, sphere B shows the green of its own probe and sphere A the red one in all three renderers. Sphere A is red everywhere.

## Limits

* Only probes below a `Room3D` are tied to it. A big outdoor probe still lights the inside of a building, next to the probes of the rooms (Godot blends overlapping probes).
* The assignment is made from the boxes at build time; moving probes need `rebuild()`.
* Not measured: more than 12 rooms around one probe (the warning path).
