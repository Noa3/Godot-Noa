def can_build(env, platform):
    # Tile rules work on tile maps and tile sets: without the tilemap module this module drops out.
    env.module_add_dependencies("rule_tiles", ["tilemap"])
    return not env["disable_2d"]


def configure(env):
    pass


def get_doc_classes():
    return [
        "TileRule",
        "TileRuleSet",
        "TileRuleResolver",
    ]


def get_doc_path():
    return "doc_classes"
