def can_build(env, platform):
    return not env["disable_3d"]


def configure(env):
    pass


# BBMesh is on by default. Disable at build time with: module_bb_mesh_enabled=no
