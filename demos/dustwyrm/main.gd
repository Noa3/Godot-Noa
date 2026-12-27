extends Node3D

const Terrain = preload("res://terrain.gd")
const Worm = preload("res://worm.gd")
const WormView = preload("res://worm_view.gd")
const Food = preload("res://food.gd")
const Game = preload("res://game.gd")
const UI = preload("res://ui.gd")
const Sfx = preload("res://sfx.gd")
const I18n = preload("res://i18n.gd")
const Skiffs = preload("res://skiffs.gd")

enum State { MENU, PLAY, DEAD }

const SUN_DIR := Vector3(-0.6, 0.2, -0.77)
const CFG := "user://dustwyrm.cfg"

var state := State.MENU
var terrain: Node3D
var view: Node3D
var food: Node3D
var game: Node
var ui: CanvasLayer
var sfx: Node
var skiffs: Node3D
var cam: Camera3D
var sun: DirectionalLight3D
var env: Environment
var player: Worm

var t := 0.0
var cam_yaw := 0.0
var cam_pos := Vector3.ZERO
var fov_now := 70.0
var shake := 0.0
var kick := 0.0
var cam_ys := 0.0
var dead_pos := Vector3.ZERO
var dead_t := 0.0
var input_mode := "mouse"
var player_name := ""
var render_scale := 1.0
var fps_acc := 0.0
var fps_frames := 0
var scale_cd := 3.0
var quality_applied := -1
var best := 0
var kills_session := 0
var died_info := {}
var menu_angle := 0.0
var prof_game := 0.0
var prof_view := 0.0
var prof_ui := 0.0


func _ready() -> void:
	_load_cfg()
	_build_world()
	food = Food.new()
	add_child(food)
	game = Game.new()
	add_child(game)
	ui = UI.new()
	add_child(ui)
	sfx = Sfx.new()
	add_child(sfx)
	skiffs = Skiffs.new()
	add_child(skiffs)
	_apply_quality()
	game.setup(food)
	player = game.player
	skiffs.setup()
	game.worm_killed.connect(_on_killed)
	game.food_eaten.connect(_on_eaten)
	game.worm_landed.connect(_on_landed)
	ui.play_pressed.connect(_on_play)
	ui.again_pressed.connect(func() -> void: _on_play(player_name))
	ui.menu_pressed.connect(_to_menu)
	ui.setting_changed.connect(_on_setting)
	ui.dive_requested.connect(_dive)
	ui.best_score = best
	ui.quality = _saved_quality
	ui.sound_on = _saved_sound
	ui.name_edit.text = player_name
	ui.relocalize()
	sfx.set_enabled(_saved_sound)
	get_viewport().size_changed.connect(_on_resize)
	_on_resize()
	cam_pos = player.pos + Vector3(0, 10, 20)


var _saved_quality := 0
var _saved_sound := true


func _load_cfg() -> void:
	I18n.detect()
	var c := ConfigFile.new()
	if c.load(CFG) == OK:
		I18n.lang = c.get_value("main", "lang", I18n.lang)
		_saved_quality = c.get_value("main", "quality", 0)
		_saved_sound = c.get_value("main", "sound", true)
		player_name = c.get_value("main", "name", "")
		best = c.get_value("main", "best", 0)


func _save_cfg() -> void:
	var c := ConfigFile.new()
	c.set_value("main", "lang", I18n.lang)
	c.set_value("main", "quality", ui.quality)
	c.set_value("main", "sound", ui.sound_on)
	c.set_value("main", "name", player_name)
	c.set_value("main", "best", best)
	c.save(CFG)


func _build_world() -> void:
	sun = DirectionalLight3D.new()
	sun.light_color = Color(1.0, 0.78, 0.58)
	sun.light_energy = 2.0
	sun.shadow_enabled = true
	sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_2_SPLITS
	sun.directional_shadow_max_distance = 150.0
	sun.shadow_bias = 0.08
	sun.shadow_normal_bias = 1.0
	add_child(sun)
	sun.look_at_from_position(SUN_DIR * 100.0, Vector3.ZERO)

	var sky_mat := ShaderMaterial.new()
	sky_mat.shader = load("res://shaders/sky.gdshader")
	sky_mat.set_shader_parameter("sun_dir", SUN_DIR)
	var sky := Sky.new()
	sky.sky_material = sky_mat
	env = Environment.new()
	env.background_mode = Environment.BG_SKY
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.62, 0.5, 0.56)
	env.ambient_light_energy = 0.6
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	env.tonemap_white = 5.0
	env.fog_enabled = true
	env.fog_light_color = Color(0.82, 0.64, 0.48)
	env.fog_density = 0.0024
	env.fog_sky_affect = 0.4
	env.glow_enabled = true
	env.glow_intensity = 0.8
	env.glow_bloom = 0.08
	env.glow_hdr_threshold = 1.0
	env.adjustment_enabled = true
	env.adjustment_contrast = 1.08
	env.adjustment_saturation = 1.1
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	terrain = Terrain.new()
	add_child(terrain)
	terrain.setup(SUN_DIR)
	if OS.has_feature("web"):
		# ?dbg=ground paints the terrain magenta, for the automatic "is there ground?" check
		var q := str(JavaScriptBridge.eval("new URLSearchParams(location.search).get('dbg') || ''"))
		if q == "ground":
			terrain.set_debug(true)

	view = WormView.new()
	add_child(view)
	view.setup()

	cam = Camera3D.new()
	cam.fov = 70.0
	cam.far = 2500.0
	cam.near = 0.25
	add_child(cam)
	cam.make_current()


func _apply_quality() -> void:
	var q: int = ui.quality
	if q == 0:
		q = 1 if not ui.touch_mode else 3 # 3 = medium (auto on phones)
	# 1 high, 2 low, 3 medium
	match q:
		1:
			sun.shadow_enabled = true
			RenderingServer.directional_shadow_atlas_set_size(2048, true)
			env.glow_enabled = true
			game.bot_target = 9
			game.food_target = 950
			render_scale = 1.0
			terrain.set_lod(0)
			view.set_detail(2)
		2:
			sun.shadow_enabled = false
			env.glow_enabled = false
			game.bot_target = 6
			game.food_target = 600
			render_scale = 0.7
			terrain.set_lod(2)
			view.set_detail(0)
		3:
			sun.shadow_enabled = true
			RenderingServer.directional_shadow_atlas_set_size(1024, true)
			env.glow_enabled = false
			game.bot_target = 8
			game.food_target = 800
			render_scale = 0.85
			terrain.set_lod(1)
			view.set_detail(1)
	get_viewport().scaling_3d_scale = render_scale
	quality_applied = ui.quality


func _on_setting() -> void:
	if ui.quality != quality_applied:
		_apply_quality()
	sfx.set_enabled(ui.sound_on)
	_save_cfg()


func _on_resize() -> void:
	var vs := get_viewport().get_visible_rect().size
	var win := get_window()
	var portrait := win.size.y > win.size.x
	win.content_scale_size = Vector2i(720, 1280) if portrait else Vector2i(1280, 720)
	cam.keep_aspect = Camera3D.KEEP_WIDTH if portrait else Camera3D.KEEP_HEIGHT


func _on_play(pname: String) -> void:
	player_name = pname if pname != "" else "Rider"
	player.wname = player_name
	game.respawn_player()
	state = State.PLAY
	kills_session = 0
	ui.show_play()
	ui.message(I18n.L("hint_first"), 3.0)
	cam_yaw = player.heading
	sfx.start_loops()
	sfx.play("ui", -4.0)
	_save_cfg()


func _to_menu() -> void:
	state = State.MENU
	player.alive = true
	game.player_active = false
	player.reset(player.pos, player.heading, 30.0)
	game.player_active = false
	ui.show_menu()
	sfx.play("ui", -4.0)


func _dive() -> void:
	if state == State.PLAY and player.start_dive():
		sfx.play("dive", -2.0)


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed and not event.echo:
		var k := (event as InputEventKey).keycode
		if k == KEY_F3:
			ui.debug_on = not ui.debug_on
		if k in [KEY_A, KEY_D, KEY_LEFT, KEY_RIGHT]:
			input_mode = "key"
		if state == State.PLAY and (k == KEY_SPACE or k == KEY_E):
			_dive()
		if state == State.MENU and (k == KEY_ENTER or k == KEY_KP_ENTER) and not ui.name_edit.has_focus():
			_on_play(ui.name_edit.text.strip_edges())
	elif event is InputEventMouseMotion:
		input_mode = "mouse"
	elif event is InputEventScreenTouch or event is InputEventScreenDrag:
		input_mode = "touch"
	elif event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_RIGHT:
		_dive()


func _read_input() -> void:
	if state != State.PLAY:
		return
	var s := 0.0
	var vs := get_viewport().get_visible_rect().size
	if input_mode == "touch" or ui.stick_active:
		s = ui.stick_x
	elif input_mode == "key":
		if Input.is_key_pressed(KEY_A) or Input.is_key_pressed(KEY_LEFT):
			s -= 1.0
		if Input.is_key_pressed(KEY_D) or Input.is_key_pressed(KEY_RIGHT):
			s += 1.0
	else:
		var mx := get_viewport().get_mouse_position().x
		var dx := (mx - vs.x * 0.5) / (vs.x * 0.2)
		s = clampf(dx, -1.0, 1.0)
		if absf(s) < 0.05:
			s = 0.0
	player.steer = s
	var surge: bool = ui.surge_held
	surge = surge or Input.is_key_pressed(KEY_SHIFT) or Input.is_key_pressed(KEY_W) or Input.is_key_pressed(KEY_UP)
	if input_mode != "touch" and not ui.menu.visible:
		surge = surge or Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT)
	player.want_surge = surge
	player.want_drift = ui.drift_held or Input.is_key_pressed(KEY_Q) or Input.is_key_pressed(KEY_CTRL)


func _process(dt: float) -> void:
	dt = minf(dt, 0.05)
	t += dt
	var t0 := Time.get_ticks_usec()
	_read_input()
	game.update(dt, t)
	var t1 := Time.get_ticks_usec()
	_update_camera(dt)
	view.update(game.worms, cam, t, dt)
	var t2 := Time.get_ticks_usec()
	terrain.follow(cam.global_position)
	skiffs.update(dt, t, cam.global_position)
	prof_game = lerpf(prof_game, (t1 - t0) / 1000.0, 0.1)
	prof_view = lerpf(prof_view, (t2 - t1) / 1000.0, 0.1)
	var t3 := Time.get_ticks_usec()
	if state == State.PLAY:
		ui.update_hud(game, player, dt)
		prof_ui = lerpf(prof_ui, (Time.get_ticks_usec() - t3) / 1000.0, 0.1)
		ui.set_fx(clampf((player.speed - Worm.BASE_SPEED) / (Worm.SURGE_SPEED - Worm.BASE_SPEED), 0.0, 1.0) * 0.8, t)
		var rr := Vector2(player.pos.x, player.pos.z).length()
		if rr > game.ARENA_R - 50.0 and player.alive:
			ui.message(I18n.L("storm_warn"), 0.3)
	elif state == State.DEAD:
		ui.update_hud(game, player, dt)
		ui.set_fx(0.0, t)
		dead_t += dt
		if dead_t > 1.4 and not ui.over.visible:
			_show_over()
	else:
		ui.set_fx(0.0, t)
	if ui.debug_on:
		ui.set_debug(("%d fps  scale %.2f  worms %d  food %d  %s  game %.1f ms  view %.1f ms  ui %.1f" % [Engine.get_frames_per_second(), render_scale, game.worms.size(), food.count, input_mode, prof_game, prof_view, prof_ui]) + ("  AIR %.1f" % player.vy if player.airborne else ""))
	sfx.drive(player.speed, player.surging, player.is_diving(), state == State.PLAY)
	_adapt_quality(dt)


func _adapt_quality(dt: float) -> void:
	fps_acc += dt
	fps_frames += 1
	scale_cd -= dt
	if fps_acc >= 1.0:
		var fps := fps_frames / fps_acc
		fps_acc = 0.0
		fps_frames = 0
		if ui.quality == 0 and scale_cd <= 0.0:
			if fps < 38.0 and render_scale > 0.5:
				render_scale = maxf(0.5, render_scale - 0.1)
				get_viewport().scaling_3d_scale = render_scale
				scale_cd = 4.0
			elif fps > 58.0 and render_scale < (1.0 if not ui.touch_mode else 0.9):
				render_scale = minf(1.0, render_scale + 0.05)
				get_viewport().scaling_3d_scale = render_scale
				scale_cd = 8.0


func _update_camera(dt: float) -> void:
	var target_fov := 72.0
	var portrait := get_window().size.y > get_window().size.x
	if portrait:
		target_fov = 88.0
	var look: Vector3
	var p: Vector3
	if state == State.MENU or (state == State.DEAD and false):
		menu_angle += dt * 0.12
		var r := player.radius()
		var c := player.seg_pos[0] if player.seg_n > 0 else player.pos
		var dist := 20.0 + r * 3.0
		p = c + Vector3(cos(menu_angle) * dist, 6.0 + r * 1.8, sin(menu_angle) * dist)
		p.y = maxf(p.y, Terrain.height(p.x, p.z) + 3.0)
		look = c + Vector3(0, r * 0.9, 0)
		if portrait:
			target_fov = 80.0
		cam_yaw = player.heading
	elif state == State.DEAD:
		menu_angle += dt * 0.25
		var dist := 22.0
		p = dead_pos + Vector3(cos(menu_angle) * dist, 11.0, sin(menu_angle) * dist)
		p.y = maxf(p.y, Terrain.height(p.x, p.z) + 4.0)
		look = dead_pos + Vector3(0, 1.5, 0)
	else:
		var w := player
		cam_yaw = lerp_angle(cam_yaw, w.heading, 1.0 - exp(-dt * 3.2))
		var r: float = w.radius()
		var back := Vector3(cos(cam_yaw), 0, sin(cam_yaw))
		var surge_amt := clampf((w.speed - Worm.BASE_SPEED) / (Worm.SURGE_SPEED - Worm.BASE_SPEED), 0.0, 1.0)
		var dist := 7.5 + r * 2.4 + surge_amt * 3.0
		p = w.pos - back * dist
		cam_ys = lerpf(cam_ys, w.pos.y, 1.0 - exp(-dt * (5.0 if w.airborne else 9.0)))
		p.y = maxf(cam_ys + 2.6 + r * 2.0, Terrain.height(p.x, p.z) + 3.0)
		# never end up under the arc of our own body when we fly
		var bk := mini(w.seg_n - 1, 14)
		if bk > 0:
			p.y = maxf(p.y, w.seg_pos[bk].y + 2.4 + r * 1.2)
		# keep dune crests from blocking the view of the worm
		var tgt := w.pos + Vector3(0, r, 0)
		for tt in [0.2, 0.4, 0.6, 0.8]:
			var q := p.lerp(tgt, tt)
			var need: float = (Terrain.height(q.x, q.z) + 1.8 + r * 0.6 - tt * tgt.y) / (1.0 - tt)
			p.y = maxf(p.y, need)
		look = w.pos + Vector3(cos(cam_yaw), 0, sin(cam_yaw)) * 11.0 + Vector3(0, r * 0.2, 0)
		target_fov += surge_amt * 12.0
		if portrait:
			target_fov = 90.0 + surge_amt * 8.0
		dead_pos = w.pos
	if kick > 0.0:
		kick = maxf(0.0, kick - dt * 2.2)
		p.y -= kick * 1.1
		target_fov += kick * 6.0
	fov_now = lerpf(fov_now, target_fov, 1.0 - exp(-dt * 4.0))
	cam.fov = fov_now
	if shake > 0.0:
		shake = maxf(0.0, shake - dt * 2.5)
		p += Vector3(randf_range(-1, 1), randf_range(-1, 1), randf_range(-1, 1)) * shake * 0.6
	if state == State.PLAY and not player.airborne:
		# a faint rumble that grows with speed
		var rum := clampf((player.speed - Worm.BASE_SPEED) / (Worm.SURGE_SPEED - Worm.BASE_SPEED), 0.0, 1.0) * 0.05 + 0.008
		var tt := float(Time.get_ticks_msec()) * 0.001
		p += Vector3(sin(tt * 47.0), sin(tt * 61.0 + 1.0), sin(tt * 53.0 + 2.0)) * rum
	var k := 1.0 if state == State.MENU or state == State.DEAD else 1.0 - exp(-dt * 12.0)
	cam_pos = cam_pos.lerp(p, 1.0 if state == State.PLAY else (1.0 - exp(-dt * 3.0)))
	cam.global_position = cam_pos
	cam.look_at(look, Vector3.UP)
	# Lean into the turn a little.
	if state == State.PLAY:
		cam.rotate_object_local(Vector3(0, 0, 1), -player.tilt * 0.05)


func _on_landed(w: Worm, impact: float) -> void:
	var s := clampf(impact / 16.0, 0.3, 1.0)
	if w == player:
		if state == State.PLAY:
			kick = maxf(kick, s)
			sfx.play("thud", -6.0 + s * 5.0, randf_range(0.9, 1.1), 0.1)
			view.burst(w.pos, s)
		return
	var d := Vector2(w.pos.x - player.pos.x, w.pos.z - player.pos.z).length()
	if d < 160.0:
		view.burst(w.pos, s * 0.8)
		if d < 70.0:
			sfx.play("thud", -16.0 - d * 0.1, randf_range(0.8, 1.0), 0.15)


func _on_eaten(w: Worm, amount: float) -> void:
	if w == player and state == State.PLAY:
		sfx.play("pickup", -6.0, randf_range(0.9, 1.3), 0.05)


func _on_killed(victim: Worm, killer: Worm, reason: String) -> void:
	var vn := victim.wname if not victim.is_player else I18n.L("you")
	if victim == player:
		if state == State.PLAY:
			state = State.DEAD
			dead_t = 0.0
			dead_pos = victim.pos
			shake = 1.0
			var rank := 1
			for o in game.worms:
				if o != player and o.alive and o.length > victim.length:
					rank += 1
			died_info = {
				"by": killer.wname if killer != null else "",
				"len": int(victim.length), "score": victim.score(), "rank": rank, "of": game.bots_alive() + 1,
				"storm": reason == "storm",
			}
			sfx.play("death", 0.0)
			ui.feed(I18n.L("storm_you") if reason == "storm" else I18n.L("cut_you") % killer.wname, true)
		return
	if killer == player:
		ui.feed(I18n.L("you_cut") % vn, true)
		ui.message(I18n.L("you_cut") % vn, 1.8)
		sfx.play("kill", -2.0)
		shake = 0.25
	elif reason == "storm":
		ui.feed(I18n.L("storm") % vn)
	elif killer != null:
		ui.feed(I18n.L("cut_off") % [killer.wname if not killer.is_player else I18n.L("you"), vn])
	var d := Vector2(victim.pos.x - player.pos.x, victim.pos.z - player.pos.z).length()
	if d < 120.0 and killer != player:
		sfx.play("kill", -10.0 - d * 0.04, 0.8)


func _show_over() -> void:
	var title: String = I18n.L("dead_storm") if died_info.get("storm", false) else I18n.L("dead_by") % died_info.get("by", "?")
	var stats: String = I18n.L("stats") % [died_info.len, died_info.score, died_info.rank, died_info.of]
	if died_info.score > best:
		best = died_info.score
		ui.best_score = best
		_save_cfg()
	ui.show_over(title, stats, I18n.L("best") % best)
