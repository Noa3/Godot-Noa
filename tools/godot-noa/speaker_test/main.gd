extends Control
## Lautsprechertest: spielt der Reihe nach jeden Lautsprecher einer Anlage und nennt ihn.
## Jeder Lautsprecher bekommt eine eigene Anzahl Pieptöne (vorne links 1, Mitte 2, vorne rechts 3,
## seitlich rechts 4, hinten rechts 5, hinten links 6, seitlich links 7), dazu steht der Name auf dem Bildschirm.
## Der Subwoofer (LFE) bekommt in Godot jeden 3D-Ton mit, er hat darum einen eigenen Brummton.

const SPEAKERS := [
	{"name": "Vorne links", "dir": Vector3(-1, 0, -1), "beeps": 1, "pitch": 440.0},
	{"name": "Mitte", "dir": Vector3(0, 0, -1), "beeps": 2, "pitch": 523.0},
	{"name": "Vorne rechts", "dir": Vector3(1, 0, -1), "beeps": 3, "pitch": 659.0},
	{"name": "Seite rechts", "dir": Vector3(1, 0, 0), "beeps": 4, "pitch": 587.0},
	{"name": "Hinten rechts", "dir": Vector3(1, 0, 1), "beeps": 5, "pitch": 494.0},
	{"name": "Hinten links", "dir": Vector3(-1, 0, 1), "beeps": 6, "pitch": 392.0},
	{"name": "Seite links", "dir": Vector3(-1, 0, 0), "beeps": 7, "pitch": 349.0},
]
# Which speakers a mode has (indexes into SPEAKERS): stereo, 3.1, 5.1, 7.1.
const MODE_SPEAKERS := [[0, 2], [0, 1, 2], [0, 1, 2, 4, 5], [0, 1, 2, 3, 4, 5, 6]]

var status: Label
var mode_box: OptionButton
var binaural_box: CheckBox
var running := false

func _ready() -> void:
	get_viewport().audio_listener_enable_3d = true
	add_child(Camera3D.new())
	get_child(0).make_current()

	var box := VBoxContainer.new()
	box.set_anchors_preset(Control.PRESET_FULL_RECT)
	box.offset_left = 24
	box.offset_top = 24
	box.offset_right = -24
	box.offset_bottom = -24
	add_child(box)

	status = Label.new()
	status.add_theme_font_size_override("font_size", 36)
	status.text = "Bereit"
	box.add_child(status)

	var info := Label.new()
	info.autowrap_mode = TextServer.AUTOWRAP_WORD
	info.text = "Gerät: %s, Aufbau des Geräts: %s" % [AudioServer.get_driver_name(), _mode_name(AudioServer.get_driver_speaker_mode())]
	box.add_child(info)

	var row := HBoxContainer.new()
	box.add_child(row)
	var label := Label.new()
	label.text = "Das Spiel mischt für: "
	row.add_child(label)
	mode_box = OptionButton.new()
	for item in ["Automatisch (wie das Gerät)", "Stereo", "Surround 3.1", "Surround 5.1", "Surround 7.1"]:
		mode_box.add_item(item)
	mode_box.item_selected.connect(_on_mode_selected)
	row.add_child(mode_box)

	binaural_box = CheckBox.new()
	binaural_box.text = "Kopfhörer-Modus (nur Stereo): Laufzeit und Dämpfung zwischen den Ohren"
	binaural_box.toggled.connect(func(on): AudioServer.set_binaural_headphones(on))
	box.add_child(binaural_box)

	var all := Button.new()
	all.text = "Jeden Lautsprecher der Reihe nach"
	all.pressed.connect(_play_all)
	box.add_child(all)

	var grid := GridContainer.new()
	grid.columns = 4
	box.add_child(grid)
	for i in SPEAKERS.size():
		var b := Button.new()
		b.text = "%s (%d×)" % [SPEAKERS[i].name, SPEAKERS[i].beeps]
		b.pressed.connect(_play_one.bind(i))
		grid.add_child(b)
	var lfe := Button.new()
	lfe.text = "Subwoofer (Brummton)"
	lfe.pressed.connect(_play_lfe)
	grid.add_child(lfe)

	var circle := Button.new()
	circle.text = "Quelle einmal um den Hörer kreisen lassen"
	circle.pressed.connect(_play_circle)
	box.add_child(circle)

func _mode_name(mode: int) -> String:
	return ["Stereo", "Surround 3.1", "Surround 5.1", "Surround 7.1"][mode]

func _on_mode_selected(index: int) -> void:
	AudioServer.set_speaker_mode_override(index - 1)
	# Der Wechsel dauert einen Augenblick.
	status.text = "Mischt jetzt für: " + _mode_name(AudioServer.get_speaker_mode())

func _tone(pitch: float, seconds: float) -> AudioStreamWAV:
	var wav := AudioStreamWAV.new()
	wav.format = AudioStreamWAV.FORMAT_16_BITS
	wav.mix_rate = 44100
	var count := int(44100 * seconds)
	var data := PackedByteArray()
	data.resize(count * 2)
	for i in count:
		# Kurze Ein- und Ausblendung gegen Knacken.
		var env := minf(1.0, minf(i / 400.0, (count - i) / 400.0))
		data.encode_s16(i * 2, int(sin(i * TAU * pitch / 44100.0) * 11000.0 * env))
	wav.data = data
	return wav

func _spawn(dir: Vector3, stream: AudioStream) -> AudioStreamPlayer3D:
	var p := AudioStreamPlayer3D.new()
	p.stream = stream
	p.position = dir.normalized() * 3.0
	p.attenuation_model = AudioStreamPlayer3D.ATTENUATION_DISABLED
	p.panning_strength = 2.0
	p.finished.connect(p.queue_free)
	add_child(p)
	p.play()
	return p

func _beeps(index: int) -> void:
	var speaker: Dictionary = SPEAKERS[index]
	status.text = "%s (%d Pieptöne)" % [speaker.name, speaker.beeps]
	var tone := _tone(speaker.pitch, 0.25)
	for i in speaker.beeps:
		_spawn(speaker.dir, tone)
		await get_tree().create_timer(0.45).timeout

func _play_one(index: int) -> void:
	if running:
		return
	running = true
	await _beeps(index)
	running = false

func _play_all() -> void:
	if running:
		return
	running = true
	var mode := AudioServer.get_speaker_mode()
	for index in MODE_SPEAKERS[mode]:
		await _beeps(index)
		await get_tree().create_timer(0.6).timeout
	status.text = "Fertig"
	running = false

func _play_lfe() -> void:
	if running:
		return
	running = true
	status.text = "Subwoofer: tiefer Brummton (kommt auch leise aus den anderen Lautsprechern)"
	var p := _spawn(Vector3(0, 0, -1), _tone(45.0, 1.5))
	p.surround_center_level = 0.0
	await get_tree().create_timer(1.8).timeout
	running = false

func _play_circle() -> void:
	if running:
		return
	running = true
	status.text = "Quelle kreist um den Hörer"
	var wav := _tone(500.0, 4.0)
	var p := _spawn(Vector3(0, 0, -1), wav)
	var t := 0.0
	while t < 4.0:
		var delta := get_process_delta_time()
		t += delta
		p.position = Vector3(sin(t * TAU / 4.0), 0, -cos(t * TAU / 4.0)) * 3.0
		await get_tree().process_frame
	running = false
