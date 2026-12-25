def can_build(env, platform):
    return not env["disable_3d"]


def is_enabled():
    # Godot-Noa: BBMesh (Budget Based Mesh, Cluster-LOD mit Dreiecksbudget) ist standardmaessig AUS
    # und wird dann auch nicht kompiliert. Aktivieren mit: module_bb_mesh_enabled=yes
    return False


def configure(env):
    pass
