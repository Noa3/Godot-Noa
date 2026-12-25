def can_build(env, platform):
    return not env["disable_3d"]


def is_enabled():
    # Godot-Noa: BBMesh (Budget Based Mesh, cluster LOD with a triangle budget) is OFF by default
    # and is then not compiled at all. Enable with: module_bb_mesh_enabled=yes
    return False


def configure(env):
    pass
