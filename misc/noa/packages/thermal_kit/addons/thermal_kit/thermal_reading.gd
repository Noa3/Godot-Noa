class_name ThermalReading
extends RefCounted
## One measurement of the device's heat state, from one source.

## [member ThermalLevel] 0 to 4.
var level: int = ThermalLevel.NORMAL
## Hottest relevant temperature in degrees Celsius, NAN when the source does not know it.
var temperature_c: float = NAN
## Android's thermal headroom forecast: 0 cool, 1 reaches severe throttling. NAN when unknown.
var headroom: float = NAN
## Id of the source that made the reading.
var source: String = ""
## True for a real sensor or system report, false for a guess (frame-time pressure) or a simulation.
var real: bool = true
## False when the source cannot deliver anything on this device. The other fields mean nothing then.
var available: bool = true
## True for a simulated value that replaces every other source while it is active.
var overrides: bool = false
## Free text for the report ("API 28, thermal status needs 29", "read 4 sensors").
var note: String = ""
## Source specific extras (frame time, bottleneck, sensor names).
var extra: Dictionary = {}


static func unavailable(p_source: String, p_note: String) -> ThermalReading:
	var r := ThermalReading.new()
	r.source = p_source
	r.available = false
	r.note = p_note
	return r


func to_dict() -> Dictionary:
	return {
		"level": level,
		"level_name": ThermalLevel.name_of(level),
		"temperature_c": temperature_c,
		"headroom": headroom,
		"source": source,
		"real": real,
		"available": available,
		"overrides": overrides,
		"note": note,
		"extra": extra,
	}
