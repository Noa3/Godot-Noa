def can_build(env, platform):
    # physics_debugger.cpp uses both the 2D and the 3D physics nodes, which are not built
    # (link error) when any of these are disabled.
    if env["disable_2d"] or env["disable_3d"] or env["disable_physics_2d"] or env["disable_physics_3d"]:
        return False
    return env.debug_features


def configure(env):
    pass


def get_doc_classes():
    return [
        "PhysicsDebugger",
    ]


def get_doc_path():
    return "doc_classes"
