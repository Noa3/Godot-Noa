extends SceneTree

# Script test of the console simulator. Needs an editor build with platform_services and console_simulator.

var ok := true
var notifications: Array[String] = []
var events: Array[String] = []

func check(cond: bool, what: String) -> void:
	if not cond:
		print("FAIL: ", what)
		ok = false

func _notification(what: int) -> void:
	if what == NOTIFICATION_OS_MEMORY_WARNING:
		notifications.append("memory")
	elif what == NOTIFICATION_APPLICATION_PAUSED:
		notifications.append("paused")
	elif what == NOTIFICATION_APPLICATION_RESUMED:
		notifications.append("resumed")

func _key(code: Key, pressed: bool) -> void:
	var e := InputEventKey.new()
	e.keycode = code
	e.pressed = pressed
	Input.parse_input_event(e)
	Input.flush_buffered_events() # Events are buffered until the end of the frame.

func _init() -> void:
	var accept := InputEventJoypadButton.new()
	accept.button_index = JOY_BUTTON_A
	InputMap.add_action("sim_accept")
	InputMap.action_add_event("sim_accept", accept)
	PlatformServices.suspending.connect(func(): events.append("suspending"))
	PlatformServices.resumed.connect(func(): events.append("resumed"))
	PlatformServices.controller_lost.connect(func(d, u): events.append("lost:" + u))
	PlatformServices.controller_restored.connect(func(d, u): events.append("restored:" + u))
	PlatformServices.user_signed_in.connect(func(u): events.append("in:" + u.id))
	PlatformServices.text_input_finished.connect(func(a, t): events.append("text:%s:%s" % [a, t]))

	check(not ConsoleSimulator.is_active(), "not active before start")
	check(ConsoleSimulator.start("no_such_profile") != OK, "unknown profile is refused")
	check(ConsoleSimulator.start("res://profile.cfg") == OK, "start")
	check(ConsoleSimulator.is_active(), "active")
	check(ConsoleSimulator.get_profile_name() == "test_profile", "profile name")
	check(PlatformServices.get_provider_name().begins_with("Console simulator"), "provider is set")
	check(Engine.max_fps == 30, "frame rate limit of the first mode")

	# Users: one signed in, the controller belongs to it.
	var users := PlatformServices.get_users()
	check(users.size() == 2 and users[0].signed_in and not users[1].signed_in, "two users, first signed in")
	var dev: int = ConsoleSimulator.get_status().controller_device
	check(dev >= 0, "virtual controller exists")
	check(Input.get_connected_joypads().has(dev), "joypad is connected")
	check(PlatformServices.get_controller_user(dev) == "sim_user_1", "controller bound to the first user")

	# Controller-only: keyboard and mouse never arrive, the keyboard drives the virtual pad.
	_key(KEY_ENTER, true)
	check(Input.is_joy_button_pressed(dev, JOY_BUTTON_A), "Enter presses A")
	check(Input.is_action_pressed("sim_accept"), "an action with a pad button comes from the pad")
	check(not Input.is_key_pressed(KEY_ENTER), "the key itself is dropped")
	_key(KEY_ENTER, false)
	check(not Input.is_joy_button_pressed(dev, JOY_BUTTON_A), "A released")
	_key(KEY_W, true)
	check(is_equal_approx(Input.get_joy_axis(dev, JOY_AXIS_LEFT_Y), -1.0), "W moves the left stick up")
	_key(KEY_W, false)
	check(is_equal_approx(Input.get_joy_axis(dev, JOY_AXIS_LEFT_Y), 0.0), "stick back")
	var click := InputEventMouseButton.new()
	click.button_index = MOUSE_BUTTON_LEFT
	click.pressed = true
	Input.parse_input_event(click)
	Input.flush_buffered_events()
	check(not Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT), "mouse is dropped")

	# Services of the simulated platform.
	check(PlatformServices.check_permission("chat") == PlatformServices.PERMISSION_DENIED, "chat denied")
	check(PlatformServices.check_permission("online_play") == PlatformServices.PERMISSION_ALLOWED, "online allowed")
	var r := PlatformServices.get_content_restrictions()
	check(r.age_limit == 12 and r.chat_allowed == false, "restrictions")
	check(PlatformServices.get_save_limits().max_slot_bytes == 1048576, "save limits")
	var safe := PlatformServices.get_safe_area(Vector2(1000, 500))
	check(is_equal_approx(safe.position.x, 50.0) and is_equal_approx(safe.size.y, 450.0), "safe area 90 percent: " + str(safe))
	PlatformServices.set_achievement_progress("first", 100.0)
	check(PlatformServices.get_achievements()[0].unlocked, "achievement kept by the simulator")
	PlatformServices.request_text_input("Name", "Ayla")

	# User switch.
	ConsoleSimulator.switch_user()
	check(ConsoleSimulator.get_status().active_user == "sim_user_2", "second user active")
	check(PlatformServices.get_controller_user(dev) == "sim_user_2", "controller follows the user")
	check("in:sim_user_2" in events, "sign-in signal: " + str(events))
	ConsoleSimulator.switch_user()

	# Display mode.
	ConsoleSimulator.cycle_display_mode()
	check(Engine.max_fps == 60, "second mode: 60 fps")
	ConsoleSimulator.cycle_display_mode()

	# Timeline: memory warning, suspend, resume, unplug, plug in.
	await create_timer(2.2).timeout
	check(notifications == ["memory", "paused", "resumed"], "notifications: " + str(notifications))
	check(events.find("suspending") >= 0 and events.find("resumed") > events.find("suspending"), "suspend and resume events: " + str(events))
	check("lost:sim_user_1" in events and "restored:sim_user_1" in events, "controller lost and restored: " + str(events))
	check("text:true:Ayla" in events, "text input answered: " + str(events))
	check(not paused, "tree is running again")

	ConsoleSimulator.stop()
	check(not ConsoleSimulator.is_active(), "stopped")
	check(PlatformServices.get_provider() == null, "provider released")
	check(not Input.get_connected_joypads().has(dev), "virtual controller gone")

	print("RESULT ", "PASS" if ok else "FAIL")
	quit(0 if ok else 1)
