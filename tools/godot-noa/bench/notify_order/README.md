# Notification order check

Three scripts extend each other and print every `_notification` they get. The output must match
`expected.txt` exactly (order of base and derived scripts, also for notifications that run reversed):

```
cd tools/godot-noa/bench/notify_order
godot --headless 2>&1 | grep -E '^[A-D] ' | diff - expected.txt && echo SAME
```

Result recorded with the engine before the change in `GDScriptInstance::notification`.
