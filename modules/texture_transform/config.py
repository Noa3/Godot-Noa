def can_build(env, platform):
    return True


def get_opts(platform):
    from SCons.Variables import BoolVariable

    return [
        BoolVariable(
            "noa_texture_transform_bc7",
            "Include the BC7 stream split of the texture transform (off until its patent question is cleared; BC7 textures then use plain Zstandard chunks)",
            False,
        ),
    ]


def configure(env):
    pass
