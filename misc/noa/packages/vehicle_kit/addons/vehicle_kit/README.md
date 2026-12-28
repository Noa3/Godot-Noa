# Vehicle Kit

A wheel collider like Unity's, for Godot-Noa: `WheelCollider3D`. Suspension with spring and damper, forward and sideways friction curves, motor and brake torque, steering, ground hit data with slip, and the pose of the visible wheel. GDScript only, works with Jolt and Godot Physics.

## Quick start

1. Build the vehicle as a `RigidBody3D` with a collision shape (mass about 1200 for a car).
2. Add a `WheelCollider3D` at each wheel mount. The node's origin is the **top** of the suspension, the wheel hangs below it, the wheel rolls toward the node's `-Z`. Set `radius` to the wheel's radius.
3. Optionally set `wheel_visual` to the wheel's mesh node. The wheel then follows the suspension, steering and spin by itself.
4. Drive it from a script:

```gdscript
extends RigidBody3D

@onready var wheels: Array[WheelCollider3D] = [$FrontLeft, $FrontRight, $RearLeft, $RearRight]

func _physics_process(_delta: float) -> void:
    var throttle := Input.get_axis("brake", "accelerate")
    var steer := Input.get_axis("steer_left", "steer_right")
    for wheel in wheels.slice(0, 2):
        wheel.steer_angle = steer * 25.0          # positive turns right, like in Unity
    for wheel in wheels.slice(2, 4):
        wheel.motor_torque = throttle * 600.0     # rear wheel drive
    for wheel in wheels:
        wheel.brake_torque = 3000.0 if Input.is_action_pressed("handbrake") else 0.0
```

## Properties

The names and defaults follow Unity's WheelCollider.

| Property | Default | Meaning |
| --- | --- | --- |
| `mass`, `radius` | 20, 0.5 | The wheel's mass (sets how fast it spins up) and radius. |
| `wheel_damping_rate` | 0.25 | Resistance to the spin. |
| `suspension_distance` | 0.3 | How far the wheel can hang below the node. |
| `suspension_spring`, `suspension_damper` | 35000, 4500 | Spring (N/m) and damper (N·s/m). |
| `suspension_target_position` | 0.5 | Rest position: 0 fully compressed, 1 fully extended. |
| `forward_friction`, `sideways_friction` | Unity's | A `WheelFrictionCurve` each: `extremum_slip`, `extremum_value`, `asymptote_slip`, `asymptote_value`, `stiffness`. |
| `collision_mask` | 1 | Layers the wheel's ray looks for. |
| `wheel_visual` | none | A node that is moved to the wheel's pose every frame. |
| `keep_body_awake` | on | Stops the vehicle from falling asleep, because a sleeping body does not feel the wheels. |
| `motor_torque`, `brake_torque`, `steer_angle` | 0 | Set from your script every frame. |

The spring has to carry the car: with four wheels and `suspension_spring` 35000 a car of up to about 2000 kg fits (the spring has 0.15 m of travel left above the rest position). For heavier vehicles raise the spring and the damper in proportion.

## Methods and signals

- `is_grounded()`, `get_rpm()`, `set_rpm()`, `get_suspension_force()`.
- `get_ground_hit()`: a dictionary with Unity's WheelHit fields `collider`, `point`, `normal`, `forward_dir`, `sideways_dir`, `force`, `forward_slip`, `sideways_slip`. Empty in the air.
- `get_contact_point()`, `get_forward_slip()`, `get_sideways_slip()`: for tyre tracks, smoke and sound. The wheel does not draw anything itself. To leave tyre tracks with the Spline Kit or the Decal Kit, move a node to `get_contact_point()` every physics frame and let the trail or decal node follow it, switched on while `absf(get_sideways_slip()) > 0.3 or absf(get_forward_slip()) > 0.5`.
- `get_world_pose()`: the pose of the visible wheel, for scripts that place the wheel themselves.
- Signals `landed` and `lifted`.

## How the friction works

The grip is a multiple of the load on the wheel. The curve gives it for a slip value: it rises to `extremum_value` at `extremum_slip`, falls to `asymptote_value` at `asymptote_slip` and stays there. Forward slip is `(wheel surface speed - ground speed) / the larger of the two`, so it stays between -1 and 1: positive while the wheel spins faster than the ground passes, negative when braking. Sideways slip is the tangent of the angle between the wheel's direction and its movement. Both forces together cannot exceed the best grip of the two curves (the friction circle). At very low speed the slip is divided by 0.5 m/s, so a parked car is held softly, and a wheel that the brake holds gives the full force of the curve.

## Limits

- One ray per wheel. A wheel does not feel curbs that are narrower than the ray, and it does not roll over steps like a real cylinder.
- Ground that moves is handled if it is a `RigidBody3D` (the wheel pushes back on it). Moving `AnimatableBody3D` platforms do not carry the car.
- No differential, gearbox or engine curve. Set `motor_torque` yourself, for example from an engine curve in your script.
- The physics tick rate should be 60 or more.

## Test

`tests/run.gd` in the test project checks the curve, resting on the suspension, driving, braking, steering, sideways grip and holding on a slope (25 checks). Run it with `godot --headless --fixed-fps 60 --path misc/noa/packages/vehicle_kit -s tests/run.gd`. With `-- perf` it also prints the script cost per wheel.
