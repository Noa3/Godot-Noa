def can_build(env, platform):
    # The panel is a Control and only matters where an HDR display can be driven.
    return True


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use the HDR calibration panel.
    return True


def configure(env):
    pass


def get_doc_classes():
    return ["HDRCalibration"]


def get_doc_path():
    return "doc_classes"
