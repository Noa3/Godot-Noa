extends SceneTree
## Checks of chain physics: the solver (rest, swing, damping, frame rate, long frames, wind, limits), the file format (validation,
## document edits, undo, cleanup), a figure with chains (outputs move key shapes; figures without chains are unchanged) and the
## Iki import of chains.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_chains.gd
## (run `godot --headless --editor --quit` once before so the demo figure is imported)

var failures := 0
var checks := 0


func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	test_solver()
	test_tuning()
	test_frame_rates()
	test_robust()
	test_validation()
	test_document()
	await test_figure()
	test_demo()
	test_bend()
	test_iki()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures, " (%d checks)" % checks)
	quit(0 if failures == 0 else 1)


func run_chain(config: Dictionary, fps: int, seconds: float, root: Callable) -> Array:
	var c := PuppeteerChain.new(config)
	var dt := 1.0 / float(fps)
	var out := []
	var t := 0.0
	for i in int(seconds * float(fps)):
		t += dt
		var r: Vector2 = root.call(t)
		c.step(dt, r.x, r.y)
		out.append([t, c.tip(), c.angle(0)])
	return out


func test_solver() -> void:
	var cfg := {"segments": 4, "length": 400.0, "stiffness": "low", "drag": 0.3}
	var still := run_chain(cfg, 60, 5.0, func(_t: float) -> Vector2: return Vector2.ZERO)
	var worst := 0.0
	for e: Array in still:
		worst = maxf(worst, absf(e[1]))
	check(worst < 1e-6, "a chain with a still root hangs still (%f)" % worst)
	# a push of the root to the right: the chain lags to the left first, then swings and settles
	var push := run_chain(cfg, 60, 12.0, func(t: float) -> Vector2: return Vector2(60.0 if t > 1.0 else 0.0, 0.0))
	var lowest := 0.0
	var highest := 0.0
	for e: Array in push:
		lowest = minf(lowest, e[1])
		highest = maxf(highest, e[1])
	check(lowest < -0.05, "the tip lags behind a root that moves right (%f)" % lowest)
	check(highest > 0.0, "and swings back past the rest position (%f)" % highest)
	var tail_worst := 0.0
	for i in range(push.size() - 60, push.size()):
		tail_worst = maxf(tail_worst, absf(push[i][1]))
	check(tail_worst < 0.02, "it settles (%f after 12 s)" % tail_worst)
	# tilt: the chain keeps hanging down in the world, so in the space of a tilted root it leans to the other side
	var tilt := run_chain(cfg, 60, 8.0, func(_t: float) -> Vector2: return Vector2(0.0, 0.3))
	var rest_lean: float = tilt[tilt.size() - 1][1]
	check(rest_lean > 0.1, "a tilted root: the chain leans against the tilt in its space (%f)" % rest_lean)
	check(absf(rest_lean - 0.3 * PuppeteerChain.NORM_45) < 0.12, "by about the tilt (%f vs %f)" % [rest_lean, 0.3 * PuppeteerChain.NORM_45])
	# wind makes it move without any input, within bounds
	var windy := run_chain({"segments": 3, "length": 300.0, "stiffness": "mid", "drag": 0.3, "wind": 1.0}, 60, 20.0, func(_t: float) -> Vector2: return Vector2.ZERO)
	var wmax := 0.0
	for e: Array in windy:
		wmax = maxf(wmax, absf(e[1]))
	check(wmax > 0.05 and wmax <= 1.0, "wind moves a still chain (%f)" % wmax)
	# the rods keep their length
	var c := PuppeteerChain.new(cfg)
	var dt := 1.0 / 60.0
	var max_err := 0.0
	for i in 600:
		c.step(dt, 80.0 * sin(float(i) * dt * 4.0), 0.2 * sin(float(i) * dt * 3.0))
		for k in range(1, c.segments + 1):
			max_err = maxf(max_err, absf(c.joint(k).distance_to(c.joint(k - 1)) - 100.0))
	check(max_err < 3.0, "the rods keep their length under hard shaking (%f of 100)" % max_err)
	check(PuppeteerChain.new({"segments": 20}).segments == 8 and PuppeteerChain.new({"segments": 0}).segments == 1, "segments are kept between 1 and 8")
	var one := PuppeteerChain.new({"segments": 1, "length": 100.0})
	one.step(0.016, 20.0, 0.0)
	check(is_equal_approx(one.tip(), one.angle(0)), "one segment: tip is the rod")


## The feel can be dialled with frequency, drag, damping and intensity, also while the chain runs.
func test_tuning() -> void:
	var push := func(t: float) -> Vector2: return Vector2(60.0 if t > 1.0 else 0.0, 0.0)
	var peak := func(cfg: Dictionary) -> float:
		var lowest := 0.0
		for e: Array in run_chain(cfg, 60, 8.0, push):
			lowest = minf(lowest, e[1])
		return lowest
	var base := {"segments": 3, "length": 300.0, "stiffness": "mid", "drag": 0.4}
	var plain: float = peak.call(base)
	var damped: float = peak.call(base.merged({"damping": 1.5}))
	check(damped > plain, "a higher damping swings less (%.3f against %.3f)" % [damped, plain])
	var calm: float = peak.call(base.merged({"intensity": 0.5}))
	check(absf(calm) < absf(plain) * 0.8, "a lower intensity scales the sway back")
	var stiff: float = peak.call(base.merged({"frequency": 5.0}))
	check(stiff > plain, "a higher frequency lags less")
	check(PuppeteerChain.new({"damping": NAN}).damping < 0.0, "a damping that is not a number falls back to the drag")
	check(PuppeteerChain.new({"damping": 9.0}).damping == 2.0, "damping is limited to 2")
	# the values are read on every step: a chain set up differently later moves differently
	var live := PuppeteerChain.new(base)
	var fixed := PuppeteerChain.new(base)
	live.damping = 1.5
	live.frequency = 3.0
	var diff := 0.0
	for i in 240:
		var rx := 60.0 if i > 30 else 0.0
		live.step(1.0 / 60.0, rx, 0.0)
		fixed.step(1.0 / 60.0, rx, 0.0)
		diff = maxf(diff, absf(live.tip() - fixed.tip()))
	check(diff > 0.05, "changing frequency and damping while it runs changes the motion")


func test_frame_rates() -> void:
	var cfg := {"segments": 4, "length": 400.0, "stiffness": "low", "drag": 0.3, "wind": 0.5}
	var root := func(t: float) -> Vector2: return Vector2(70.0 * sin(t * 3.0), 0.25 * sin(t * 2.0))
	var curves := {}
	for fps in [30, 60, 144]:
		curves[fps] = run_chain(cfg, fps, 10.0, root)
	# compare at whole seconds
	var worst := {}
	for fps in [30, 144]:
		var w := 0.0
		for s in range(1, 11):
			var a: float = (curves[60][s * 60 - 1] as Array)[1]
			var b: float = (curves[fps][s * fps - 1] as Array)[1]
			w = maxf(w, absf(a - b))
		worst[fps] = w
		check(w < 0.08, "%d fps follows 60 fps (worst difference %f)" % [fps, w])
	# smooth at 144 fps: no frame without a step shows as a stop (the output changes in nearly every frame)
	var still_frames := 0
	var c144: Array = curves[144]
	for i in range(144, c144.size()):
		if absf(float(c144[i][1]) - float(c144[i - 1][1])) < 1e-9:
			still_frames += 1
	check(still_frames < 5, "at 144 fps the output moves in every frame (%d standing)" % still_frames)
	# irregular frames
	var c := PuppeteerChain.new(cfg)
	var rng := RandomNumberGenerator.new()
	rng.seed = 3
	var t := 0.0
	var ref := PuppeteerChain.new(cfg)
	var rt := 0.0
	for i in 600:
		var d := rng.randf_range(0.004, 0.04)
		t += d
		var r: Vector2 = root.call(t)
		c.step(d, r.x, r.y)
	for i in int(t * 120.0):
		rt += 1.0 / 120.0
		var r2: Vector2 = root.call(rt)
		ref.step(1.0 / 120.0, r2.x, r2.y)
	check(absf(c.tip() - ref.tip()) < 0.12, "irregular frame times give the motion of a steady one (%f vs %f)" % [c.tip(), ref.tip()])


func test_robust() -> void:
	var c := PuppeteerChain.new({"segments": 6, "length": 600.0, "stiffness": "soft", "drag": 0.0, "wind": 1.0})
	for i in 100:
		c.step(0.016, 50.0 * sin(float(i)), 0.3)
	for d in [5.0, 100.0, 0.0, -1.0, INF, NAN]:
		c.step(d, 1000.0, 1.0)
		var ok := is_finite(c.tip()) and absf(c.tip()) <= 1.0
		for k in range(0, c.segments + 1):
			ok = ok and is_finite(c.joint(k).x) and is_finite(c.joint(k).y)
		check(ok, "a frame of %s s leaves it sane" % str(d))
	# a jump of the root is carried over a frame, not teleported through the chain
	var j := PuppeteerChain.new({"segments": 3, "length": 300.0, "stiffness": "mid"})
	j.step(0.016, 0.0, 0.0)
	j.step(0.016, 5000.0, 0.0)
	var span := 0.0
	for k in range(1, 4):
		span = maxf(span, j.joint(k).distance_to(j.joint(k - 1)))
	check(span < 120.0 and is_finite(span), "a jump of the root keeps the rods whole (%f)" % span)
	var intense := PuppeteerChain.new({"segments": 2, "length": 200.0, "intensity": 0.0})
	intense.step(0.1, 100.0, 0.0)
	check(intense.tip() == 0.0, "intensity 0 gives 0")


# ---------------------------------------------------------------------------------------------------------------

func figure_doc() -> PuppeteerDocument:
	var doc := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")
	check(doc != null, "the demo figure opens")
	return doc


func test_validation() -> void:
	var base := figure_doc().document
	var d: Dictionary = base.duplicate(true)
	check(PuppeteerFigureData.validate(d).is_empty(), "the demo figure validates")
	d["chains"] = [{"id": "c", "segments": 3, "length": 300, "inputs": [{"param": "head_angle_x", "weight": 1.0}], "outputs": [{"segment": "tip", "param": "cheek_blush"}]}]
	check(PuppeteerFigureData.validate(d).is_empty(), "a good chain validates (%s)" % str(PuppeteerFigureData.validate(d)))
	for bad: Dictionary in [
		{"segments": 0}, {"segments": 9}, {"segments": 2.5}, {"length": 0}, {"inputs": [{"param": "nope"}]},
		{"inputs": [{"param": "head_angle_x", "kind": "sideways"}]}, {"outputs": []}, {"outputs": [{"segment": "tip", "param": "nope"}]},
		{"outputs": [{"segment": 3, "param": "cheek_blush"}]}, {"outputs": [{"segment": -1, "param": "cheek_blush"}]},
	]:
		var e: Dictionary = d.duplicate(true)
		(e["chains"][0] as Dictionary).merge(bad, true)
		check(not PuppeteerFigureData.validate(e).is_empty(), "a bad chain is refused: %s" % str(bad))
	var twice: Dictionary = d.duplicate(true)
	twice["chains"].append((twice["chains"][0] as Dictionary).duplicate(true))
	check(not PuppeteerFigureData.validate(twice).is_empty(), "the same id twice is refused")


func test_document() -> void:
	var doc := figure_doc()
	var ins := [{"param": "head_angle_x", "weight": 1.0}, {"param": "head_angle_z", "weight": 0.5, "kind": "angle"}]
	var outs := [{"segment": 0, "param": "cheek_blush", "scale": 1.0}]
	check(doc.add_chain("hair", ins, outs, {"segments": 3, "length": 300.0, "stiffness": "low"}), "add_chain")
	check((doc.document["chains"] as Array).size() == 1, "the chain is in the document")
	check(PuppeteerFigureData.validate(doc.document).is_empty(), "and the document validates")
	check(not doc.add_chain("hair", ins, outs, {}), "the same id is refused")
	check(not doc.add_chain("h2", ins, outs, {"segments": 3}), "an output that is taken is refused")
	check(not doc.add_chain("h3", ins, [{"segment": 5, "param": "mouth_smile"}], {"segments": 3}), "a segment out of range is refused")
	check(not doc.add_chain("h4", [{"param": "mouth_smile"}], [{"segment": 0, "param": "mouth_smile"}], {"segments": 3}), "an output that is its own input is refused")
	check(not doc.add_chain("h5", ins, [{"segment": 0, "param": "mouth_smile"}], {"segments": 3, "stiffness": "rubber"}), "an unknown stiffness is refused")
	check(not doc.add_chain("h6", [], outs, {}), "a chain without inputs is refused")
	check(doc.set_chain_value("hair", "drag", 0.8) and is_equal_approx(float(doc.document["chains"][0]["drag"]), 0.8), "set_chain_value")
	check(doc.set_chain_value("hair", "frequency", 1.7) and not (doc.document["chains"][0] as Dictionary).has("stiffness"), "a frequency replaces the stiffness name")
	check(not doc.set_chain_value("hair", "drag", 0.8), "no change, no step")
	check(doc.set_chain_value("hair", "scale", 2.0) and is_equal_approx(float(doc.document["chains"][0]["outputs"][0]["scale"]), 2.0), "scale sets every output")
	check(not doc.set_chain_value("hair", "colour", 1.0) and not doc.set_chain_value("nope", "drag", 0.1), "an unknown field or chain is refused")
	doc.undo()
	check(is_equal_approx(float(doc.document["chains"][0]["outputs"][0]["scale"]), 1.0), "undo takes the last change back")
	check(doc.remove_chain("hair") and (doc.document["chains"] as Array).is_empty(), "remove_chain")
	doc.undo()
	check((doc.document["chains"] as Array).size() == 1, "and undo brings it back")
	# deleting a slider that a chain uses
	var before_param := String(doc.document["chains"][0]["outputs"][0]["param"])
	doc.remove_parameter(before_param)
	check(doc.find_parameter(before_param).is_empty(), "a slider that is an output of a chain can be deleted")
	check((doc.document["chains"] as Array).is_empty(), "and the chain without outputs goes with it")


func test_figure() -> void:
	var doc := figure_doc()
	# a rotating output: hair swings the head part through the "head_angle_z" key shape; use the cheek slider as a simple readable output
	check(doc.add_chain("sway", [{"param": "head_angle_x", "weight": 1.0}], [{"segment": "tip", "param": "cheek_blush", "scale": 0.5}], {"segments": 3, "length": 300.0, "stiffness": "mid"}), "a chain on the demo figure")
	var holder := Node2D.new()
	root.add_child(holder)
	var with_chain := PuppeteerFigure.new()
	with_chain.data = doc.make_figure_data()
	with_chain.auto_blink = false
	with_chain.auto_breath = false
	holder.add_child(with_chain)
	var plain := PuppeteerFigure.new()
	plain.data = PuppeteerFigureData.from_file("res://addons/puppeteer/demo/pomi.puppet", [])
	plain.auto_blink = false
	plain.auto_breath = false
	holder.add_child(plain)
	await process_frame
	var backend := with_chain.get_backend()
	check(backend != null and plain.get_backend() != null, "both figures build")
	var blush_base: float = backend.get_effective_parameter("cheek_blush")
	var moved := 0.0
	for i in 120:
		with_chain.set_parameter("head_angle_x", 25.0 if i < 60 else -25.0)
		plain.set_parameter("head_angle_x", 25.0 if i < 60 else -25.0)
		with_chain._process(1.0 / 60.0)
		plain._process(1.0 / 60.0)
		moved = maxf(moved, absf(backend.get_effective_parameter("cheek_blush") - blush_base))
	check(moved > 0.01, "the chain moves its output slider when the head turns (%f)" % moved)
	check(is_equal_approx(plain.get_backend().get_effective_parameter("cheek_blush"), blush_base), "a figure without chains is unchanged")
	check(is_equal_approx(with_chain.get_parameter("cheek_blush"), plain.get_parameter("cheek_blush")), "the base value of the output slider is not touched")
	# paused physics: rest
	with_chain.physics_enabled = false
	for i in 5:
		with_chain._process(1.0 / 60.0)
	check(absf(backend.get_effective_parameter("cheek_blush") - plain.get_backend().get_effective_parameter("cheek_blush")) < 1e-4, "with physics paused the chain rests")
	with_chain.physics_enabled = true
	for i in 3:
		with_chain._process(5.0) # a long frame
	var v: float = backend.get_effective_parameter("cheek_blush")
	check(is_finite(v) and v >= 0.0 and v <= 1.0, "a long frame leaves the slider in its range (%f)" % v)
	holder.queue_free()
	await process_frame


func test_demo() -> void:
	var errors := []
	var data := PuppeteerFigureData.from_file("res://addons/puppeteer/demo/pomi_swing.puppet", errors)
	check(data != null, "the swing demo loads: %s" % str(errors))
	if data == null:
		return
	check(PuppeteerFigureData.validate(data.document).is_empty() and (data.document["chains"] as Array).size() == 3, "it validates and has three chains")
	var f := PuppeteerFigure.new()
	f.data = data
	f.auto_blink = false
	f.auto_breath = false
	root.add_child(f)
	f.play_motion("sway", true)
	var rt := f.get_backend() as PuppeteerRuntime
	var rest := rt.get_mesh_vertices("lock_l").duplicate()
	var moved := 0.0
	var tip_moved := 0.0
	var root_moved := 0.0
	for i in 240:
		f._process(1.0 / 60.0)
		var v := rt.get_mesh_vertices("lock_l")
		# the last row (the tip) of the strand swings more than the first (the root)
		var n := v.size()
		tip_moved = maxf(tip_moved, (v[n - 1] - rest[n - 1]).length())
		root_moved = maxf(root_moved, (v[0] - rest[0]).length())
		moved = maxf(moved, absf(v[n - 1].x - rest[n - 1].x))
	check(moved > 5.0, "the lock bends sideways while the head sways (%f px)" % moved)
	check(tip_moved > root_moved, "more at the tip than at the root (%f > %f)" % [tip_moved, root_moved])
	f.queue_free()


func test_bend() -> void:
	# one mesh under a curve node, bent by a chain with no output slider
	var errors := []
	var data := PuppeteerFigureData.from_file("res://addons/puppeteer/demo/pomi_swing.puppet", errors)
	var doc: Dictionary = data.document.duplicate(true)
	var chain: Dictionary = doc["chains"][0]
	var d2 := doc.duplicate(true)
	(d2["chains"][0] as Dictionary)["bend"] = "head_warp" # not a curve node
	check(not PuppeteerFigureData.validate(d2).is_empty(), "bend must name a curve node")
	d2 = doc.duplicate(true)
	(d2["chains"][0] as Dictionary)["bend"] = "nope"
	check(not PuppeteerFigureData.validate(d2).is_empty(), "bend must name an existing node")
	d2 = doc.duplicate(true)
	(d2["chains"][0] as Dictionary)["outputs"] = []
	check(PuppeteerFigureData.validate(d2).is_empty(), "a chain with bend needs no output slider")
	# frame rates: the tip of the strand at whole seconds
	var tips := {}
	for fps in [30, 60, 144]:
		var f := PuppeteerFigure.new()
		f.data = PuppeteerFigureData.from_file("res://addons/puppeteer/demo/pomi_swing.puppet", [])
		f.auto_blink = false
		f.auto_breath = false
		f.set_process(false)
		root.add_child(f)
		f.play_motion("sway", true)
		var rt := f.get_backend() as PuppeteerRuntime
		var series := []
		for i in fps * 6:
			f._process(1.0 / float(fps))
			if (i + 1) % fps == 0:
				var v := rt.get_mesh_vertices("lock_r")
				series.append(v[v.size() - 1].x)
		tips[fps] = series
		f.queue_free()
	var worst := 0.0
	for k in (tips[60] as Array).size():
		worst = maxf(worst, absf(float(tips[30][k]) - float(tips[60][k])))
		worst = maxf(worst, absf(float(tips[144][k]) - float(tips[60][k])))
	check(worst < 12.0, "the bent strand is the same at 30, 60 and 144 fps (worst %f px of a 200 px lock)" % worst)
	# a long frame leaves the strand whole
	var g := PuppeteerFigure.new()
	g.data = PuppeteerFigureData.from_file("res://addons/puppeteer/demo/pomi_swing.puppet", [])
	g.set_process(false)
	root.add_child(g)
	g.play_motion("sway", true)
	var rt2 := g.get_backend() as PuppeteerRuntime
	for i in 30:
		g._process(1.0 / 60.0)
	g._process(7.0)
	var ok := true
	for v: Vector2 in rt2.get_mesh_vertices("lock_l"):
		ok = ok and is_finite(v.x) and is_finite(v.y) and absf(v.x) < 1000.0 and absf(v.y) < 1000.0
	check(ok, "after a 7 s frame every vertex is finite and near the figure")
	# physics paused: the strand is straight again
	g.physics_enabled = false
	g._process(1.0 / 60.0)
	g._process(1.0 / 60.0)
	var straight := true
	var v0 := rt2.get_mesh_vertices("lock_l")
	var base := PuppeteerFigure.new()
	base.data = PuppeteerFigureData.from_file("res://addons/puppeteer/demo/pomi_swing.puppet", [])
	base.set_process(false)
	root.add_child(base)
	base.physics_enabled = false
	g.stop_motion()
	for i in 90:
		g._process(1.0 / 60.0)
	base._process(1.0 / 60.0)
	var vb := (base.get_backend() as PuppeteerRuntime).get_mesh_vertices("lock_l")
	var vg := rt2.get_mesh_vertices("lock_l")
	for i in vb.size():
		straight = straight and vb[i].distance_to(vg[i]) < 1.0
	check(straight, "with physics paused the strand is back in its drawn shape")
	g.queue_free()
	base.queue_free()
	# removing the curve takes the bend away
	var pdoc := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi_swing.puppet")
	check(pdoc.remove_deformer("lock_l_bend"), "a curve that a chain bends can be removed")
	var left := false
	for c: Dictionary in pdoc.document["chains"]:
		left = left or String(c["id"]) == "lock_l"
	check(not left, "and the chain without outputs goes with it")


func test_iki() -> void:
	var model := {
		"version": 1, "name": "chain test", "canvas": {"width": 200, "height": 200},
		"parameters": [
			{"id": "AngleZ", "min": -30, "max": 30, "default": 0},
			{"id": "HairA", "min": -45, "max": 45, "default": 0},
			{"id": "HairB", "min": -45, "max": 45, "default": 0},
		],
		"parts": [],
		"deformers": [{"id": "head", "pivot": {"x": 0, "y": 0}, "bindings": [{"parameter": "AngleZ", "channel": "rotate", "from": -30, "to": 30}]}],
		"physicsChains": [{"id": "hair", "anchorDeformer": "head", "gravity": {"angle": -90, "strength": 1},
			"segments": [{"output": {"parameter": "HairA", "scale": 1}, "mass": 1, "stiffness": 20, "damping": 1}, {"output": {"parameter": "HairB", "scale": 1}, "mass": 1, "stiffness": 10, "damping": 1}]}],
	}
	var result := PuppeteerIkiImport.import_model(model)
	var report: Dictionary = result.get("report", {})
	var doc: Dictionary = result.get("document", {})
	check(not doc.is_empty(), "the model imports (%s)" % str(result.get("errors", "")))
	var chains: Array = doc.get("chains", [])
	check(chains.size() == 1, "the chain is imported")
	if chains.size() == 1:
		var c: Dictionary = chains[0]
		check((c["outputs"] as Array).size() == 2 and (c["inputs"] as Array).size() == 1 and String(c["inputs"][0]["kind"]) == "angle", "two outputs, the head angle as input")
		check(PuppeteerFigureData.validate(doc).is_empty(), "the imported figure validates (%s)" % str(PuppeteerFigureData.validate(doc)))
	var skipped: Array = report.get("skipped", [])
	var approx: Array = report.get("approximated", [])
	check(skipped.is_empty() and not approx.is_empty(), "it is reported as approximated, not skipped (%s / %s)" % [str(skipped), str(approx)])
	var loose := model.duplicate(true)
	loose["deformers"] = []
	var r2 := PuppeteerIkiImport.import_model(loose)
	check(not (r2.get("report", {}) as Dictionary).get("skipped", []).is_empty(), "a chain whose anchor nothing moves is reported as skipped")
