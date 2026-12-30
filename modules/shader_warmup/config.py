def can_build(env, platform):
    # The warm-up draws 3D objects, lights and cameras (Node3D, Camera3D, ...) and does not compile without them.
    return not env["disable_3d"]


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use the nodes.
    return True


def configure(env):
    pass


def get_doc_classes():
    return ["ShaderWarmup", "ShaderWarmupScreen", "PSOTrace"]


def get_doc_path():
    return "doc_classes"
