def can_build(env, platform):
    return True


def can_disable_if_unused():
    # Left out of slim export templates when the project never names AudioMixer or AudioMixerSnapshot.
    return True


def configure(env):
    pass


def get_doc_classes():
    return [
        "AudioEffectDuck",
        "AudioMixer",
        "AudioMixerSnapshot",
    ]


def get_doc_path():
    return "doc_classes"
