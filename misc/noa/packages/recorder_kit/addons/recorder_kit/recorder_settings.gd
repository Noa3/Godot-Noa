@tool
class_name RecorderSettings
extends Resource
## What to record and how. Used by [OfflineRecorder]; can be saved as a resource, or filled from command line
## arguments with [method apply_arguments].

enum Source {
	GAME, ## The game view, as the player sees it (the current camera, with all UI).
	CAMERA, ## A chosen camera ([member camera_path]), rendered in its own viewport at [member size].
	NODE, ## Only one node ([member node_path]) with its children, on a transparent background.
}

enum StartOn {
	TIME, ## At [member start_time] seconds of game time.
	MANUAL, ## When the script calls [method OfflineRecorder.start_recording].
	ANIMATION, ## When the AnimationPlayer at [member animation_player_path] starts playing.
}

enum StopOn {
	DURATION, ## After [member duration] seconds of recording.
	ANIMATION_END, ## When the AnimationPlayer at [member animation_player_path] stops.
	MANUAL, ## When the script calls [method OfflineRecorder.stop_recording].
}

@export var source: Source = Source.GAME
@export var camera_path: NodePath
@export var node_path: NodePath
## Output size in pixels. (0, 0) uses the size of the source. Up to 16384 per side, limited by the graphics card.
@export var size := Vector2i(0, 0)
@export var start_on: StartOn = StartOn.TIME
@export var start_time := 0.0
@export var animation_player_path: NodePath
@export var stop_on: StopOn = StopOn.DURATION
@export var duration := 5.0
## Render the scene this many times per movie frame and average (motion blur and antialiasing). 1 turns it off.
@export_range(1, 256) var samples_per_frame := 1
## Share of the frame time the shutter is open (1.0 = 360 degrees, 0.5 = 180 degrees, the film look).
@export_range(0.01, 1.0) var shutter := 1.0
## Extra frames rendered on a frozen game before each sample is taken. Needed for path tracing, TAA and other
## effects that build up over several frames.
@export_range(0, 4096) var settle_frames := 0
## Quit the game after the recording ends.
@export var quit_when_done := false
## MSAA of the capture viewport (CAMERA and NODE sources): 0 = off, 1 = 2x, 2 = 4x, 3 = 8x.
@export_range(0, 3) var msaa := 2


## Reads --record-* arguments (the part after "--" on the command line). Returns the names of the arguments it used.
## [codeblock]
## --record-source=game|camera:<path>|node:<path>
## --record-size=3840x2160
## --record-start=2.0           start at this game time (seconds)
## --record-start-animation=<AnimationPlayer path>
## --record-duration=15
## --record-stop-animation      stop when that animation player stops
## --record-samples=8           --record-shutter=0.5   --record-settle=16
## --record-msaa=2
## --record-quit                quit when the recording is done
## [/codeblock]
func apply_arguments(args: PackedStringArray) -> PackedStringArray:
	var used := PackedStringArray()
	for a in args:
		if not a.begins_with("--record-"):
			continue
		var key := a.get_slice("=", 0).trim_prefix("--record-")
		var value := a.get_slice("=", 1) if a.contains("=") else ""
		match key:
			"source":
				if value == "game":
					source = Source.GAME
				elif value.begins_with("camera:"):
					source = Source.CAMERA
					camera_path = NodePath(value.trim_prefix("camera:"))
				elif value.begins_with("node:"):
					source = Source.NODE
					node_path = NodePath(value.trim_prefix("node:"))
				else:
					push_warning("RecorderSettings: unknown --record-source=%s" % value)
			"size":
				var parts := value.to_lower().split("x")
				if parts.size() == 2:
					size = Vector2i(int(parts[0]), int(parts[1]))
			"start":
				start_on = StartOn.TIME
				start_time = float(value)
			"start-animation":
				start_on = StartOn.ANIMATION
				animation_player_path = NodePath(value)
			"duration":
				stop_on = StopOn.DURATION
				duration = float(value)
			"stop-animation":
				stop_on = StopOn.ANIMATION_END
			"samples":
				samples_per_frame = clampi(int(value), 1, 256)
			"shutter":
				shutter = clampf(float(value), 0.01, 1.0)
			"settle":
				settle_frames = maxi(int(value), 0)
			"msaa":
				msaa = clampi(int(value), 0, 3)
			"quit":
				quit_when_done = true
			_:
				push_warning("RecorderSettings: unknown argument %s" % a)
				continue
		used.append(a)
	return used
