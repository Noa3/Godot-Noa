# Eingabe wie in Unity: altes und neues System

Godot hat `Input` und `InputMap`: Aktionen mit einer Liste von Tasten. Wer von Unity kommt, kennt
zwei Systeme, und beide gibt es hier, ohne dass Godots eigene Eingabe wegfällt. Alles liegt im
optionalen Modul `input_system`. Es fällt aus Spielen heraus, die keine seiner Klassen benutzen
(`module_input_system_enabled=no` schaltet es ganz ab).

| Unity | Godot-Noa | Stand |
|---|---|---|
| Input Manager (`Input.GetAxis`, `GetButton`, `GetKey`, Achsen in den Projekteinstellungen) | `InputManager` | PR A (PR 237) |
| Input System (Action-Asset, Action Maps, Bindings, Composites, Prozessoren, Interaktionen) | `InputActionSet` und Verwandte | PR B (dieser Stand) |
| `PlayerInput`, Control Schemes, mehrere lokale Spieler | `InputPlayer`, `InputPlayerManager` | PR C (dieser Stand) |
| Rebinding mit Speichern, Tastensymbole je Gerät | `InputRebindOperation`, Overrides am Binding, `InputGlyphs`, `InputGlyphSet` | PR D (dieser Stand) |
| Editor für das Action-Asset | | PR E |
| Import (`InputManager.asset`, `.inputactions`) | Importer-Thread, Format siehe unten | mit PR B/E |

Beide Systeme lesen denselben Zustand (Tasten, Maus, Gamepad). Man kann in einem Spiel mischen.

## Altes System: `InputManager`

Ein Singleton, aus GDScript und C# gleich erreichbar:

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
| `GetKey(KeyCode)` / `GetKey("space")` | `get_key(Key)` / `get_key_by_name("space")` (jeweils auch `_down`, `_up`) |
| `GetMouseButton(0)` | `get_mouse_button(0)` (auch `_down`, `_up`) |
| `anyKey` / `anyKeyDown` | `is_any_key_pressed()` / `is_any_key_down()` |
| `mouseScrollDelta` | `get_mouse_scroll_delta()` |
| `GetJoystickNames()` | `get_joystick_names()` |

### Achsen

Die Achsen stehen in der Projekteinstellung `input_manager/axes` (Projekteinstellungen, Bereich
Input Manager). Es ist eine Liste von Einträgen mit denselben Feldern wie im Unity-Input-Manager:

`name`, `descriptive_name`, `descriptive_negative_name`, `negative_button`, `positive_button`,
`alt_negative_button`, `alt_positive_button`, `gravity`, `dead`, `sensitivity`, `snap`, `invert`,
`type` (0 Taste/Maus-Taste, 1 Mausbewegung, 2 Stick-Achse), `axis`, `joy_num`.

Ohne eigene Einstellung gelten die üblichen Voreinstellungen: Horizontal, Vertical, Fire1 bis Fire3,
Jump, Mouse X, Mouse Y, Mouse ScrollWheel, Submit, Cancel, jeweils für Tastatur, Maus und Gamepad.
Mehrere Achsen dürfen denselben Namen tragen, es gilt der stärkste Wert.

Die Tastennamen sind die aus dem Input Manager: `a`, `left shift`, `space`, `return`, `enter`
(Ziffernblock), `[3]`, `f5`, `page up`, `mouse 1`, `joystick button 0`, `joystick 2 button 3`.

Verhalten wie dort: Eine Taste-Achse läuft mit `sensitivity` pro Sekunde zum Ziel und fällt mit
`gravity` zurück; `snap` setzt beim Richtungswechsel auf 0; `dead` schneidet kleine Werte ab;
Mausachsen liefern die Bewegung dieses Frames in Pixeln mal `sensitivity` (nach oben ist positiv,
das Mausrad liefert 0,1 je Raste); Stick-Achsen folgen der Windows-Belegung (0 und 1 linker Stick,
2 beide Trigger zusammen, 3 und 4 rechter Stick, 5 und 6 Steuerkreuz, 8 und 9 die Trigger einzeln).

### Anschluss an Godots Aktionen

Ist ein Name keine Achse, aber eine Godot-Aktion, wird die Aktion gelesen. So bleiben `InputMap`-Aktionen
nutzbar, auch aus Code, der in Unity-Schreibweise geschrieben ist.

### Zeitpunkt

Der Manager startet erst bei der ersten Benutzung: Bis dahin gibt es keinen internen Knoten und keine
Arbeit pro Frame (ein Spiel, das ihn nie anfasst, zahlt nichts). Benutzung heißt: die erste Abfrage von Achse,
Taste, Maus oder Touch, das erste `set_axes()`, ein aktiviertes Aktions-Set, eine laufende Rebind-Operation oder
ein eingetragenes `input_actions/project_actions` (dann ab dem ersten Frame). Nur Nachschlagen
(`has_axis`, `get_axis_names`, `get_axes`) startet ihn nicht. Der Knoten entsteht am Ende des Frames der ersten
Benutzung.

Ab da stimmen `get_*_down` und `get_*_up` für genau den Frame, in dem das Ereignis eintraf, auch wenn in den
Frames davor niemand gefragt hat (der Manager sieht die Ereignisse über den internen Knoten), und Achsen machen
jeden Frame genau einen Schritt, auch ohne Abfrage. Im Frame der allerersten Benutzung (und davor) sind `_down`,
`_up` und die Mausdeltas leer, weil noch kein Ereignis aufgezeichnet wurde; Achsenwerte und gehaltene Tasten
(`get_axis`, `get_button`, `get_key`) sind auch dort richtig, sie lesen den Zustand direkt.

### Grenzen

- Godot meldet linke und rechte Umschalt-/Strg-/Alt-Taste als eine Taste; `left shift` und `right shift`
  sind hier gleich.
- Buchstaben gelten nach dem Tastenaufdruck der Belegung (wie bei Unity), nicht nach der Position der Taste.
- Touch-Eingaben des alten Systems (`touchCount`, `GetTouch`) gibt es hier nicht; dafür Godots `InputEventScreenTouch`.

## Neues System: `InputActionSet`

Ein Action-Asset mit Maps (`Player`, `UI`, `Vehicle` ...), Actions, Bindings und Control Schemes.
Die Datei `.inputactions` ist JSON im selben Aufbau wie in Unity (`maps`, `actions`, `bindings`,
`controlSchemes`), eine solche Datei lässt sich also unverändert laden und speichern.
(`load("res://Controls.inputactions")`, `ResourceSaver.save(...)`.) Man kann das Asset auch im Code bauen.

```gdscript
var controls: InputActionSet = load("res://Controls.inputactions")
controls.enable()                       # ab jetzt wird jeden Frame vor allen anderen Knoten aktualisiert
var move: InputAction = controls.find_action("Player/Move")
var jump: InputAction = controls.find_action("Jump")
jump.performed.connect(func(ctx): player.jump())

func _process(delta):
    var v: Vector2 = move.read_value()      # y zeigt nach oben, wie bei Sticks in Unity
    if jump.was_pressed_this_frame(): ...
```

Im Code bauen:

```gdscript
var set := InputActionSet.new()
var map := set.add_action_map("Player")
map.add_action("Move", InputAction.TYPE_VALUE).expected_control_type = "Vector2"
map.add_composite("Move", "2DVector(mode=2)", {"up": "<Keyboard>/w", "down": "<Keyboard>/s", "left": "<Keyboard>/a", "right": "<Keyboard>/d"}, "Keyboard")
map.add_binding("Move", "<Gamepad>/leftStick", "Gamepad")
set.add_control_scheme("Keyboard"); set.add_control_scheme("Gamepad")
set.enable()
```

| Unity | Godot-Noa |
|---|---|
| `InputActionAsset`, `Instantiate()` | `InputActionSet`, `instantiate()` (eigene Kopie mit eigenem Zustand, z. B. je Spieler) |
| `InputActionMap.Enable()/Disable()` | `InputActionMap.enable()/disable()` |
| `action.ReadValue<T>()` | `read_value()` (float oder Vector2) |
| `IsPressed()`, `WasPressedThisFrame()`, `WasReleasedThisFrame()`, `WasPerformedThisFrame()` | `is_pressed()`, `was_pressed_this_frame()`, ... |
| `started`, `performed`, `canceled` | Signale `started`, `performed`, `canceled` mit `InputActionContext` |
| Action-Typen Value, Button, PassThrough | `InputAction.TYPE_VALUE`, `TYPE_BUTTON`, `TYPE_PASS_THROUGH` |
| Control Schemes, Binding Groups | `InputControlScheme`, `set_active_control_scheme()`, Gruppen am Binding |

**Pfade der Controls:** `<Keyboard>/space`, `<Keyboard>/leftArrow`, `<Keyboard>/anyKey`, `<Mouse>/leftButton`,
`<Mouse>/delta` (und `/x`, `/y`), `<Mouse>/scroll`, `<Mouse>/position`, `<Gamepad>/buttonSouth` (auch `a`, `cross` ...),
`<Gamepad>/leftStick` (und `/up`, `/x` ...), `<Gamepad>/dpad`, `<Gamepad>/leftTrigger`, `<Touchscreen>/primaryTouch/press|position|delta`,
`<Pointer>/position`, `<Pointer>/press` und die Nutzungen `*/{Submit}`, `*/{Cancel}`, `*/{PrimaryAction}`, `*/{SecondaryAction}`.
Tasten gelten nach ihrer Position auf der Tastatur, nicht nach dem Aufdruck.

**Composites:** `1DAxis`, `2DVector(mode=0|1|2)` (normalisiert, digital, analog), `ButtonWithOneModifier`, `ButtonWithTwoModifiers`.

**Prozessoren:** `invert`, `invertVector2`, `scale`, `scaleVector2`, `clamp`, `normalize`, `normalizeVector2`, `axisDeadzone`, `stickDeadzone`.

**Interaktionen:** `press(behavior)`, `hold(duration)`, `tap(duration)`, `slowTap(duration)`, `multiTap(tapTime,tapDelay,tapCount)`.

### Unterschiede, die man kennen sollte
- Vector2-Werte haben `y` nach oben (Stick, Steuerkreuz, Mausbewegung, 2D-Composites), anders als Godots `Input.get_vector`.
- `<Mouse>/position` ist in Godot-Koordinaten (Ursprung oben links), das Mausrad liefert 1 je Raste.
- Interaktionen am Binding werden zu denen der Action hinzugefügt (sie gelten für die ganze Action), nicht nur für dieses Binding.
- Godot meldet linke und rechte Umschalt-/Strg-/Alt-Taste als eine Taste.
- Noch nicht in diesem Stand: Editor (PR E).

## Spieler: `InputPlayer` und `InputPlayerManager`

`InputPlayer` (Knoten) macht beim Eintritt in den Baum eine eigene Kopie seines `actions`-Assets (oder des
Projekt-Assets), aktiviert die Start-Map und das Start-Control-Scheme und liest nur seine Geräte. Die Aktionen
meldet er über Signale (`action_started`, `action_performed`, `action_canceled`) oder, mit
`notification_behavior = Call Methods`, durch Aufruf von `on_<aktionsname>(context)` am Elternknoten
(`FireWeapon` ruft `on_fire_weapon`).

```gdscript
# Player.gd, Kind-Knoten InputPlayer mit gesetztem Asset und Call Methods
func on_move(ctx): direction = ctx.get_value()      # Vector2, y nach oben
func on_jump(ctx): jump()
```

- `switch_current_action_map("UI")` schaltet die Map um (Player aus, UI an), `deactivate_input()` schaltet alles ab.
- Automatisches Umschalten: Wird ein Gerät benutzt, das zu einem anderen Control Scheme gehört (Tastatur, dann Gamepad),
  wechselt der Spieler Scheme und Gerät (`auto_switch_control_schemes`, Signal `control_scheme_changed`).
- Verliert ein Spieler sein Gamepad, kommt `device_lost`, beim Wiederanstecken `device_regained`.

`InputPlayerManager` lässt Spieler beitreten: Wird auf einem Gerät, das noch kein Spieler benutzt, eine Taste oder ein
Knopf gedrückt, entsteht aus `player_scene` ein neuer Spieler mit genau diesem Gerät (je Gamepad einer, Tastatur und Maus
zusammen als ein Gerät), bis `max_player_count`. `join_player()`, `leave_player()` und die Signale `player_joined`/`player_left`
gibt es auch für den manuellen Weg. Geteilte Bildschirme (Split-Screen) gehören nicht dazu.

**Projekt-Asset:** Die Projekteinstellung `input_actions/project_actions` nennt ein `.inputactions`-Asset, das beim
Spielstart aktiviert wird (`InputManager.get_project_actions()`); ein `InputPlayer` ohne eigenes Asset nutzt eine Kopie davon.

## Rebinding und Symbole

**Neu belegen:** `InputRebindOperation` wartet auf die nächste Eingabe (Taste, Maustaste, Gamepad-Knopf, Stick weit genug
bewegt) und legt sie auf ein Binding. Das Ereignis wird verbraucht, kein anderer Knoten reagiert auf die gewählte Taste.
Escape bricht ab (`cancel_paths`), `excluded_paths` und `allowed_device_classes` schränken ein.

```gdscript
var op := InputRebindOperation.new()
op.binding = jump_action.get_bindings()[0]
op.completed.connect(func(path): button.text = InputGlyphs.get_display_name(path))
op.start()
```

Die gewählte Taste steht als **Override** am Binding (`override_path`); die Asset-Datei bleibt unverändert, und
`remove_override()` stellt die Voreinstellung wieder her. Speichern und Laden:
`save_binding_overrides_as_json()` / `load_binding_overrides_from_json()` (Text, lässt sich in den Spielstand legen) oder
`save_binding_overrides()` / `load_binding_overrides()` (Datei, Voreinstellung `user://input_bindings.json`).
`find_bindings_with_path()` zeigt doppelt belegte Tasten. Kopien (`instantiate()`, `InputPlayer`) übernehmen die Overrides.

**Namen und Symbole:** `InputGlyphs.get_display_name(path, style)` gibt kurze Namen für Eingabeaufforderungen ("Space", "A",
"Cross", "ZR", "Left Stick Up"); `get_style_for_device(device)` erkennt Xbox, PlayStation, Nintendo oder generisch am Namen
des Gamepads. `InputAction.get_display_string(group, style)` gibt die Taste, die gerade eine Aktion auslöst ("W/S/A/D" bei
einem Composite). `InputGlyphs.get_glyph_id(path, style)` liefert Ids wie `playstation/button_south`; ein `InputGlyphSet`
ordnet ihnen Texturen zu. Bilder von Knöpfen liefert die Engine nicht mit, ein freies Symbolpaket lässt sich als
Erweiterung anbieten.

## Editor für `.inputactions`

Ein Doppelklick auf eine `.inputactions`-Datei im Dateisystem öffnet unten das Dock „Input Actions“. Es ist wie der Editor des Unity Input Systems aufgebaut:

- **Action Maps** links: hinzufügen, entfernen, per Doppelklick umbenennen.
- **Actions** in der Mitte, darunter ihre Bindings. Composites (1D Axis, 2D Vector, Button With One/Two Modifiers) haben ihre Teile als Unterpunkte. Über die Auswahl oben rechts in dieser Spalte zeigt man nur die Bindings eines Control Schemes; dort lassen sich Schemes auch hinzufügen, bearbeiten und entfernen.
- **Properties** rechts: der normale Inspektor für die Auswahl (Typ, Control Type, Interaktionen, Prozessoren, Pfad, Gruppen).
- **Listen** setzt den Pfad des gewählten Bindings auf die nächste gedrückte Taste, Maustaste oder Gamepad-Taste (Esc bricht ab).
- **Save Asset** oder **Auto-Save** schreibt die Datei; Änderungen an der Struktur lassen sich mit Strg+Z zurücknehmen.

Grenzen: Die Pfade der Teile eines Composites und die Gruppen (Schemes) trägt man als Text ein oder setzt sie mit Listen. Der Editor erscheint nur im Editor, nicht im exportierten Spiel.
