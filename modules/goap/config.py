def can_build(env, plat):
    return True


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use any of its classes (needs the module opt-in of the build system).
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "BlaziumGoapAction",
        "BlaziumGoapActionPlanner",
        "BlaziumGoapAgent",
        "BlaziumGoapGoal",
        "BlaziumGoapWorldState",
    ]


def get_doc_path():
    return "doc_classes"
