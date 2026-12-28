class_name ThermalSource
extends Resource
## Base class of the places a heat reading comes from. A [ThermalProfile] lists the sources it wants;
## the [ThermalGovernor] polls them. Write your own source by extending this class.

## A source that is switched off is never polled and does not appear in the report.
@export var enabled: bool = true


## Short stable name, shown in the report and in readings.
func get_id() -> String:
	return "source"


## True when the values come from a sensor or a system report, false when they are inferred or simulated.
func is_real_sensor() -> bool:
	return true


## Called once when the governor starts. Look things up here, not in the constructor.
func start(_governor: Node) -> void:
	pass


## Called every frame with the unscaled frame time in seconds. Most sources do nothing here.
func frame(_delta: float) -> void:
	pass


## Called every poll interval (one second by default). Returns a [ThermalReading]; never null.
## When the platform has nothing to offer return [method ThermalReading.unavailable] with the reason.
func poll() -> ThermalReading:
	return ThermalReading.unavailable(get_id(), "not implemented")
