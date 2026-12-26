# Call and property dispatch from scripts

`godot --headless --path tools/godot-noa/bench/dispatch` prints nanoseconds per operation for typed and
untyped native calls, script method calls, `call()` by name, Callables, property get and set (typed,
untyped, by name), signals and a few lookups. Pass a name prefix after `--` to run one only. Use it to
check a change to the call path and to judge whether caching a lookup would pay off.
