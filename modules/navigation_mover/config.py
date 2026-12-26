def can_build(env, platform):
    # The mover steers a NavigationAgent3D, so it needs 3D and the 3D navigation.
    return not env["disable_3d"] and not env["disable_navigation_3d"]


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use NavigationMover3D.
    return True


def configure(env):
    env.module_add_dependencies("navigation_mover", ["navigation_3d"], True)


def get_doc_classes():
    return ["NavigationMover3D"]


def get_doc_path():
    return "doc_classes"
