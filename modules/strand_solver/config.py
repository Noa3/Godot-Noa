def can_build(env, platform):
    return True


def can_disable_if_unused():
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "StrandSolver",
    ]


def get_doc_path():
    return "doc_classes"
