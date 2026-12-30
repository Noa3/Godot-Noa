def can_build(env, platform):
    # Uses OptionButton, FoldableContainer and the split containers, which belong to the advanced GUI.
    return not env["disable_advanced_gui"]


def can_disable_if_unused():
    # Left out of slim export templates when the project does not use UXML/USS or any of the module's classes.
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "ListView",
        "MinMaxSlider",
        "PanelSettings",
        "StyleSheet",
        "UIBinding",
        "TreeView",
        "UIDocument",
        "UIElements",
        "VisualElement",
        "VisualTreeAsset",
    ]


def get_doc_path():
    return "doc_classes"
