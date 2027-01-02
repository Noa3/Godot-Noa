class_name PuppeteerLipTrack
extends RefCounted
## The mouth of a figure over time, made from a sound, for a figure that speaks. The whole track is known in advance, so every
## value is computed once with windows centred on each moment: smoothing adds no delay, and the mouth can run a little ahead of
## the sound (an early mouth goes unnoticed, a late one does not).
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
## How the mouth is made (our own design): the file is put on a grid of 100 values per second; the loudness of a file is first
## freed from the slow fade-out that the analysis puts after every sound; each frame gets the mouth of its vowels (the weights
## sharpened, so that the strongest vowel wins), and the mouths of neighbouring frames are averaged with a raised-cosine window,
## each counted by how loud its frame is, so that a quiet frame does not pull a loud vowel towards a half-open mouth; the opening
## follows the smoothed loudness; closing marks shut the mouth last, with a short ramp on both sides.
##
## Formats that other avatar players read are the same plain list of numbers; this file's method is not taken from any of them.

## Mouth of each vowel at full loudness: [open, wide, round]. wide: -1 pursed ... 1 stretched.
const VOWEL_SHAPES := [
	[0.92, 0.05, 0.0], # a
	[0.28, 0.92, 0.0], # i
	[0.34, -0.92, 0.92], # u
	[0.52, 0.55, 0.0], # e
	[0.76, -0.68, 0.92], # o
]
## Time constant in seconds of the fade-out that the loudness of a vowel file has after a sound; it is undone when a file is read.
const RELEASE := 0.08
## The weights of the vowels are raised to this power before they are mixed: spoken vowels come out mixed, a plain mean gives a
## slack mouth.
const CONTRAST := 2.5
## Loudness below this is silence.
const SILENCE := 0.03
## Frames per second of the loudness measured from a sound.
const LOUDNESS_RATE := 100.0

## The mouth of a sound without vowel weights (also the mouth when the vowels are off).
const _PLAIN_SHAPE := [0.92, 0.0, 0.0]
## Where a frame that is loud but has no vowel opens the mouth.
const _NOISE_SHAPE := [0.42, 0.0, 0.0]
## Loudness at which the mouth is fully open.
const _FULL_LOUD := 0.4
## A closing mark shuts the mouth over this many seconds on each side.
const _CLOSE_RAMP := 0.05
## Limits on what is read: a vowel file is at most this many frames and this fast, a JSON file this large.
const _MAX_FRAMES := 2000000
const _MAX_RATE := 1000.0
const _MAX_FILE_BYTES := 64 * 1024 * 1024
const _MAX_SECONDS := 7200.0

## Length of the track in seconds.
var duration := 0.0
## True if the mouth has vowel shapes, false if it follows the loudness only.
var has_vowels := false
## Problems that did not stop the track from being made (a file much longer or shorter than the sound, ...).
var warnings := PackedStringArray()

var _lead := 0.02
# the finished mouth on a grid of LOUDNESS_RATE values per second; value j belongs to the time (j + 0.5) / LOUDNESS_RATE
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
	if file.get_length() > _MAX_FILE_BYTES:
		errors.append("%s: larger than %d bytes" % [path, _MAX_FILE_BYTES])
		return null
	return from_json(file.get_as_text(), errors, options)


static func from_json(text: String, errors: Array = [], options := {}) -> PuppeteerLipTrack:
	var parsed: Variant = JSON.parse_string(text)
	if parsed is Dictionary:
		return from_timeline(parsed, errors, options)
	errors.append("vowels.json: not an object")
	return null


## [param timeline] is the dictionary of a vowel file.
static func from_timeline(timeline: Dictionary, errors: Array = [], options := {}) -> PuppeteerLipTrack:
	var problem := validate_timeline(timeline)
	if problem != "":
		errors.append("vowels.json: " + problem)
		return null
	var track := PuppeteerLipTrack.new()
	track._build(timeline, bool(options.get("vowels", true)), float(options.get("smooth", 0.08)), float(options.get("lead", 0.02)))
	return track


## "" if the dictionary is a usable vowel file (version 1), else what is wrong with it.
static func validate_timeline(o: Dictionary) -> String:
	var version: Variant = o.get("version")
	if not _is_number(version) or float(version) != 1.0:
		return "unsupported version %s" % str(version)
	var rate: Variant = o.get("rate")
	if not _is_number(rate) or float(rate) <= 0.0 or float(rate) > _MAX_RATE:
		return "rate must be a number above 0 and up to %d" % int(_MAX_RATE)
	if not (o.get("vowels") is String and o["vowels"] == "aiueo"):
		return "vowels must be \"aiueo\""
	var vol: Variant = o.get("vol")
	if not vol is Array or (vol as Array).is_empty() or not _all_numbers(vol):
		return "vol must be a list of numbers"
	var frames := (vol as Array).size()
	if frames > _MAX_FRAMES or float(frames) / float(rate) > _MAX_SECONDS:
		return "vol is too long (%d frames)" % frames
	var w: Variant = o.get("w")
	if not w is Array or (w as Array).size() != frames:
		return "w must hold 5 weights for every vol"
	for frame: Variant in w:
		if not frame is Array or (frame as Array).size() != 5 or not _all_numbers(frame):
			return "w must hold 5 weights for every vol"
	if o.has("close"):
		var marks: Variant = o["close"]
		if not marks is Array or (marks as Array).size() != frames:
			return "close must hold 0 or 1 for every vol"
		for mark: Variant in marks:
			if not _is_number(mark) or (float(mark) != 0.0 and float(mark) != 1.0):
				return "close must hold 0 or 1 for every vol"
	return ""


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
## [method PuppeteerVowelDetector.analyze_pcm] ([code]fps[/code], [code]gain[/code], [code]profile[/code], [code]hold[/code], [code]progress[/code]). null if the analysis was stopped.
static func from_pcm_vowels(pcm: PackedFloat32Array, mix_rate: float, options := {}) -> PuppeteerLipTrack:
	if pcm.is_empty() or not mix_rate > 0.0:
		return null
	var timeline := PuppeteerVowelDetector.analyze_pcm(pcm, mix_rate, options)
	if timeline.is_empty():
		return null
	var track := from_timeline(timeline, [], options)
	if track != null:
		track.warnings.append("the vowels are estimated from the sound and will not be as exact as those of an analysis")
	return track


## A track from the loudness of a sound ([param pcm] is mono, from -1 to 1).
static func from_pcm(pcm: PackedFloat32Array, mix_rate: float, options := {}) -> PuppeteerLipTrack:
	var vol := loudness(pcm, mix_rate)
	if vol.is_empty():
		return null
	var timeline := {"version": 1, "rate": LOUDNESS_RATE, "vowels": "aiueo", "vol": Array(vol), "w": []}
	var weights: Array = timeline["w"]
	weights.resize(vol.size())
	weights.fill([0.0, 0.0, 0.0, 0.0, 0.0])
	var track := PuppeteerLipTrack.new()
	track._build(timeline, false, float(options.get("smooth", 0.08)), float(options.get("lead", 0.02)))
	return track


## The best track that can be made from what there is. [param timeline] is a vowel file (a Dictionary) or [code]null[/code];
## [param stream] the sound or [code]null[/code]. A file without [code]vol[/code] gets the loudness of the sound. A file that cannot
## be used (or none) falls back to the loudness of the sound, with a warning; a file much longer or shorter than the sound warns.
## Returns null if there is neither a usable file nor a sound that can be read.
static func from_timeline_and_stream(timeline: Variant, stream: AudioStream, options := {}) -> PuppeteerLipTrack:
	var pcm := PackedFloat32Array()
	var sound_seconds := -1.0
	if stream != null:
		pcm = decode_wav(stream, [])
		if not pcm.is_empty():
			sound_seconds = float(pcm.size()) / float((stream as AudioStreamWAV).mix_rate)
	var reason := "no vowel file: the mouth follows the loudness only"
	if timeline is Dictionary:
		var file: Dictionary = (timeline as Dictionary).duplicate()
		if not file.has("vol") and sound_seconds > 0.0 and file.get("w") is Array and _is_number(file.get("rate")) and float(file["rate"]) > 0.0:
			file["vol"] = Array(_loudness_at(pcm, float((stream as AudioStreamWAV).mix_rate), float(file["rate"]), (file["w"] as Array).size()))
		var problem := validate_timeline(file)
		if problem == "":
			var track := from_timeline(file, [], options)
			if sound_seconds > 0.0:
				var span := track.duration
				if span > maxf(sound_seconds * 1.25, sound_seconds + 0.5):
					track.warnings.append("the vowel file (%.1f s) is longer than the sound (%.1f s)" % [span, sound_seconds])
				elif span < minf(sound_seconds * 0.8, sound_seconds - 0.5):
					track.warnings.append("the vowel file (%.1f s) is shorter than the sound (%.1f s)" % [span, sound_seconds])
			return track
		reason = "the vowel file cannot be used (%s): the mouth follows the loudness only" % problem
	elif timeline != null:
		reason = "the vowel file is not a vowel file: the mouth follows the loudness only"
	if pcm.is_empty():
		return null
	var fallback := from_pcm(pcm, float((stream as AudioStreamWAV).mix_rate), options)
	if fallback != null:
		fallback.warnings.append(reason)
	return fallback


## How loud a sound is, 100 values per second, from 0 (silence) to 1 (as loud as the loud parts of this sound). The level is
## measured as the power in a window of 20 ms (a triangular window over three blocks of 10 ms), made perceptual with a root,
## divided by what 95 % of the frames that are not silent stay below, and has the fade-out of [constant RELEASE] after a
## sound. [param pcm] is mono, from -1 to 1.
static func loudness(pcm: PackedFloat32Array, mix_rate: float) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	if pcm.is_empty() or not mix_rate > 0.0 or not is_finite(mix_rate):
		return out
	var frames := int(ceil(float(pcm.size()) * LOUDNESS_RATE / mix_rate - 1.0e-9))
	var hop := mix_rate / LOUDNESS_RATE
	# the energy of each block of 10 ms, in one pass over the samples
	var energy := PackedFloat64Array()
	energy.resize(frames + 2)
	var sample_count := pcm.size()
	var stride := maxi(1, int(hop / 120.0)) # at least about 120 samples per block of 10 ms are looked at
	for block in frames:
		var from := int(float(block) * hop)
		var to := mini(int(float(block + 1) * hop), sample_count)
		var sum := 0.0
		for i in range(from, to, stride):
			var v := pcm[i]
			sum += v * v
		if not is_finite(sum):
			sum = 0.0 # a block with a NAN or INF in it counts as silent
		energy[block + 1] = sum / maxf(1.0, ceil(float(to - from) / float(stride)))
	var level := PackedFloat32Array()
	level.resize(frames)
	var live := PackedFloat32Array()
	for k in frames:
		var rms := sqrt(0.25 * energy[k] + 0.5 * energy[k + 1] + 0.25 * energy[k + 2])
		level[k] = rms
		if rms > 1.0e-4:
			live.append(rms)
	out.resize(frames)
	if live.is_empty():
		return out # all silent: zeros
	live.sort()
	var reference := live[mini(live.size() - 1, int(float(live.size()) * 0.95))]
	var fade := exp(-1.0 / (RELEASE * LOUDNESS_RATE))
	var env := 0.0
	for k in frames:
		var x := clampf(pow(level[k] / reference, 0.7), 0.0, 1.0) if level[k] > 1.0e-4 else 0.0
		env = maxf(x, env * fade)
		out[k] = env
	return out


## The samples of an [AudioStreamWAV] as one channel from -1 to 1 (channels averaged). Empty with the reason in [param errors] if
## the stream is not a WAV, is compressed or holds no samples.
static func decode_wav(stream: AudioStream, errors: Array = []) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	if not stream is AudioStreamWAV:
		errors.append("the sound is not an AudioStreamWAV")
		return out
	var wav := stream as AudioStreamWAV
	var bytes_per_sample := 0
	match wav.format:
		AudioStreamWAV.FORMAT_8_BITS:
			bytes_per_sample = 1
		AudioStreamWAV.FORMAT_16_BITS:
			bytes_per_sample = 2
		_:
			errors.append("the WAV is compressed: use 8 or 16 bit samples")
			return out
	var channels := 2 if wav.stereo else 1
	var data := wav.data
	@warning_ignore("integer_division")
	var frames := data.size() / (bytes_per_sample * channels)
	if frames == 0:
		errors.append("the WAV holds no samples")
		return out
	out.resize(frames)
	var position := 0
	for f in frames:
		var sum := 0.0
		for c in channels:
			if bytes_per_sample == 2:
				sum += float(data.decode_s16(position)) / 32768.0
			else:
				var b := int(data[position])
				sum += float(b - 256 if b > 127 else b) / 128.0
			position += bytes_per_sample
		out[f] = sum / float(channels)
	return out


func get_duration() -> float:
	return duration


## The mouth at [param t] seconds of the sound: Vector3(open 0..1, wide -1..1, round 0..1). Outside the sound the mouth is shut.
func sample(t: float) -> Vector3:
	if not (t >= 0.0 and t <= duration) or _open.is_empty():
		return Vector3.ZERO
	var position := clampf((t + _lead) * LOUDNESS_RATE - 0.5, 0.0, float(_open.size() - 1))
	var i := int(position)
	var j := mini(i + 1, _open.size() - 1)
	var f := position - float(i)
	return Vector3(
			lerpf(_open[i], _open[j], f),
			lerpf(_wide[i], _wide[j], f),
			lerpf(_round[i], _round[j], f))


# ---------------------------------------------------------------------------------------------------------------


static func _is_number(v: Variant) -> bool:
	return (v is float or v is int) and is_finite(float(v))


static func _all_numbers(list: Variant) -> bool:
	for v: Variant in list:
		if not _is_number(v):
			return false
	return true


## The loudness of a sound as [param frames] values at [param rate] per second (for a vowel file that has weights only).
static func _loudness_at(pcm: PackedFloat32Array, mix_rate: float, rate: float, frames: int) -> PackedFloat32Array:
	var base := loudness(pcm, mix_rate)
	var out := PackedFloat32Array()
	out.resize(maxi(frames, 0))
	if base.is_empty():
		return out
	for i in out.size():
		var at := clampi(int((float(i) + 0.5) / rate * LOUDNESS_RATE), 0, base.size() - 1)
		out[i] = base[at]
	return out


## Fills the grid from a valid vowel file.
func _build(file: Dictionary, vowels: bool, smooth: float, lead: float) -> void:
	has_vowels = vowels
	_lead = clampf(lead, -1.0, 1.0) if is_finite(lead) else 0.02
	var rate := float(file["rate"])
	var vol_list: Array = file["vol"]
	var frames := vol_list.size()
	duration = float(frames) / rate
	var cells := maxi(1, int(ceil(duration * LOUDNESS_RATE - 1.0e-9)))

	# 1. the loudness of the file without its fade-out (a sound that falls faster than the fade is a sound that stopped)
	var vol := PackedFloat32Array()
	vol.resize(frames)
	var fade := exp(-1.0 / (RELEASE * rate))
	var before := 0.0
	for i in frames:
		var v := clampf(float(vol_list[i]), 0.0, 1.0)
		vol[i] = v if v > before * fade * 1.001 + 1.0e-6 or v >= before else 0.0
		before = v

	# 2. the mouth and the opening each frame asks for (the vowel weights sharpened, then mixed)
	var weights: Array = file["w"]
	var frame_gain := PackedFloat32Array()
	var frame_open := PackedFloat32Array()
	var frame_wide := PackedFloat32Array()
	var frame_round := PackedFloat32Array()
	frame_gain.resize(frames)
	frame_open.resize(frames)
	frame_wide.resize(frames)
	frame_round.resize(frames)
	var shape_open := PackedFloat32Array()
	var shape_wide := PackedFloat32Array()
	var shape_round := PackedFloat32Array()
	for k in 5:
		shape_open.append((VOWEL_SHAPES[k] as Array)[0])
		shape_wide.append((VOWEL_SHAPES[k] as Array)[1])
		shape_round.append((VOWEL_SHAPES[k] as Array)[2])
	var mixed := PackedFloat32Array([0.0, 0.0, 0.0, 0.0, 0.0])
	for i in frames:
		frame_gain[i] = smoothstep(SILENCE, _FULL_LOUD, vol[i])
		var o: float = _PLAIN_SHAPE[0]
		var w: float = _PLAIN_SHAPE[1]
		var r: float = _PLAIN_SHAPE[2]
		if vowels:
			var row: Array = weights[i]
			var total := 0.0
			for k in 5:
				var wk := maxf(0.0, float(row[k]))
				mixed[k] = pow(wk, CONTRAST) if wk > 0.0 else 0.0
				total += mixed[k]
			if total > 1.0e-9:
				o = 0.0
				w = 0.0
				r = 0.0
				for k in 5:
					var share := mixed[k] / total
					o += share * shape_open[k]
					w += share * shape_wide[k]
					r += share * shape_round[k]
			else:
				o = _NOISE_SHAPE[0]
				w = _NOISE_SHAPE[1]
				r = _NOISE_SHAPE[2]
		frame_open[i] = o
		frame_wide[i] = w
		frame_round[i] = r

	# 3. on the grid: average the mouths of the neighbours with a raised-cosine window, each counted by its loudness, and the
	# opening as the average loudness
	var gain := PackedFloat32Array()
	var open := PackedFloat32Array()
	var wide := PackedFloat32Array()
	var round_ := PackedFloat32Array()
	gain.resize(cells)
	open.resize(cells)
	wide.resize(cells)
	round_.resize(cells)
	for c in cells:
		var at := (float(c) + 0.5) / LOUDNESS_RATE * rate - 0.5
		var i0 := clampi(int(floor(at)), 0, frames - 1)
		var i1 := mini(i0 + 1, frames - 1)
		var f := clampf(at - float(i0), 0.0, 1.0)
		var g := lerpf(frame_gain[i0], frame_gain[i1], f)
		gain[c] = g
		# loudness-weighted shapes: store gain * shape so that the window can add them up
		open[c] = g * lerpf(frame_open[i0], frame_open[i1], f)
		wide[c] = g * lerpf(frame_wide[i0], frame_wide[i1], f)
		round_[c] = g * lerpf(frame_round[i0], frame_round[i1], f)
	var half := maxf(0.0, smooth) * LOUDNESS_RATE * 0.5
	var reach := int(floor(half))
	var kernel := PackedFloat32Array()
	for d in range(-reach, reach + 1):
		kernel.append(0.5 + 0.5 * cos(PI * float(d) / (half + 1.0)))
	# running totals of the loudness: a window that holds only silence is skipped, and the sum of the window comes out of them
	var running := PackedFloat32Array()
	running.resize(cells + 1)
	for c in cells:
		running[c + 1] = running[c] + gain[c]
	_open.resize(cells)
	_wide.resize(cells)
	_round.resize(cells)
	for c in cells:
		var first := maxi(c - reach, 0)
		var last := mini(c + reach, cells - 1)
		if running[last + 1] - running[first] < 1.0e-6:
			_open[c] = 0.0
			_wide[c] = 0.0
			_round[c] = 0.0
			continue
		var sum_g := 0.0
		var sum_o := 0.0
		var sum_wide := 0.0
		var sum_r := 0.0
		var sum_h := 0.0
		var base := reach - c
		for n in range(first, last + 1):
			var h := kernel[n + base]
			sum_h += h
			sum_g += h * gain[n]
			sum_o += h * open[n]
			sum_wide += h * wide[n]
			sum_r += h * round_[n]
		var scale := 1.0 / maxf(sum_h, 1.0e-9) # sum_g / sum_h is the loudness, sum_o / sum_g the mouth: their product is sum_o / sum_h
		_open[c] = scale * sum_o
		_wide[c] = scale * sum_wide
		_round[c] = scale * sum_r

	# 4. closing marks shut the mouth over their frame, with a ramp on both sides
	if file.has("close"):
		var marks: Array = file["close"]
		var ramp := _CLOSE_RAMP
		var spread := int(ceil(ramp * LOUDNESS_RATE)) + 1
		var span := 1.0 / rate
		for i in frames:
			if float(marks[i]) != 1.0:
				continue
			var from_t := float(i) / rate
			var to_t := from_t + span
			var first := maxi(0, int(floor(from_t * LOUDNESS_RATE)) - spread)
			var last := mini(cells - 1, int(ceil(to_t * LOUDNESS_RATE)) + spread)
			for c in range(first, last + 1):
				var t := (float(c) + 0.5) / LOUDNESS_RATE
				var distance := maxf(maxf(from_t - t, t - to_t), 0.0)
				var keep := smoothstep(0.0, ramp, distance)
				_open[c] *= keep
				_wide[c] *= keep
				_round[c] *= keep
