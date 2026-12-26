@tool
class_name TextureGraphCache
extends Resource
## One finished generation, stored under user:// so the next start can skip the GPU work.
## Images keep their format (16 bit height stays 16 bit) and mipmaps.

const FOLDER : String = "user://noa_texture_cache"

@export var key : String = ""
@export var size : int = 0
@export var images : Dictionary = {}
@export var material_parameters : Dictionary = {}

static func path_for(cache_key : String) -> String:
	return FOLDER.path_join(cache_key + ".res")

static func load_entry(cache_key : String) -> TextureGraphCache:
	var path : String = path_for(cache_key)
	if not FileAccess.file_exists(path):
		return null
	var entry = ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_IGNORE)
	if entry is TextureGraphCache and entry.key == cache_key:
		return entry
	return null

func save_entry() -> void:
	DirAccess.make_dir_recursive_absolute(FOLDER)
	ResourceSaver.save(self, path_for(key), ResourceSaver.FLAG_COMPRESS)

static func clear_all() -> void:
	var dir : DirAccess = DirAccess.open(FOLDER)
	if dir == null:
		return
	for f in dir.get_files():
		dir.remove(f)
