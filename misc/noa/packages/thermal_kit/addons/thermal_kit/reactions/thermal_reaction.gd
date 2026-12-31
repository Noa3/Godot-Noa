class_name ThermalReaction
extends Resource
## Base class of everything a [ThermalRule] can do while it is active. There are two kinds:
##
## [b]Value reactions[/b] return a non-empty [method get_key]. They change one value (a property of something): the governor
## remembers the value from before the first reaction touched it (the baseline), asks [method target_value] what the value should be
## now, writes it, and gives the baseline back when no active rule wants the key anymore. When two active rules want the same key, only
## the one of the rule with the higher [member ThermalRule.min_level] counts. When the game itself changes the value in
## between (the player picks another resolution in the menu), that new value becomes the baseline and the reaction applies on top of it.
##
## [b]Event reactions[/b] return an empty key and do their own thing in [method apply], [method tick] and [method restore].
## To react with your own code, extend this class and override those three; or just connect to the governor's signals.

## Key of the value this reaction controls. An empty key makes it an event reaction. The key is asked again at every poll;
## it may change when the situation changes (the governor then gives the old value back and takes the new one).
func get_key() -> String:
	return ""


## Short text for the report.
func describe() -> String:
	return get_class()


## Value reactions: the value now, or null when the target does not exist (then nothing happens, and the report says why).
func read(_governor: Node) -> Variant:
	return null


## Value reactions: sets the value.
func write(_governor: Node, _value: Variant) -> void:
	pass


## Like [method read], for the value that was registered under [param key]. The governor uses this when it gives a value back, because a
## reaction whose key can change (see [ThermalReactionResolution]) has to read and write the old place, not the new one.
## Reactions with a fixed key do not override it.
func read_key(governor: Node, _key: String) -> Variant:
	return read(governor)


## Like [method write], for the value registered under [param key].
func write_key(governor: Node, _key: String, value: Variant) -> void:
	write(governor, value)


## Value reactions: what the value becomes while the rule is active, given the value from before.
func target_value(baseline: Variant) -> Variant:
	return baseline


## Event reactions: the rule just became active.
func apply(_governor: Node) -> void:
	pass


## Event reactions: called at every poll while the rule is active (pick up new nodes here).
func tick(_governor: Node) -> void:
	pass


## Event reactions: the rule just ended.
func restore(_governor: Node) -> void:
	pass


## Why this reaction does nothing right now, or "" when it works.
func problem(_governor: Node) -> String:
	return ""
