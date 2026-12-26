def can_build(env, platform):
    # Terrain is a 3D feature.
    return not env["disable_3d"]


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use BBTerrain or BBTerrainData.
    return True


def configure(env):
    pass


def get_doc_classes():
    return ["BBTerrain", "BBTerrainData", "BBTerrainFoliage"]


def get_doc_path():
    return "doc_classes"
