@tool
class_name FluidSettings
extends Resource
## How a liquid behaves and looks. One resource per liquid; use the presets (water, slime, blood, lava, oil)
## or change every value. Meant to be shared by several FluidVolume3D / FluidVolume2D nodes.

enum Preset { WATER, OIL, BLOOD, SLIME, LAVA, CUSTOM }

@export_group("Body")
## Density in kg/m³ of the liquid in 3D. It decides how bodies float: a box that is lighter sinks until it displaces its own weight.
@export var density := 1000.0
## The same for 2D, in mass per square unit of the world (a 2D world is measured in pixels, so this is small).
## A RigidBody2D of mass 1 and 64 x 64 pixels floats about half submerged at 0.0005.
@export var density_2d := 0.001
## Distance between two particles in rest, in world units (meters in 3D, pixels in 2D when the 2D value is used).
## Smaller is finer and much more expensive: the cost grows with the cube of 1 / size in 3D.
@export_range(0.002, 2.0, 0.001, "or_greater") var particle_spacing := 0.02
@export_range(1.0, 100.0, 0.5, "or_greater") var particle_spacing_2d := 8.0

@export_group("Flow")
## How strongly neighboring particles share their velocity. 0 is thin as water, 1 is thick as honey.
@export_range(0.0, 1.0, 0.005) var viscosity := 0.02
## Pull between particles at the surface (surface tension, stickiness): beads and strings, slime, blobs. In m/s² (pixels/s² in 2D).
@export_range(0.0, 200.0, 0.1, "or_greater") var cohesion := 0.0
## How much liquid slows down along walls: 0 slides, 1 sticks.
@export_range(0.0, 1.0, 0.01) var wall_friction := 0.05
## Slows the whole liquid down a little (per second); keeps it from sloshing for ever.
@export_range(0.0, 5.0, 0.01) var damping := 0.05
## Multiplies gravity of the volume for this liquid (lava feels slow with a small value).
@export_range(0.0, 3.0, 0.01) var gravity_scale := 1.0

@export_group("Look")
## Colour of thin layers (how much light still passes).
@export var color := Color(0.30, 0.62, 0.85, 1.0)
## Colour of thick layers. The liquid fades towards it with the thickness.
@export var deep_color := Color(0.02, 0.10, 0.22, 1.0)
## How fast the liquid darkens with thickness (per unit of length, 3D). Larger is murkier.
@export_range(0.0, 200.0, 0.1, "or_greater") var absorption := 6.0
## Bends the picture behind the liquid (0 none).
@export_range(0.0, 1.0, 0.01) var refraction := 0.25
@export_range(0.0, 1.0, 0.01) var roughness := 0.04
## Fast moving liquid turns white at the surface.
@export_range(0.0, 1.0, 0.01) var foam := 0.4
## Light the liquid gives off by itself (lava). Colour of that light:
@export var glow_color := Color(1.0, 0.35, 0.05, 1.0)
@export_range(0.0, 16.0, 0.05) var glow_energy := 0.0
## Opaque liquids (blood, slime, lava) show no picture behind them.
@export_range(0.0, 1.0, 0.01) var opacity := 0.0

@export_group("Limits")
## Fastest a particle may move, in world units per second. Stops explosions from large forces.
@export_range(1.0, 1000.0, 0.5, "or_greater") var max_speed := 25.0
@export_range(10.0, 5000.0, 1.0, "or_greater") var max_speed_2d := 1500.0


static func water() -> FluidSettings:
	var s := FluidSettings.new()
	return s


static func oil() -> FluidSettings:
	var s := FluidSettings.new()
	s.density = 880.0
	s.density_2d = 0.0009
	s.viscosity = 0.12
	s.cohesion = 2.0
	s.wall_friction = 0.1
	s.color = Color(0.62, 0.45, 0.10)
	s.deep_color = Color(0.10, 0.05, 0.0)
	s.absorption = 14.0
	s.refraction = 0.18
	s.foam = 0.05
	return s


static func blood() -> FluidSettings:
	var s := FluidSettings.new()
	s.density = 1060.0
	s.density_2d = 0.00106
	s.viscosity = 0.1
	s.cohesion = 6.0
	s.wall_friction = 0.25
	s.color = Color(0.55, 0.02, 0.03)
	s.deep_color = Color(0.12, 0.0, 0.01)
	s.absorption = 60.0
	s.refraction = 0.05
	s.roughness = 0.10
	s.foam = 0.0
	s.opacity = 0.85
	return s


static func slime() -> FluidSettings:
	var s := FluidSettings.new()
	s.density = 1100.0
	s.density_2d = 0.0011
	s.viscosity = 0.55
	s.cohesion = 18.0
	s.wall_friction = 0.55
	s.damping = 0.4
	s.color = Color(0.35, 0.85, 0.15)
	s.deep_color = Color(0.05, 0.30, 0.02)
	s.absorption = 30.0
	s.refraction = 0.12
	s.roughness = 0.08
	s.foam = 0.0
	s.opacity = 0.35
	return s


static func lava() -> FluidSettings:
	var s := FluidSettings.new()
	s.density = 2700.0
	s.density_2d = 0.0027
	s.viscosity = 0.85
	s.cohesion = 10.0
	s.wall_friction = 0.7
	s.damping = 0.8
	s.gravity_scale = 0.8
	s.color = Color(1.0, 0.45, 0.05)
	s.deep_color = Color(0.45, 0.04, 0.0)
	s.absorption = 80.0
	s.refraction = 0.0
	s.roughness = 0.6
	s.foam = 0.0
	s.opacity = 1.0
	s.glow_color = Color(1.0, 0.30, 0.03)
	s.glow_energy = 3.0
	return s


static func from_preset(preset: Preset) -> FluidSettings:
	match preset:
		Preset.OIL:
			return oil()
		Preset.BLOOD:
			return blood()
		Preset.SLIME:
			return slime()
		Preset.LAVA:
			return lava()
	return water()
