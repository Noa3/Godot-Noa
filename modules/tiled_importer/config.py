def is_enabled():
    from SCons.Script import ARGUMENTS

    # Tiled maps are imported into normal scenes and tile sets in the editor, so a game does not need this
    # module. Export templates only contain it when built with module_tiled_importer_enabled=yes
    # (for games that parse Tiled files at runtime).
    return ARGUMENTS.get("target", "editor") == "editor"


def can_build(env, platform):
    # Tile maps and tile sets: without the tilemap module this module has nothing to work on and drops out.
    env.module_add_dependencies("tiled_importer", ["tilemap"])
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "TiledAnimation",
        "TiledChunk",
        "TiledEnumDefinition",
        "TiledEnumValue",
        "TiledFrame",
        "TiledGrid",
        "TiledLayer",
        "TiledMap",
        "TiledObject",
        "TiledProject",
        "TiledProjectData",
        "TiledProjectFolder",
        "TiledProjectPropertyTypes",
        "TiledProperty",
        "TiledTerrain",
        "TiledText",
        "TiledTile",
        "TiledClass",
        "TiledTileObject",
        "TiledTileset",
        "TiledTileson",
        "TiledTransformations",
        "TiledWangColor",
        "TiledWangSet",
        "TiledWangTile",
        "TiledWorld",
        "TiledWorldMapData",
    ]


def get_doc_path():
    return "doc_classes"
