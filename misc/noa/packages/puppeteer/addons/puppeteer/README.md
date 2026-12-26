# Puppeteer

Animated 2D figures with an open format, for Godot-Noa. A figure is layered art on meshes with sliders ("parameters")
that blend key shapes (turn the head, open the mouth, close the eyes), deformers, masks, draw order, spring physics for
hair and leaves, expressions and motions. It is the same idea as Live2D, with its own `.puppet` format (see
[FORMAT.md](FORMAT.md)) that needs no third-party software and no licence.

## Use it

1. Install the package (package manager, **Extensions...**) and enable the plugin **Puppeteer** in Project Settings > Plugins.
2. Put a `.puppet` file and its pictures into the project. Godot imports it as a scene.
3. Drop that scene into a 2D scene. The root is a `PuppeteerFigure`.
4. In the Inspector the figure shows every slider of the model, grouped (Head, Eyes, Mouth, ...), with its real range
   and default. Change a slider and the figure moves in the editor. The Revert arrow goes back to the default.

```gdscript
@onready var figure: PuppeteerFigure = $Pomi

func _ready() -> void:
    figure.set_parameter("head_angle_x", 20.0)           # or figure.set("parameters/head_angle_x", 20.0)
    figure.expression = "happy"
    figure.play_motion("nod")
    figure.hit_area_pressed.connect(func(area, pos): print("poked ", area))
```

- **AnimationPlayer:** every slider is the property `parameters/<id>`, every part's opacity is `parts/<id>/opacity`.
  Key them like any other property.
- **Expressions and motions** are listed in the Inspector (`expression`, `autoplay_motion`) and in scripts
  (`get_expressions()`, `get_motions()`). They mix over the slider values; the values you set are not overwritten.
- **Life:** `auto_blink`, `auto_breath`, `look_at_mouse` (eyes and head follow the pointer) and `lip_sync_bus` (the
  loudness of an audio bus moves the mouth) work on any figure that names its standard sliders.
- **Hit areas:** `get_hit_area_at(point)` and the signal `hit_area_pressed` tell which part of the figure was clicked.

## Demo

`demo/puppeteer_demo.tscn` shows the figure Pomi with a panel built from the figure's own slider list, the expressions
and the motions. Pomi is an original design painted and rigged by `demo/make_pomi.gd` (run it to make the files again);
the package contains no art from anyone else.

## Measured cost

See `docs/godot-noa/PUPPETEER.md` in the repository: time per figure and frame, draw calls and how masks are drawn.

## Other kinds of figures

`PuppeteerFigure` talks to a `PuppeteerBackend`. Puppeteer's own player is one backend; another system can be added by
deriving from `PuppeteerBackend` and registering it in `PuppeteerFigure.backend_factories`. Inspector, scripts and
AnimationPlayer then work the same for it. A backend for playing Live2D Cubism models through Live2D's own SDK is planned
(the developer downloads the SDK from Live2D and accepts Live2D's terms there; nothing of Live2D is part of this package).
