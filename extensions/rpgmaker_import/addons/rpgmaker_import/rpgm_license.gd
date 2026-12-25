@tool
class_name RpgmLicense
extends RefCounted
## Lizenzhinweise und Erkennung der mitgelieferten Standardgrafiken/-sounds (RTP bzw. "Company Assets").
## Stand der Pruefung siehe docs/godot-noa/rpgmaker-import.md. Kurz: Die Nutzungsbedingungen
## von RPG Maker MV und MZ beschraenken die mitgelieferten Materialien auf Spiele, die mit RPG Maker
## gemacht wurden; neuere Material-Bedingungen erlauben Ausnahmen. Welche Bedingungen gelten, haengt von
## Version und Kaufstand ab. Deshalb ueberspringt der Importer erkannte Standard-Assets standardmaessig.

const ENCRYPTED_EXTENSIONS := ["rpgmvp", "rpgmvm", "rpgmvo", "png_", "m4a_", "ogg_"]

const NOTICE := """Dieser Import kopiert nur Dateien aus deinem eigenen, editierbaren RPG-Maker-Projektordner.
Die von RPG Maker mitgelieferten Standardgrafiken und -sounds (RTP / "Company Assets") duerfen je nach
Version und Lizenz nur in Spielen verwendet werden, die mit RPG Maker erstellt wurden.
Pruefe die Nutzungsbedingungen deiner Version, bevor du solche Dateien in einem Godot-Spiel auslieferst.
Plugins (JavaScript) werden nicht uebernommen. Verschluesselte Spiele werden nicht entschluesselt."""

var _rtp_hashes: Dictionary = {}  # Dateiname (klein) -> { md5: true }
var rtp_file_count: int = 0

## Liest einen vom Nutzer angegebenen Ordner mit den Standard-Assets (z. B. der installierte
## RTP-Ordner) und merkt sich Dateiname + MD5, um gleiche Dateien im Projekt zu erkennen.
func load_rtp_folder(dir: String) -> void:
	_rtp_hashes.clear()
	rtp_file_count = 0
	if dir == "":
		return
	_scan(dir)

func _scan(dir: String) -> void:
	var da := DirAccess.open(dir)
	if da == null:
		return
	for f in da.get_files():
		var key := f.to_lower()
		if not _rtp_hashes.has(key):
			_rtp_hashes[key] = {}
		_rtp_hashes[key][FileAccess.get_md5(dir.path_join(f))] = true
		rtp_file_count += 1
	for sub in da.get_directories():
		_scan(dir.path_join(sub))

func is_default_asset(file: String) -> bool:
	var key := file.get_file().to_lower()
	if not _rtp_hashes.has(key):
		return false
	return _rtp_hashes[key].has(FileAccess.get_md5(file))

static func is_encrypted_file(file: String) -> bool:
	return file.get_extension().to_lower() in ENCRYPTED_EXTENSIONS
