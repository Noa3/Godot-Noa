# Console simulator: script test

Runs the simulator from GDScript (headless). Needs an editor build with the `platform_services` and `console_simulator` modules.

    bin/godot.<platform>.editor.<...> --headless --path tests/console_simulator --script test.gd   # prints RESULT PASS (takes about 3 seconds)

`profile.cfg` is a profile file with a timeline (memory warning, suspend, resume, unplug, plug in). The unit tests (profile parsing) run with `bin/... --test --test-case="*ConsoleSimulator*"`.
