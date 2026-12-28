class_name SoftTissue
extends RefCounted
## Material presets for soft regions and soft objects: how fast a region wobbles, how quickly it
## settles, how well it keeps its volume and how far it may leave the skeleton's pose.
##
## The numbers are physical in spirit, so that they can be reasoned about: [code]frequency[/code] is
## the Hz at which the tissue swings when it is let go (a lightly held layer of fat: 2 to 3 Hz,
## muscle: 8 Hz and more), [code]damping[/code] is how many times per second the swing loses most of
## its speed, [code]density[/code] is kilograms per cubic metre.

enum Kind { FAT_SOFT, FAT_FIRM, MUSCLE, SKIN_TIGHT, JELLY, RUBBER, CUSTOM }

## Per kind: density (kg/m3), frequency (Hz, the swing on the spring to the pose),
## edge_frequency and volume_frequency (Hz, how stiff the lattice itself is against stretching and
## against squeezing: much higher than the swing, or the tissue stays rigid), damping (1/s),
## max_offset (in cell sizes: how far a particle may leave the pose that the skeleton gives it),
## gravity (share of the pose-relative gravity that acts).
const TABLE := {
	Kind.FAT_SOFT: {"density": 900.0, "frequency": 2.6, "edge_frequency": 7.0, "volume_frequency": 16.0, "damping": 3.5, "max_offset": 1.6, "gravity": 1.0},
	Kind.FAT_FIRM: {"density": 950.0, "frequency": 4.2, "edge_frequency": 10.0, "volume_frequency": 22.0, "damping": 5.0, "max_offset": 1.2, "gravity": 1.0},
	Kind.MUSCLE: {"density": 1060.0, "frequency": 7.5, "edge_frequency": 18.0, "volume_frequency": 40.0, "damping": 8.0, "max_offset": 0.7, "gravity": 0.6},
	Kind.SKIN_TIGHT: {"density": 1000.0, "frequency": 10.0, "edge_frequency": 24.0, "volume_frequency": 50.0, "damping": 10.0, "max_offset": 0.45, "gravity": 0.5},
	Kind.JELLY: {"density": 1000.0, "frequency": 1.8, "edge_frequency": 5.0, "volume_frequency": 14.0, "damping": 1.6, "max_offset": 3.0, "gravity": 1.0},
	Kind.RUBBER: {"density": 1100.0, "frequency": 5.5, "edge_frequency": 12.0, "volume_frequency": 30.0, "damping": 2.2, "max_offset": 2.0, "gravity": 1.0},
}


## The parameters of [param kind] as a Dictionary (a copy; CUSTOM gives soft fat).
static func get_parameters(kind: Kind) -> Dictionary:
	if TABLE.has(kind):
		return (TABLE[kind] as Dictionary).duplicate()
	return (TABLE[Kind.FAT_SOFT] as Dictionary).duplicate()


static func kind_name(kind: Kind) -> String:
	return String(Kind.find_key(kind)).capitalize()
