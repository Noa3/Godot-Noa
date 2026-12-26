def can_build(env, platform):
    # Water is a 3D feature.
    return not env["disable_3d"]


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use BBWater.
    return True


def configure(env):
    pass


def get_doc_classes():
    return ["BBWater"]


def get_doc_path():
    return "doc_classes"
