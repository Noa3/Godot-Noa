class_name PuppeteerLipTrack
extends RefCounted
## The mouth of a figure over time, made from a sound, for a figure that speaks. The whole track is known in advance, so
## every value is computed once with windows centered on each moment: smoothing adds no delay, and the mouth can run a
## little ahead of the sound (an early mouth goes unnoticed, a late one does not).
##
## Two sources:
##   - a vowel file ("vowels.json", format below) from an analysis of the sound: the mouth gets the shape of the vowel
##   - the sound alone ([method from_stream], [method from_pcm]): the mouth opens and closes with the loudness
##
## [codeblock]
## var track := PuppeteerLipTrack.from_file("res://voice/hello.vowels.json")   # null if the file is unusable
## var mouth := track.sample(1.25)        # Vector3(open 0..1, wide -1..1, round 0..1) at 1.25 s of the sound
## [/codeblock]
##
## Vowel file, version 1: [code]{"version": 1, "rate": 50, "vowels": "aiueo", "w": [[a,i,u,e,o], ...], "vol": [0..1, ...],
## "close": [0|1, ...]}[/code]. [code]rate[/code] frames per second; [code]w[i][/code] the weight of each vowel in frame i;
## [code]vol[i][/code] the loudness; [code]close[/code] (optional) is 1 where a consonant shuts the mouth.
##
## The method is that of layered-avatar-studio (MIT, Tenshi Hinanawi) and, through it, mesh-avatar-studio (MIT, Yuki Shindo) and
## Keshin2D (MIT, rotejin): see THIRD_PARTY_NOTICES.md in this folder's parent.

## Mouth of each vowel at full loudness: [open, wide, round]. wide: -1 pursed ... 1 stretched.
const VOWEL_SHAPES := [
	[0.95, 0.0, 0.0], # a
	[0.32, 1.0, 0.0], # i
	[0.46, -1.0, 1.0], # u
	[0.56, 0.6, 0.0], # e
	[0.8, -0.7, 1.0], # o
]
## The loudness of a vowel file dies away after the sound has stopped (about x0.877 per 10 ms in the files this format comes
## from). Undoing it closes the mouth with the sound and deepens the dips of m and b.
const RELEASE := 0.076
## Contrast of the vowel weights: spoken vowels come out mixed, a plain mean gives a slack mouth.
const CONTRAST := 3.0
## Loudness below this is silence.
const SILENCE := 0.03
## Frames per second of the loudness measured from a sound.
const LOUDNESS_RATE := 100.0

## Length of the track in seconds.
var duration := 0.0
## True if the mouth has vowel shapes, false if it follows the loudness only.
var has_vowels := false
## Problems that did not stop the track from being made (a file much longer or shorter than the sound, ...).
var warnings := PackedStringArray()

var _rate := 100.0
var _lead := 0.02
var _open := PackedFloat32Array()
var _wide := PackedFloat32Array()
var _round := PackedFloat32Array()


## Reads a vowel file. Returns null if it cannot be used; [param errors] (an Array) gets the reason.
## [param options]: [code]smooth[/code] (width of the smoothing window in seconds, default 0.08), [code]lead[/code]
## (seconds the mouth runs ahead of the sound, default 0.02), [code]vowels[/code] (false = loudness only).
static func from_file(path: String, errors: Array = [], options := {}) -> PuppeteerLipTrack:
	var file := FileAccess.open(path, FileAccess.READ)
	if file == null:
		errors.append("%s: cannot be opened" % path)
		return null
	return from_json(file.get_as_text(), errors, options)


static func from_json(text: String, errors: Array = [], options := {}) -> PuppeteerLipTrack:
	var parsed: Variant = JSON.parse_string(text)
	if not parsed is Dictionary:
		errors.append("vowels.json: not an object")
		return null
	return from_timeline(parsed, errors, options)


## [param timeline] is the dictionary of a vowel file.
static func from_timeline(timeline: Dictionary, errors: Array = [], options := {}) -> PuppeteerLipTrack:
	var problem := validate_timeline(timeline)
	if not problem.is_empty():
		errors.append("vowels.json: " + problem)
		return null
	var track := PuppeteerLipTrack.new()
	track._build(float(timeline["rate"]), timeline["vol"], timeline["w"], timeline.get("close", []), options)
	return track


## "" if the dictionary is a usable vowel file (version 1), else what is wrong with it.
static func validate_timeline(o: Dictionary) -> String:
	if not (o.get("version") is float or o.get("version") is int) or int(o["version"]) != 1:
		return "unsupported version %s" % str(o.get("version"))
	if not _is_num(o.get("rate")) or float(o["rate"]) <= 0.0:
		return "rate must be a positive number"
	if o.get("vowels") != "aiueo":
		return "vowels must be \"aiueo\""
	var vol: Variant = o.get("vol")
	if not vol is Array or (vol as Array).is_empty():
		return "vol must be a list of numbers"
	for v: Variant in vol:
		if not _is_num(v):
			return "vol must be a list of numbers"
	var w: Variant = o.get("w")
	if not w is Array or (w as Array).size() != (vol as Array).size():
		return "w must hold 5 weights for every vol"
	for f: Variant in w:
		if not f is Array or (f as Array).size() != 5:
			return "w must hold 5 weights for every vol"
		for x: Variant in f:
			if not _is_num(x):
				return "w must hold 5 weights for every vol"
	if o.has("close"):
		var c: Variant = o["close"]
		if not c is Array or (c as Array).size() != (vol as Array).size():
			return "close must hold 0 or 1 for every vol"
		for x: Variant in c:
			if not _is_num(x) or (float(x) != 0.0 and float(x) != 1.0):
				return "close must hold 0 or 1 for every vol"
	return ""


static func _is_num(v: Variant) -> bool:
	return (v is float or v is int) and is_finite(float(v))


## A track from a sound alone: the mouth opens and closes with the loudness. [param stream] must be an [AudioStreamWAV]
## (8 or 16 bit, mono or stereo, not compressed). Returns null with the reason in [param errors] for any other stream.
static func from_stream(stream: AudioStream, errors: Array = [], options := {}) -> PuppeteerLipTrack:
	var pcm := decode_wav(stream, errors)
	if pcm.is_empty():
		return null
	return from_pcm(pcm, float((stream as AudioStreamWAV).mix_rate), options)


## A track whose vowels are found in the sound itself ([PuppeteerVowelDetector]): the same as a vowel file made by an analysis,
## but approximate, and it costs script time (about 10 ms per frame of 20 ms: a 10 s sound takes about 5 s). Do it once while
## making the sound and keep the result ([method PuppeteerVowelDetector.analyze_pcm] returns the vowel file's data), or let
## [PuppeteerSpeaker] do it on a worker thread. [param options] are those of [method from_pcm] and of
## [method PuppeteerVowelDetector.analyze_pcm] ([code]fps[/code], [code]gain[/code], [code]profile[/code], [code]progress[/code]). null if the analysis was stopped.
static func from_pcm_vowels(pcm: PackedFloat32Array, mix_rate: float, options := {}) -> PuppeteerLipTrack:
	var timeline := PuppeteerVowelDetector.analyze_pcm(pcm, mix_rate, options)
	if timeline.is_empty():
		return null
	var errors := []
	var track := from_timeline(timeline, errors, options)
	if track != null:
		track.warnings.append("the vowels were estimated from the sound")
	return track


## A track from samples (mono, -1..1) alone.
static func from_pcm(pcm: PackedFloat32Array, mix_rate: float, options := {}) -> PuppeteerLipTrack:
	var vol := loudness(pcm, mix_rate)
	var w: Array = []
	w.resize(vol.size())
	var a := [1.0, 0.0, 0.0, 0.0, 0.0]
	for i in vol.size():
		w[i] = a
	var track := PuppeteerLipTrack.new()
	var opt := options.duplicate()
	opt["vowels"] = false
	track._build(LOUDNESS_RATE, vol, w, [], opt)
	return track


## Reads a vowel file together with its sound: a file without a usable [code]vol[/code] gets the loudness measured from the
## sound, and a missing or broken file falls back to the loudness alone (the reason goes to [member warnings]).
static func from_timeline_and_stream(timeline: Variant, stream: AudioStream, options := {}) -> PuppeteerLipTrack:
	var errors := []
	var pcm := decode_wav(stream, errors) if stream != null else PackedFloat32Array()
	var mix_rate := float((stream as AudioStreamWAV).mix_rate) if stream is AudioStreamWAV else 44100.0
	var warn := PackedStringArray()
	if timeline is Dictionary:
		var o: Dictionary = (timeline as Dictionary).duplicate()
		if not o.has("version"):
			o["version"] = 1
		if not o.has("vowels"):
			o["vowels"] = "aiueo"
		var rate := float(o.get("rate", 0.0))
		if not o.has("vol") and o.get("w") is Array and rate > 0.0 and not pcm.is_empty():
			var measured := loudness(pcm, mix_rate)
			var vol := []
			for i in (o["w"] as Array).size():
				vol.append(measured[mini(measured.size() - 1, int(float(i) * LOUDNESS_RATE / rate))])
			o["vol"] = vol
		var track := from_timeline(o, errors, options)
		if track != null:
			if not pcm.is_empty():
				var off := track.duration - float(pcm.size()) / mix_rate
				if absf(off) > 0.3:
					track.warnings.append("the vowel file is %.1f s %s than the sound" % [absf(off), "longer" if off > 0.0 else "shorter"])
			return track
		warn.append(String(errors[0]) + "; the mouth follows the loudness only")
	elif timeline != null:
		warn.append("no usable vowel file; the mouth follows the loudness only")
	else:
		warn.append("no vowel file; the mouth follows the loudness only")
	if pcm.is_empty():
		return null
	var fallback := from_pcm(pcm, mix_rate, options)
	fallback.warnings.append_array(warn)
	return fallback


## Loudness of a sound, [constant LOUDNESS_RATE] values per second, 0..1: the RMS of each 10 ms, divided by the 95th
## percentile of the sounding frames, and dying away by x0.877 per frame (the scale of the "vol" of a vowel file).
static func loudness(pcm: PackedFloat32Array, mix_rate: float) -> PackedFloat32Array:
	var frames := int(ceil(float(pcm.size()) / mix_rate * LOUDNESS_RATE))
	var rms := PackedFloat32Array()
	rms.resize(frames)
	for i in frames:
		var a := int(floor(float(i) * mix_rate / LOUDNESS_RATE))
		var b := mini(pcm.size(), int(floor(float(i + 1) * mix_rate / LOUDNESS_RATE)))
		var e := 0.0
		for k in range(a, b):
			e += pcm[k] * pcm[k]
		rms[i] = sqrt(e / maxf(1.0, float(b - a)))
	var sounding := PackedFloat32Array()
	for v in rms:
		if v > 1e-3:
			sounding.append(v)
	sounding.sort()
	var ref := sounding[int(floor(0.95 * float(sounding.size() - 1)))] if not sounding.is_empty() else 1.0
	var out := PackedFloat32Array()
	out.resize(frames)
	var v := 0.0
	for i in frames:
		v = maxf(minf(1.0, rms[i] / ref), v * 0.877)
		out[i] = v
	return out


## The samples of an [AudioStreamWAV] as mono floats (-1..1). Empty, with the reason in [param errors], if it cannot be read.
static func decode_wav(stream: AudioStream, errors: Array = []) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	if not stream is AudioStreamWAV:
		errors.append("only AudioStreamWAV can be read; use a vowel file or WAV data")
		return out
	var wav := stream as AudioStreamWAV
	var bytes := wav.data
	var channels := 2 if wav.stereo else 1
	match wav.format:
		AudioStreamWAV.FORMAT_8_BITS:
			var n := bytes.size() / channels
			out.resize(n)
			for i in n:
				var s := 0.0
				for c in channels:
					s += float(bytes[i * channels + c] if bytes[i * channels + c] < 128 else bytes[i * channels + c] - 256) / 128.0
				out[i] = s / float(channels)
		AudioStreamWAV.FORMAT_16_BITS:
			var n := bytes.size() / (2 * channels)
			out.resize(n)
			for i in n:
				var s := 0.0
				for c in channels:
					s += float(bytes.decode_s16((i * channels + c) * 2)) / 32768.0
				out[i] = s / float(channels)
		_:
			errors.append("this WAV is compressed; only 8 and 16 bit can be read")
	return out


## Seconds of sound.
func get_duration() -> float:
	return duration


## The mouth at [param t] seconds of the sound: [code]Vector3(open, wide, round)[/code]. [code]open[/code] 0..1,
## [code]wide[/code] -1 (pursed) ..1 (stretched), [code]round[/code] 0..1. Closed (all 0) outside of the sound.
func sample(t: float) -> Vector3:
	var n := _open.size()
	var x := (t + _lead) * _rate
	if not x >= 0.0 or x >= float(n):
		return Vector3.ZERO
	var i := mini(n - 1, int(floor(x)))
	var j := mini(n - 1, i + 1)
	var f := x - float(i)
	return Vector3(
			_open[i] + (_open[j] - _open[i]) * f,
			_wide[i] + (_wide[j] - _wide[i]) * f,
			_round[i] + (_round[j] - _round[i]) * f)


func _build(rate: float, vol: Variant, weights: Variant, close: Variant, options: Dictionary) -> void:
	var n: int = (vol as Array).size() if vol is Array else (vol as PackedFloat32Array).size()
	_rate = rate
	duration = float(n) / rate
	_lead = float(options.get("lead", 0.02))
	has_vowels = options.get("vowels", true) != false
	var loud := PackedFloat32Array()
	loud.resize(n)
	var raw_open := PackedFloat32Array()
	var raw_wide := PackedFloat32Array()
	var raw_round := PackedFloat32Array()
	raw_open.resize(n)
	raw_wide.resize(n)
	raw_round.resize(n)
	for i in n:
		var v := float(vol[i])
		var falling := minf(0.0, v - float(vol[i - 1])) * rate if i > 0 else 0.0
		var l := minf(1.0, v + RELEASE * falling)
		loud[i] = 0.0 if l < SILENCE else l
		raw_open[i] = VOWEL_SHAPES[0][0]
		if not has_vowels:
			continue
		var e := [0.0, 0.0, 0.0, 0.0, 0.0]
		var total := 0.0
		for k in 5:
			e[k] = pow(maxf(0.0, float(weights[i][k])), CONTRAST)
			total += e[k]
		if total <= 0.0:
			continue
		var o := 0.0
		var w := 0.0
		var r := 0.0
		for k in 5:
			var share: float = e[k] / total
			o += share * VOWEL_SHAPES[k][0]
			w += share * VOWEL_SHAPES[k][1]
			r += share * VOWEL_SHAPES[k][2]
		raw_open[i] = o
		raw_wide[i] = w
		raw_round[i] = r
	# Raised-cosine window; the shape is averaged by loudness, so a mouth that opens after a pause already has the
	# shape of the sound to come, not of the one before the pause.
	var half := maxi(1, int(round(float(options.get("smooth", 0.08)) * rate)))
	var win := PackedFloat32Array()
	win.resize(2 * half - 1)
	var win_total := 0.0
	for k in win.size():
		win[k] = 0.5 + 0.5 * cos(PI * float(k - half + 1) / float(half))
		win_total += win[k]
	_open.resize(n)
	_wide.resize(n)
	_round.resize(n)
	for i in n:
		var o := 0.0
		var l := 0.0
		var w := 0.0
		var r := 0.0
		for k in win.size():
			var j := i + k - half + 1
			if j < 0 or j >= n:
				continue
			var q := win[k] * loud[j]
			o += q * raw_open[j]
			l += q
			w += q * raw_wide[j]
			r += q * raw_round[j]
		_open[i] = o / win_total
		_wide[i] = w / l if l > 1e-6 else (_wide[i - 1] if i > 0 else 0.0)
		_round[i] = r / l if l > 1e-6 else (_round[i - 1] if i > 0 else 0.0)
	# Marks are as short as 30 ms: averaged in the window above they would only dent the opening. So they act on the
	# result: shut all through the mark, with one flank of the same window on either side.
	if close is Array and not (close as Array).is_empty():
		var shut := PackedFloat32Array()
		shut.resize(n)
		for m in n:
			if float(close[m]) == 0.0:
				continue
			for i in range(maxi(0, m - half + 1), mini(n, m + half)):
				shut[i] = maxf(shut[i], win[i - m + half - 1])
		for i in n:
			_open[i] *= 1.0 - shut[i]
