def can_build(env, platform):
    return env.debug_features


def configure(env):
    pass


def get_doc_classes():
    return [
        "PhysicsDebugger",
    ]


def get_doc_path():
    return "doc_classes"
