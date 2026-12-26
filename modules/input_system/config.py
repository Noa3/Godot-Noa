def can_build(env, platform):
    return True


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use any of the classes.
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "InputAction",
        "InputActionContext",
        "InputActionMap",
        "InputActionSet",
        "InputBinding",
        "InputControlScheme",
        "InputGlyphSet",
        "InputGlyphs",
        "InputManager",
        "InputPlayer",
        "InputPlayerManager",
        "InputRebindOperation",
    ]


def get_doc_path():
    return "doc_classes"
