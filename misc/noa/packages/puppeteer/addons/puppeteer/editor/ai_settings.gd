@tool
class_name PuppeteerAiSettings
extends RefCounted
## The consent for the optional AI helper. It is OFF until a person turns it on in the Studio (Helper tab > Set up...), and the
## choice is stored in the Editor Settings of this computer, never in the project: nothing about it goes into version control,
## nothing about it is in an exported game, and Puppeteer contains no key, no model name and no address of any provider.
## Puppeteer never starts an agent and never sends anything anywhere: it writes a folder that the person gives to their own agent.
## Editor code: it is not part of an exported game.

const SETTING_ENABLED := "puppeteer/ai_helper/enabled"
const SETTING_WARNED := "puppeteer/ai_helper/first_send_confirmed"

## For tests and tools without an editor: when not empty, settings are read from and written to this dictionary.
static var override := {}
static var use_override := false


static func _read(key: String, default: Variant) -> Variant:
	if use_override or not Engine.is_editor_hint():
		return override.get(key, default)
	var settings: EditorSettings = EditorInterface.get_editor_settings()
	return settings.get_setting(key) if settings.has_setting(key) else default


static func _write(key: String, value: Variant) -> void:
	if use_override or not Engine.is_editor_hint():
		override[key] = value
		return
	EditorInterface.get_editor_settings().set_setting(key, value)


static func is_enabled() -> bool:
	return bool(_read(SETTING_ENABLED, false))


static func set_enabled(on: bool) -> void:
	_write(SETTING_ENABLED, on)


## Whether the warning before the first hand-over was confirmed (asked once per computer).
static func first_send_confirmed() -> bool:
	return bool(_read(SETTING_WARNED, false))


static func confirm_first_send() -> void:
	_write(SETTING_WARNED, true)


## What the person is told before turning the helper on (plain text; shown with tr()).
static func setup_text() -> String:
	return "\n".join([
		"The AI helper is optional and off until you turn it on here.",
		"",
		"What it does: it writes a folder with a task description and a copy of your figure. You give that folder to an AI agent "
		+ "of your own choice (for example one that runs in your terminal) and it writes its result back into the folder. "
		+ "Puppeteer shows you the result and nothing changes in your figure until you accept it.",
		"",
		"What it does not do: GodotN and Puppeteer never start an agent, never contact a service, never ask for or store a key, "
		+ "and contain no model or provider. Nothing of this is in your exported game.",
		"",
		"What you should know: the folder holds your description and a copy of your figure's data and pictures. Whatever agent "
		+ "and provider you give it to will see those, under their own terms. Keep keys and passwords out of the folder. "
		+ "The folder is ignored by version control and by GodotN's file scan.",
	])


## What the person is told before the first folder is written.
static func first_send_text() -> String:
	return "\n".join([
		"A folder with your description and a copy of this figure is about to be written to .puppeteer/commissions/ in your project.",
		"Puppeteer sends nothing anywhere. If you give the folder to an AI agent, that agent and its provider can read everything in it.",
		"Continue?",
	])
