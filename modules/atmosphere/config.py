def can_build(env, platform):
    # The sky is only used by 3D scenes.
    return not env["disable_3d"]


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use the sky material.
    return True


def configure(env):
    pass


def get_doc_classes():
    return ["AtmosphereSkyMaterial", "CloudLayer", "CloudShadows3D"]


def get_doc_path():
    return "doc_classes"
