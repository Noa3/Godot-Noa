# Input: Input Manager and Input System

Godot has `Input` and `InputMap`: actions with a list of keys. GodotN adds two more systems with the API names of the two Unity input systems, without removing Godot's own input. Everything lives in the optional module `input_system`. It drops out of games that use none of its classes (`module_input_system_enabled=no` turns it off completely).

| Unity | GodotN | PR |
|---|---|---|
| Input Manager (`Input.GetAxis`, `GetButton`, `GetKey`, axes in the project settings) | `InputManager` | A (PR 237) |
| Input System (action asset, action maps, bindings, composites, processors, interactions) | `InputActionSet` and related classes | B |
| `PlayerInput`, control schemes, several local players | `InputPlayer`, `InputPlayerManager` | C |
| Rebinding with saving, button glyphs per device | `InputRebindOperation`, overrides on the binding, `InputGlyphs`, `InputGlyphSet` | D |
| Editor for the action asset | `.inputactions` dock | E |
| Import (`InputManager.asset`, `.inputactions`) | importer, format below | with B/E |

Both systems read the same state (keys, mouse, gamepad). You can mix them in one game.

## Input Manager: `InputManager`

A singleton, reachable from GDScript and C# alike:

```gdscript
func _process(delta):
    var move = Vector2(InputManager.get_axis("Horizontal"), InputManager.get_axis("Vertical"))
    if InputManager.get_button_down("Jump"):
        jump()
    if InputManager.get_key(KEY_SHIFT):
        run()
    var look = Vector2(InputManager.get_axis("Mouse X"), InputManager.get_axis("Mouse Y"))
```

| Unity | InputManager |
|---|---|
| `GetAxis` / `GetAxisRaw` | `get_axis` / `get_axis_raw` |
| `GetButton` / `GetButtonDown` / `GetButtonUp` | `get_button` / `get_button_down` / `get_button_up` |
| `GetKey(KeyCode)` / `GetKey("space")` | `get_key(Key)` / `get_key_by_name("space")` (each also `_down`, `_up`) |
| `GetMouseButton(0)` | `get_mouse_button(0)` (also `_down`, `_up`) |
| `anyKey` / `anyKeyDown` | `is_any_key_pressed()` / `is_any_key_down()` |
| `mouseScrollDelta` | `get_mouse_scroll_delta()` |
| `GetJoystickNames()` | `get_joystick_names()` |

### Axes

The axes are in the project setting `input_manager/axes` (project settings, section Input Manager). It is a list of entries with the same fields as the Unity Input Manager:

`name`, `descriptive_name`, `descriptive_negative_name`, `negative_button`, `positive_button`, `alt_negative_button`, `alt_positive_button`, `gravity`, `dead`, `sensitivity`, `snap`, `invert`, `type` (0 key/mouse button, 1 mouse movement, 2 stick axis), `axis`, `joy_num`.

Without your own setting the usual defaults apply: Horizontal, Vertical, Fire1 to Fire3, Jump, Mouse X, Mouse Y, Mouse ScrollWheel, Submit, Cancel, each for keyboard, mouse and gamepad. Several axes may share a name; the strongest value wins.

Key names are those of the Input Manager: `a`, `left shift`, `space`, `return`, `enter` (numpad), `[3]`, `f5`, `page up`, `mouse 1`, `joystick button 0`, `joystick 2 button 3`.

Behaviour:
- A key axis moves toward its target with `sensitivity` per second and falls back with `gravity`.
- `snap` resets to 0 on a change of direction; `dead` cuts small values.
- Mouse axes give the movement of the frame in pixels times `sensitivity` (up is positive, the wheel gives 0.1 per notch).
- Stick axes follow the Windows mapping (0 and 1 left stick, 2 both triggers together, 3 and 4 right stick, 5 and 6 d-pad, 8 and 9 the triggers separately).

### Godot actions

If a name is not an axis but is a Godot action, the action is read. So `InputMap` actions stay usable, also from code written in Unity style.

### Timing

The manager starts on first use: until then there is no internal node and no per-frame work (a game that never touches it pays nothing). Use means: the first query of an axis, key, mouse or touch, the first `set_axes()`, an enabled action set, a running rebind operation, or an entry in `input_actions/project_actions` (then from the first frame). Only looking things up (`has_axis`, `get_axis_names`, `get_axes`) does not start it. The node is created at the end of the frame of the first use.

From then on, `get_*_down` and `get_*_up` are true for exactly the frame in which the event arrived, even if nobody asked in the frames before (the manager sees the events through the internal node), and axes advance exactly one step per frame, with or without a query. In the frame of the very first use (and before), `_down`, `_up` and the mouse deltas are empty because no event was recorded yet; axis values and held keys (`get_axis`, `get_button`, `get_key`) are correct there too, they read the state directly.

### Limits

- Godot reports the left and right Shift/Ctrl/Alt keys as one key; `left shift` and `right shift` are the same here.
- Letters follow the printed key of the layout, not the key position.
- Touch input of the old system (`touchCount`, `GetTouch`) does not exist here; use Godot's `InputEventScreenTouch`.

## Input System: `InputActionSet`

An action asset with maps (`Player`, `UI`, `Vehicle` ...), actions, bindings and control schemes. The `.inputactions` file is JSON in the same structure as Unity's (`maps`, `actions`, `bindings`, `controlSchemes`), so such a file can be loaded and saved unchanged (`load("res://Controls.inputactions")`, `ResourceSaver.save(...)`). You can also build the asset in code.

```gdscript
var controls: InputActionSet = load("res://Controls.inputactions")
controls.enable()                       # from now on updated every frame before all other nodes
var move: InputAction = controls.find_action("Player/Move")
var jump: InputAction = controls.find_action("Jump")
jump.performed.connect(func(ctx): player.jump())

func _process(delta):
    var v: Vector2 = move.read_value()      # y points up, like sticks in Unity
    if jump.was_pressed_this_frame(): ...
```

Building in code:

```gdscript
var set := InputActionSet.new()
var map := set.add_action_map("Player")
map.add_action("Move", InputAction.TYPE_VALUE).expected_control_type = "Vector2"
map.add_composite("Move", "2DVector(mode=2)", {"up": "<Keyboard>/w", "down": "<Keyboard>/s", "left": "<Keyboard>/a", "right": "<Keyboard>/d"}, "Keyboard")
map.add_binding("Move", "<Gamepad>/leftStick", "Gamepad")
set.add_control_scheme("Keyboard"); set.add_control_scheme("Gamepad")
set.enable()
```

| Unity | GodotN |
|---|---|
| `InputActionAsset`, `Instantiate()` | `InputActionSet`, `instantiate()` (own copy with own state, e.g. per player) |
| `InputActionMap.Enable()/Disable()` | `InputActionMap.enable()/disable()` |
| `action.ReadValue<T>()` | `read_value()` (float or Vector2) |
| `IsPressed()`, `WasPressedThisFrame()`, `WasReleasedThisFrame()`, `WasPerformedThisFrame()` | `is_pressed()`, `was_pressed_this_frame()`, ... |
| `started`, `performed`, `canceled` | signals `started`, `performed`, `canceled` with `InputActionContext` |
| Action types Value, Button, PassThrough | `InputAction.TYPE_VALUE`, `TYPE_BUTTON`, `TYPE_PASS_THROUGH` |
| Control schemes, binding groups | `InputControlScheme`, `set_active_control_scheme()`, groups on the binding |

**Control paths:** `<Keyboard>/space`, `<Keyboard>/leftArrow`, `<Keyboard>/anyKey`, `<Mouse>/leftButton`, `<Mouse>/delta` (and `/x`, `/y`), `<Mouse>/scroll`, `<Mouse>/position`, `<Gamepad>/buttonSouth` (also `a`, `cross` ...), `<Gamepad>/leftStick` (and `/up`, `/x` ...), `<Gamepad>/dpad`, `<Gamepad>/leftTrigger`, `<Touchscreen>/primaryTouch/press|position|delta`, `<Pointer>/position`, `<Pointer>/press` and the usages `*/{Submit}`, `*/{Cancel}`, `*/{PrimaryAction}`, `*/{SecondaryAction}`. Keys are matched by their position on the keyboard, not by the printed letter.

**Composites:** `1DAxis`, `2DVector(mode=0|1|2)` (normalised, digital, analog), `ButtonWithOneModifier`, `ButtonWithTwoModifiers`.

**Processors:** `invert`, `invertVector2`, `scale`, `scaleVector2`, `clamp`, `normalize`, `normalizeVector2`, `axisDeadzone`, `stickDeadzone`.

**Interactions:** `press(behavior)`, `hold(duration)`, `tap(duration)`, `slowTap(duration)`, `multiTap(tapTime,tapDelay,tapCount)`.

### Differences to know
- Vector2 values have `y` pointing up (stick, d-pad, mouse movement, 2D composites), unlike Godot's `Input.get_vector`.
- `<Mouse>/position` is in Godot coordinates (origin top left); the mouse wheel gives 1 per notch.
- Interactions on a binding are added to those of the action (they apply to the whole action), not only to that binding.
- Godot reports the left and right Shift/Ctrl/Alt keys as one key.

## Players: `InputPlayer` and `InputPlayerManager`

`InputPlayer` (node) makes its own copy of its `actions` asset (or the project asset) when it enters the tree, enables the start map and the start control scheme, and reads only its own devices. It reports actions through signals (`action_started`, `action_performed`, `action_canceled`) or, with `notification_behavior = Call Methods`, by calling `on_<action name>(context)` on the parent node (`FireWeapon` calls `on_fire_weapon`).

```gdscript
# Player.gd, child node InputPlayer with an asset set and Call Methods
func on_move(ctx): direction = ctx.get_value()      # Vector2, y up
func on_jump(ctx): jump()
```

- `switch_current_action_map("UI")` switches the map (Player off, UI on); `deactivate_input()` turns everything off.
- Automatic switching: if a device is used that belongs to another control scheme (keyboard, then gamepad), the player switches scheme and device (`auto_switch_control_schemes`, signal `control_scheme_changed`).
- If a player loses their gamepad, `device_lost` is emitted; on reconnect, `device_regained`.

`InputPlayerManager` lets players join: when a key or button is pressed on a device that no player uses yet, a new player is created from `player_scene` with exactly that device (one per gamepad; keyboard and mouse together count as one device), up to `max_player_count`. `join_player()`, `leave_player()` and the signals `player_joined`/`player_left` exist for the manual way too. Split screen is not part of it.

**Project asset:** the project setting `input_actions/project_actions` names an `.inputactions` asset that is enabled at game start (`InputManager.get_project_actions()`); an `InputPlayer` without its own asset uses a copy of it.

## Rebinding and glyphs

**Rebinding:** `InputRebindOperation` waits for the next input (key, mouse button, gamepad button, stick moved far enough) and puts it on a binding. The event is consumed, so no other node reacts to the chosen key. Escape cancels (`cancel_paths`); `excluded_paths` and `allowed_device_classes` restrict the choice.

```gdscript
var op := InputRebindOperation.new()
op.binding = jump_action.get_bindings()[0]
op.completed.connect(func(path): button.text = InputGlyphs.get_display_name(path))
op.start()
```

The chosen key is stored as an **override** on the binding (`override_path`); the asset file stays unchanged, and `remove_override()` restores the default. Saving and loading: `save_binding_overrides_as_json()` / `load_binding_overrides_from_json()` (text, can go into the save game) or `save_binding_overrides()` / `load_binding_overrides()` (file, default `user://input_bindings.json`). `find_bindings_with_path()` shows doubly assigned keys. Copies (`instantiate()`, `InputPlayer`) take over the overrides.

**Names and glyphs:** `InputGlyphs.get_display_name(path, style)` gives short names for prompts ("Space", "A", "Cross", "ZR", "Left Stick Up"); `get_style_for_device(device)` recognises Xbox, PlayStation, Nintendo or generic from the gamepad name. `InputAction.get_display_string(group, style)` gives the key that currently triggers an action ("W/S/A/D" for a composite). `InputGlyphs.get_glyph_id(path, style)` returns ids like `playstation/button_south`; an `InputGlyphSet` maps them to textures. The engine ships no button images; a free glyph pack can be offered as an extension.

## Editor for `.inputactions`

Double-clicking an `.inputactions` file in the file system opens the "Input Actions" dock at the bottom:

- **Action Maps** on the left: add, remove, rename by double-click.
- **Actions** in the middle, with their bindings below. Composites (1D Axis, 2D Vector, Button With One/Two Modifiers) show their parts as children. The selector at the top right of this column shows only the bindings of one control scheme; schemes can also be added, edited and removed there.
- **Properties** on the right: the normal inspector for the selection (type, control type, interactions, processors, path, groups).
- **Listen** sets the path of the selected binding to the next key, mouse button or gamepad button pressed (Esc cancels).
- **Save Asset** or **Auto-Save** writes the file; structural changes can be undone with Ctrl+Z.

Limits: the paths of the parts of a composite and the groups (schemes) are entered as text or set with Listen. The editor exists only in the editor, not in the exported game.
