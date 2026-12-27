extends RefCounted
## Never called. It names the engine classes the game creates from code or looks
## up by name, so the slim-template scan (build.sh) keeps them in the web template.

static func _keep() -> Array:
	return [
		Label3D, GPUParticles3D, ParticleProcessMaterial, MeshInstance3D, MultiMeshInstance3D, MultiMesh, QuadMesh,
		SphereMesh, BoxMesh, CylinderMesh, CapsuleMesh, TorusMesh, ArrayMesh, SurfaceTool, StandardMaterial3D,
		ShaderMaterial, Shader, Sky, WorldEnvironment, Environment, DirectionalLight3D, OmniLight3D, Camera3D,
		AudioStreamPlayer, AudioStreamPlayer3D, AudioStreamWAV, AudioStreamOggVorbis, AudioStreamGenerator,
		AudioStreamPolyphonic, AudioEffectLowPassFilter, AudioEffectReverb, AudioEffectLimiter, Control, Label,
		Button, LineEdit, Panel, PanelContainer, VBoxContainer, HBoxContainer, MarginContainer, ColorRect,
		TextureRect, TextureButton, CanvasLayer, StyleBoxFlat, StyleBoxEmpty, GradientTexture2D, Gradient,
		ImageTexture, Image, NoiseTexture2D, FastNoiseLite, Tween, Timer, InputEventScreenTouch,
		InputEventScreenDrag, InputEventMouseMotion, InputEventMouseButton, InputEventKey, Theme, SystemFont,
		FontVariation, RichTextLabel, OptionButton, CheckButton, HSlider, ProgressBar, TextureProgressBar,
		CanvasItemMaterial, OggPacketSequence, ConfigFile, GradientTexture1D, FileAccess, Curve, CurveTexture, JavaScriptBridge, ImmediateMesh,
		VisibleOnScreenNotifier3D, RandomNumberGenerator, Node3D, SubViewport,
	]
