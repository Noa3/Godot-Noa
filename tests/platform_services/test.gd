extends SceneTree

# Script test of the platform services with a provider written in GDScript.

class FakePlatform extends PlatformServicesProvider:
	var presence := []
	var progress := []
	var sign_in_requests := 0
	func _get_provider_name() -> String: return "fake"
	func _get_capabilities() -> PackedStringArray: return ["users", "achievements", "presence", "save_limits", "permissions"]
	func _get_users() -> Array[Dictionary]:
		return [{"id": "u1", "display_name": "One", "signed_in": true}, {"id": "u2", "display_name": "Two", "signed_in": false}]
	func _request_sign_in(interactive: bool) -> void: sign_in_requests += 1
	func _get_save_limits() -> Dictionary: return {"max_slots": 3, "max_slot_bytes": 2 * 1024 * 1024}
	func _set_achievement_progress(user_id: String, achievement: String, percent: float) -> void: progress.append([user_id, achievement, percent])
	func _get_achievements(user_id: String) -> Array[Dictionary]: return [{"id": "a", "percent": 50.0, "unlocked": false}]
	func _set_presence(user_id: String, status: String, data: Dictionary) -> void: presence.append([user_id, status, data])
	func _check_permission(user_id: String, permission: String) -> int:
		return PlatformServices.PERMISSION_DENIED if permission == "chat" else PlatformServices.PERMISSION_ALLOWED
	func _get_content_restrictions(user_id: String) -> Dictionary: return {"age_limit": 12, "chat_allowed": false}

var events := []

func check(cond: bool, what: String) -> bool:
	if not cond:
		print("FAIL: ", what)
	return cond

func _init():
	var ok := true
	PlatformServices.user_signed_in.connect(func(u): events.append("in:" + u.id))
	PlatformServices.user_signed_out.connect(func(id): events.append("out:" + id))
	PlatformServices.controller_user_changed.connect(func(d, u): events.append("ctl:%d:%s" % [d, u]))
	PlatformServices.suspending.connect(func(): events.append("suspending"))
	PlatformServices.resumed.connect(func(): events.append("resumed"))
	PlatformServices.text_input_finished.connect(func(a, t): events.append("text:%s" % a))

	# Default provider.
	ok = check(PlatformServices.get_provider() == null, "default has no provider") and ok
	ok = check(PlatformServices.get_primary_user().id == "local", "local user") and ok

	# With a provider.
	var fake := FakePlatform.new()
	PlatformServices.set_provider(fake)
	ok = check(PlatformServices.get_provider_name() == "fake", "name") and ok
	ok = check(PlatformServices.has_capability("presence"), "capability presence") and ok
	ok = check(PlatformServices.get_users().size() == 2, "two users") and ok
	ok = check(PlatformServices.get_primary_user().id == "u1", "primary u1") and ok
	ok = check(not PlatformServices.get_users().any(func(u): return u.id == "local"), "local user gone") and ok
	ok = check("out:local" in events and "in:u1" in events, "sign-in events: " + str(events)) and ok

	PlatformServices.request_sign_in()
	ok = check(fake.sign_in_requests == 1, "sign in forwarded") and ok

	PlatformServices.assign_controller(0, "u1")
	ok = check(PlatformServices.get_controller_user(0) == "u1", "controller bound") and ok
	ok = check(PlatformServices.is_controller_lost(0) and PlatformServices.is_pause_recommended(), "unplugged device counts as lost") and ok
	PlatformServices.notify_user_signed_out("u1")
	ok = check(PlatformServices.get_controller_user(0) == "", "controller released on sign-out") and ok
	ok = check(PlatformServices.get_primary_user().is_empty(), "no primary user") and ok
	PlatformServices.notify_user_signed_in({"id": "u1", "display_name": "One"})
	ok = check(PlatformServices.get_primary_user().id == "u1", "primary again") and ok

	var limits := PlatformServices.get_save_limits()
	ok = check(limits.max_slots == 3 and limits.max_slot_bytes == 2097152 and limits.max_total_bytes == -1, "limits merged with defaults") and ok
	var had_save := ProjectSettings.has_setting("savegame/max_size_mb")
	if had_save:
		ok = check(PlatformServices.apply_save_limits(), "limits applied") and ok
		ok = check(int(SaveSystem.get_max_save_size()) == 2097152, "SaveSystem limit is 2 MB") and ok

	PlatformServices.set_achievement_progress("ach", 60.0)
	ok = check(fake.progress == [["u1", "ach", 60.0]], "achievement forwarded") and ok
	ok = check(PlatformServices.get_achievements()[0].id == "a", "achievements from provider") and ok
	PlatformServices.set_presence("playing", {"level": 2})
	ok = check(fake.presence.size() == 1 and fake.presence[0][1] == "playing", "presence forwarded") and ok

	ok = check(PlatformServices.check_permission("chat") == PlatformServices.PERMISSION_DENIED, "chat denied") and ok
	ok = check(PlatformServices.check_permission("online_play") == PlatformServices.PERMISSION_ALLOWED, "online allowed") and ok
	var r := PlatformServices.get_content_restrictions()
	ok = check(r.age_limit == 12 and r.chat_allowed == false and r.purchases_allowed == true, "restrictions merged") and ok

	# Text input is not implemented by the fake: the answer must come at once (deferred) with accepted = false.
	PlatformServices.request_text_input("Name")
	# The answer is deferred; wait for it with a time limit so a missing signal fails instead of hanging.
	var frames := 0
	while not ("text:false" in events) and frames < 120:
		await process_frame
		frames += 1
	ok = check("text:false" in events, "text input fallback: " + str(events)) and ok

	# Suspend flushes the save system and emits both signals in order.
	events.clear()
	PlatformServices.notify_suspend()
	PlatformServices.notify_resume()
	ok = check(events == ["suspending", "resumed"], "suspend order: " + str(events)) and ok

	PlatformServices.set_provider(null)
	ok = check(PlatformServices.get_primary_user().id == "local", "back to the local user") and ok

	print("RESULT ", "PASS" if ok else "FAIL")
	quit(0 if ok else 1)
