def can_build(env, platform):
    return True


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use the node.
    return True


def configure(env):
    pass


def get_doc_classes():
    return ["TextureUpscaler", "TextureUpscaleQueue", "TextureUpscaleBatch"]


def get_doc_path():
    return "doc_classes"
