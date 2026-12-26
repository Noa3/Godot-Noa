# Platform services: script test

Runs `PlatformServices` with a provider written in GDScript (headless, no window). Needs an editor build with the `platform_services` module (and `savegame` for the limit and suspend checks).

    bin/godot.<platform>.editor.<...> --headless --path tests/platform_services --script test.gd   # prints RESULT PASS

The unit tests of the default provider run with `bin/... --test --test-case="*PlatformServices*"` (build with `tests=yes`).
