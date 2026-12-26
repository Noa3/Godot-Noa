def can_build(env, platform):
    # The movers steer a NavigationAgent2D/3D, so at least one kind of navigation must be built.
    return not env["disable_navigation_2d"] or not env["disable_navigation_3d"]


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use NavigationMover2D or NavigationMover3D.
    return True


def configure(env):
    env.module_add_dependencies("navigation_mover", ["navigation_2d", "navigation_3d"], True)


def get_doc_classes():
    return ["NavigationAgentTypes", "NavigationAreas", "NavigationMover2D", "NavigationMover3D", "NavigationSurface3D"]


def get_doc_path():
    return "doc_classes"
