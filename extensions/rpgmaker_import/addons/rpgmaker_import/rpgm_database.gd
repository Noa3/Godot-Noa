extends Resource
## Importierte RPG-Maker-Datenbank. `tables` bildet den Dateinamen ohne Endung auf den
## Inhalt der JSON-Datei ab, z. B. tables["Actors"][1]["name"].

@export var engine: String = ""
@export var tables: Dictionary = {}
