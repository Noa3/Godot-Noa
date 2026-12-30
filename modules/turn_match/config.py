def can_build(env, platform):
    return True


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use any turn_match class (needs the module opt-in of the build system).
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "TurnMatch",
        "TurnRules",
        "TurnSession",
    ]


def get_doc_path():
    return "doc_classes"
