@tool
class_name RpgmTilesetBuilder
extends RefCounted
## Baut aus den RPG-Maker-Tileset-Bildern ein Godot-TileSet. Es werden nur die Kacheln
## aufgenommen, die in den Karten wirklich vorkommen (Autotile-Formen werden aus den
## Viertelkacheln zusammengesetzt).

const ATLAS_COLUMNS := 16

var tileset_id: int
var tile_size: Vector2i
var sheet_names: Array = []
var flags: Array = []
var source_dir: String  # <projekt>/img/tilesets
var warnings: PackedStringArray = []

var _requested: Dictionary = {}  # Kachel-ID (oder -Schattenbits) -> Atlas-Index
var _order: Array[int] = []
var _sheets: Dictionary = {}  # Dateiname -> Image oder null

func _init(p_id: int, p_tile_size: int, p_sheet_names: Array, p_flags: Array, p_source_dir: String) -> void:
	tileset_id = p_id
	tile_size = Vector2i(p_tile_size, p_tile_size)
	sheet_names = p_sheet_names
	flags = p_flags
	source_dir = p_source_dir

## Gibt den Atlas-Index fuer eine Kachel-ID zurueck. Negative Werte stehen fuer
## Schatten-Viertel (-Bits, 1..15).
func request(id: int) -> int:
	if _requested.has(id):
		return _requested[id]
	var idx := _order.size()
	_requested[id] = idx
	_order.append(id)
	return idx

static func atlas_coords(idx: int) -> Vector2i:
	return Vector2i(idx % ATLAS_COLUMNS, idx / ATLAS_COLUMNS)

func requested_count() -> int:
	return _order.size()

func build() -> TileSet:
	var count := maxi(_order.size(), 1)
	var rows := (count + ATLAS_COLUMNS - 1) / ATLAS_COLUMNS
	var atlas := Image.create_empty(ATLAS_COLUMNS * tile_size.x, rows * tile_size.y, false, Image.FORMAT_RGBA8)
	for i in _order.size():
		var tile := _render(_order[i])
		if tile != null:
			atlas.blit_rect(tile, Rect2i(Vector2i.ZERO, tile_size), atlas_coords(i) * tile_size)
	var ts := TileSet.new()
	ts.tile_size = tile_size
	ts.add_custom_data_layer()
	ts.set_custom_data_layer_name(0, "rpgm_flags")
	ts.set_custom_data_layer_type(0, TYPE_INT)
	ts.add_custom_data_layer()
	ts.set_custom_data_layer_name(1, "rpgm_tile_id")
	ts.set_custom_data_layer_type(1, TYPE_INT)
	var src := TileSetAtlasSource.new()
	src.texture = ImageTexture.create_from_image(atlas)
	src.texture_region_size = tile_size
	ts.add_source(src, 0)
	for i in _order.size():
		var coords := atlas_coords(i)
		src.create_tile(coords)
		var td := src.get_tile_data(coords, 0)
		var id := _order[i]
		td.set_custom_data("rpgm_tile_id", id)
		td.set_custom_data("rpgm_flags", int(flags[id]) if id >= 0 and id < flags.size() else 0)
	return ts

func _sheet(index: int) -> Image:
	if index >= sheet_names.size():
		return null
	var name := str(sheet_names[index])
	if name == "":
		return null
	if _sheets.has(name):
		return _sheets[name]
	var img: Image = null
	var path := source_dir.path_join(name + ".png")
	if FileAccess.file_exists(path):
		img = Image.load_from_file(path)
		if img != null:
			img.convert(Image.FORMAT_RGBA8)
	else:
		for ext in ["rpgmvp", "png_"]:
			if FileAccess.file_exists(source_dir.path_join(name + "." + ext)):
				warnings.append("Tileset-Bild %s ist verschluesselt und wird nicht entschluesselt (Tileset %d)." % [name, tileset_id])
				break
		if img == null:
			warnings.append("Tileset-Bild fehlt: %s.png (Tileset %d)" % [name, tileset_id])
	_sheets[name] = img
	return img

func _render(id: int) -> Image:
	var tw := tile_size.x
	var th := tile_size.y
	if id < 0:
		return _render_shadow(-id)
	if id <= 0 or id >= RpgmTileRules.ID_END:
		return null
	var loc := RpgmTileRules.locate(id)
	var sheet := _sheet(loc.sheet)
	if sheet == null:
		return null
	var out := Image.create_empty(tw, th, false, Image.FORMAT_RGBA8)
	if loc.mode == RpgmTileRules.Mode.NORMAL:
		_blit(out, sheet, Rect2i(loc.x * tw, loc.y * th, tw, th), Vector2i.ZERO)
		return out
	var quarters := RpgmTileRules.quarters(loc.mode, RpgmTileRules.autotile_shape(id))
	var qw := tw / 2
	var qh := th / 2
	for q in 4:
		var src_pos := Vector2i(loc.x * tw + quarters[q].x * qw, loc.y * th + quarters[q].y * qh)
		_blit(out, sheet, Rect2i(src_pos, Vector2i(qw, qh)), Vector2i((q % 2) * qw, (q / 2) * qh))
	return out

func _render_shadow(bits: int) -> Image:
	var out := Image.create_empty(tile_size.x, tile_size.y, false, Image.FORMAT_RGBA8)
	var qw := tile_size.x / 2
	var qh := tile_size.y / 2
	for i in 4:
		if bits & (1 << i) != 0:
			out.fill_rect(Rect2i((i % 2) * qw, (i / 2) * qh, qw, qh), Color(0, 0, 0, 0.5))
	return out

func _blit(dst: Image, src: Image, rect: Rect2i, at: Vector2i) -> void:
	var clipped := rect.intersection(Rect2i(Vector2i.ZERO, src.get_size()))
	if clipped.size.x <= 0 or clipped.size.y <= 0:
		return
	dst.blit_rect(src, clipped, at + (clipped.position - rect.position))
