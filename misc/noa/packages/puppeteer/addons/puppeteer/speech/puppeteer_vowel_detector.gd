class_name PuppeteerVowelDetector
extends RefCounted
## Finds the vowel (a, i, u, e, o) in a short piece of a voice, from the shape of its spectrum. No model and no training:
## it is plain signal processing, so it runs on any machine and gives the same answer every time.
##
## [codeblock]
## var detector := PuppeteerVowelDetector.new()
## var result := detector.analyze(samples, 44100.0)     # samples: mono, -1..1, about 64 ms of the sound
## print(result["vowel"], " ", result["confidence"], " ", result["level"])   # "a" 0.85 0.4  ("" = no vowel found)
##
## # a whole sound at once, as a vowel file for PuppeteerLipTrack
## var timeline := PuppeteerVowelDetector.analyze_pcm(pcm, 44100.0)
## [/codeblock]
##
## Our own design from textbook phonetics. A vowel is told by its first two formants (the resonances of the mouth, F1 mostly
## the opening and F2 mostly the position of the tongue). The frame is reduced to 8 kHz, a voiced sound is told from noise and from
## a single tone by the periodicity of its waveform, a linear prediction model (order 10, Levinson-Durbin) gives a smooth spectral
## envelope, the first two peaks of it are F1 and F2, and the vowel is the nearest of a few prototype vowels, measured on the Bark
## scale. A frame that is not a voiced sound (noise, a click, a hiss, a tone, silence) gives no vowel.
##
## It is made for speech and is approximate: it separates the five vowels of the mouth shapes reasonably, it does not
## recognize words, and a sung, whispered or very noisy voice gives gaps. Where a frame gives no vowel the track keeps the
## last one for a short time.

const JAPANESE := "japanese"
const EUROPEAN := "european"
## Samples of the frame at 8 kHz (64 ms).
const WINDOW := 512
## Order of the linear prediction.
const ORDER := 10
const VOWELS := "aiueo"
const DEFAULT_FPS := 50.0
## A vowel is kept this many seconds after the last frame that found it, so a short dropout does not close the mouth.
const HOLD := 0.06
## The hold of the detector before 0.28.6. Pass it as the [code]hold[/code] option (or set [member PuppeteerSpeaker.vowel_hold]) to get
## the older, steadier mouth back.
const LEGACY_HOLD := 0.12

## Prototype formants F1, F2 in Hz of the five vowels: a few variants of each (voices differ), round numbers from the usual textbook
## averages and from vowels of Japanese. The nearest variant counts for its vowel.
const _PROTOTYPES := {
	"a": [[740.0, 1300.0], [730.0, 1090.0]],
	"i": [[290.0, 2250.0]],
	"u": [[330.0, 1300.0], [330.0, 950.0]],
	"e": [[500.0, 1900.0], [530.0, 1840.0]],
	"o": [[510.0, 900.0], [570.0, 840.0]],
}
## A variant of "e" for the open "e" of German, English or French ("bed", "Bett"): only with the european profile.
const _OPEN_E := [650.0, 1850.0]
## A voiced sound must have at least this periodicity (1 = a perfectly repeating wave).
const _MIN_PERIODICITY := 0.55
## The second formant must stay within this many dB of the first in the model's envelope, or the frame is a tone or a hum.
const _MAX_DROP_DB := 35.0
## A frame whose best match is further than this from every prototype (Bark, F2 counted 0.7) gives no vowel.
const _MAX_DISTANCE := 2.6
const _RATE := 8000.0
const _PITCH_RATE := 2000.0
const _GRID_FIRST := 150.0
const _GRID_STEP := 25.0
const _GRID_COUNT := 148 # up to 3825 Hz

var profile := JAPANESE
var gain := 1.0
## True = keep the numbers of the last frame in [member last_features] (for tuning and for tests).
var collect_features := false
## Periodicity, formants and distances of the last frame, when [member collect_features] is set.
var last_features := {}

var _x := PackedFloat64Array() # the frame at 8 kHz
var _y := PackedFloat64Array() # pre-emphasised and windowed
var _hann := PackedFloat64Array()
var _kernel := PackedFloat64Array()
var _kernel_start := PackedInt32Array()
var _kernel_half := 1
var _kernel_rate := 0.0
var _pitch := PackedFloat64Array()
var _lpc := PackedFloat64Array()
var _envelope := PackedFloat64Array()
var _cos_table := PackedFloat64Array() # cos(w k) for every grid frequency and order
var _sin_table := PackedFloat64Array()


func _init(p_gain := 1.0, p_profile := JAPANESE) -> void:
	gain = p_gain
	profile = p_profile
	_x.resize(WINDOW)
	_y.resize(WINDOW)
	_hann.resize(WINDOW)
	for i in WINDOW:
		_hann[i] = 0.5 - 0.5 * cos(TAU * float(i) / float(WINDOW - 1))
	_pitch.resize(WINDOW / 4)
	_lpc.resize(ORDER + 1)
	_envelope.resize(_GRID_COUNT)
	_cos_table.resize(_GRID_COUNT * (ORDER + 1))
	_sin_table.resize(_GRID_COUNT * (ORDER + 1))
	for g in _GRID_COUNT:
		var w := TAU * (_GRID_FIRST + _GRID_STEP * float(g)) / _RATE
		for k in ORDER + 1:
			_cos_table[g * (ORDER + 1) + k] = cos(w * float(k))
			_sin_table[g * (ORDER + 1) + k] = sin(w * float(k))


## Nothing is kept between frames; this is here so that code written for a detector with a memory keeps working.
func reset() -> void:
	last_features = {}


## How loud a piece of sound is for the detector: (rms x gain - 0.008) x 5, from 0 to 1; below the noise floor of 0.008 it is 0.
static func audio_level(samples: PackedFloat32Array, p_gain := 1.0) -> float:
	if samples.is_empty():
		return 0.0
	var sum := 0.0
	for v in samples:
		sum += v * v
	var rms := sqrt(sum / float(samples.size())) * p_gain
	return clampf((rms - 0.008) * 5.0, 0.0, 1.0) if rms > 0.008 else 0.0


## How many samples a frame needs at [param sample_rate]: 64 ms.
static func window_size(sample_rate: float) -> int:
	if not (sample_rate > 0.0) or not is_finite(sample_rate):
		return WINDOW
	return maxi(WINDOW, int(ceil(sample_rate * float(WINDOW) / _RATE)))


## The vowel of one frame: [code]{"vowel": "a".."o" or "", "confidence": 0..1, "level": 0..1}[/code]. [param samples] should be
## [method window_size] long (the last ones count if there are more); a shorter piece or a rate under 8 kHz gives no vowel.
func analyze(samples: PackedFloat32Array, sample_rate: float) -> Dictionary:
	var need := window_size(sample_rate)
	if not (sample_rate >= _RATE) or not is_finite(sample_rate) or samples.size() < need:
		return _none(0.0)
	return _analyze_frame(samples, samples.size() - need, sample_rate)


## A whole sound as a vowel file (version 1, see [PuppeteerLipTrack]): [code]{version, rate, vowels, w, vol}[/code].
## [param options]: [code]fps[/code] (frames per second, default 50), [code]gain[/code], [code]profile[/code]
## ([constant JAPANESE] or [constant EUROPEAN]), [code]hold[/code] (seconds a vowel is kept over a gap, 0..1, default [constant HOLD]),
## [code]progress[/code] (a Callable that gets 0..1; return true from it to stop,
## the result is then empty). [code]w[/code] has one entry per frame: the weights of a, i, u, e, o (0 everywhere where no vowel
## is sounding).
static func analyze_pcm(pcm: PackedFloat32Array, mix_rate: float, options := {}) -> Dictionary:
	if pcm.is_empty() or not (mix_rate >= _RATE) or not is_finite(mix_rate):
		return {}
	var fps := clampf(float(options.get("fps", DEFAULT_FPS)), 5.0, 200.0)
	var detector := PuppeteerVowelDetector.new(float(options.get("gain", 1.0)), String(options.get("profile", JAPANESE)))
	var hold := 0.06
	var hold_option: Variant = options.get("hold", HOLD)
	if (hold_option is float or hold_option is int) and is_finite(float(hold_option)):
		hold = clampf(float(hold_option), 0.0, 1.0)
	var progress: Variant = options.get("progress")
	var frames := int(ceil(float(pcm.size()) / mix_rate * fps - 1.0e-9))
	var need := window_size(mix_rate)
	var padded := PackedFloat32Array()
	padded.resize(pcm.size() + need) # silence on both sides, so that the first and last frames have a whole window
	for i in pcm.size():
		padded[need / 2 + i] = pcm[i]
	var weights: Array = []
	weights.resize(frames)
	var loud := PuppeteerLipTrack.loudness(pcm, mix_rate)
	var vol: Array = []
	vol.resize(frames)
	var held := -1
	var held_until := -1.0
	var held_weight := 0.0
	for i in frames:
		if progress is Callable and i % 16 == 0 and bool((progress as Callable).call(float(i) / float(frames))):
			return {}
		var centre := (float(i) + 0.5) / fps
		var start := int(round(centre * mix_rate))
		var result := detector._analyze_frame(padded, clampi(start, 0, padded.size() - need), mix_rate)
		var row := [0.0, 0.0, 0.0, 0.0, 0.0]
		var k := VOWELS.find(String(result["vowel"])) if result["vowel"] != "" else -1
		if k >= 0:
			held = k
			held_until = centre + hold
			held_weight = clampf(0.4 + 0.6 * float(result["confidence"]), 0.0, 1.0)
			row[k] = held_weight
		elif held >= 0 and centre <= held_until:
			row[held] = held_weight
		weights[i] = row
		vol[i] = loud[mini(loud.size() - 1, int(centre * LOUDNESS))] if not loud.is_empty() else 0.0
	return {"version": 1, "rate": int(fps) if is_equal_approx(fps, round(fps)) else fps, "vowels": VOWELS, "w": weights, "vol": vol}


const LOUDNESS := PuppeteerLipTrack.LOUDNESS_RATE


func _none(level: float) -> Dictionary:
	return {"vowel": "", "confidence": 0.0, "level": level}


## One frame: [param count] = window_size samples of [param source] from [param first].
func _analyze_frame(source: PackedFloat32Array, first: int, rate: float) -> Dictionary:
	var need := window_size(rate)
	var sum := 0.0
	for i in range(first, first + need):
		sum += source[i] * source[i]
	var rms := sqrt(sum / float(need)) * gain
	var level := clampf((rms - 0.008) * 5.0, 0.0, 1.0) if rms > 0.008 else 0.0
	if level <= 0.0:
		return _none(0.0)
	_reduce(source, first, need, rate)
	var periodicity := _periodicity()
	if collect_features:
		last_features = {"periodicity": periodicity}
	if periodicity < _MIN_PERIODICITY:
		return _none(level)
	if not _model():
		return _none(level)
	var formants := _formants()
	if formants.size() < 2:
		return _none(level)
	return _classify(float(formants[0]), float(formants[1]), periodicity, level)


## Puts the frame at 8 kHz into [member _x]: a windowed-sinc low-pass at 3.6 kHz, read at every 1/8000 s. The weights depend only on
## the sample rate and are made once per rate.
func _reduce(source: PackedFloat32Array, first: int, count: int, rate: float) -> void:
	if rate != _kernel_rate:
		_make_kernel(rate)
	var last := first + count - 1
	var taps := _kernel_half * 2 + 1
	var mean := 0.0
	for k in WINDOW:
		var centre := _kernel_start[k]
		var total := 0.0
		var base := k * taps
		for j in taps:
			total += _kernel[base + j] * source[clampi(first + centre - _kernel_half + j, first, last)]
		_x[k] = total
		mean += total
	mean /= float(WINDOW)
	for k in WINDOW:
		_x[k] -= mean


func _make_kernel(rate: float) -> void:
	_kernel_rate = rate
	var ratio := rate / _RATE
	_kernel_half = maxi(1, int(ceil(3.0 * ratio)))
	var taps := _kernel_half * 2 + 1
	_kernel.resize(WINDOW * taps)
	_kernel_start.resize(WINDOW)
	var cutoff := 3600.0 / rate # cycles per input sample
	for k in WINDOW:
		var position := float(k) * ratio
		var centre := int(round(position))
		_kernel_start[k] = centre
		var sum := 0.0
		for j in taps:
			var t := float(centre - _kernel_half + j) - position
			var arg := TAU * cutoff * t
			var sinc := 1.0 if absf(arg) < 1.0e-9 else sin(arg) / arg
			var window := 0.5 + 0.5 * cos(PI * t / (float(_kernel_half) + 1.0))
			var weight := sinc * window
			_kernel[k * taps + j] = weight
			sum += weight
		for j in taps:
			_kernel[k * taps + j] /= sum


## How well the wave repeats at the pitch of a voice (60 to 450 Hz): the best normalised autocorrelation, looked at on a
## 2 kHz version of the frame, where the first harmonics of a voice are.
func _periodicity() -> float:
	var n := WINDOW / 4
	var mean := 0.0
	for i in n:
		var total := _x[i * 4] + _x[i * 4 + 1] + _x[i * 4 + 2] + _x[i * 4 + 3]
		_pitch[i] = total
		mean += total
	mean /= float(n)
	for i in n:
		_pitch[i] -= mean
	var best := 0.0
	var low := int(_PITCH_RATE / 450.0)
	var high := int(_PITCH_RATE / 60.0)
	for lag in range(low, high + 1):
		var cross := 0.0
		var a := 0.0
		var b := 0.0
		for i in n - lag:
			var u := _pitch[i]
			var v := _pitch[i + lag]
			cross += u * v
			a += u * u
			b += v * v
		if a > 1.0e-12 and b > 1.0e-12:
			best = maxf(best, cross / sqrt(a * b))
	return best


## Linear prediction of the frame: fills [member _lpc] (a[0] = 1). false if the frame holds nothing.
func _model() -> bool:
	_y[0] = _x[0]
	for k in range(1, WINDOW):
		_y[k] = _x[k] - 0.95 * _x[k - 1]
	for k in WINDOW:
		_y[k] *= _hann[k]
	var r := PackedFloat64Array()
	r.resize(ORDER + 1)
	for lag in ORDER + 1:
		var total := 0.0
		for k in range(lag, WINDOW):
			total += _y[k] * _y[k - lag]
		r[lag] = total
	if r[0] < 1.0e-9:
		return false
	r[0] *= 1.0001 # a little white noise keeps the recursion stable
	var error := r[0]
	_lpc.fill(0.0)
	_lpc[0] = 1.0
	var previous := PackedFloat64Array()
	previous.resize(ORDER + 1)
	for m in range(1, ORDER + 1):
		var acc := r[m]
		for k in range(1, m):
			acc += _lpc[k] * r[m - k]
		var reflection := -acc / error
		for k in range(1, m):
			previous[k] = _lpc[k]
		for k in range(1, m):
			_lpc[k] = previous[k] + reflection * previous[m - k]
		_lpc[m] = reflection
		error *= 1.0 - reflection * reflection
		if error <= 0.0:
			return false
	return true


## The first two peaks of the envelope of the model, in Hz: [F1, F2]; shorter if they are not there.
func _formants() -> Array:
	for g in _GRID_COUNT:
		var re := 0.0
		var im := 0.0
		var base := g * (ORDER + 1)
		for k in ORDER + 1:
			re += _lpc[k] * _cos_table[base + k]
			im -= _lpc[k] * _sin_table[base + k]
		_envelope[g] = -10.0 * log(maxf(re * re + im * im, 1.0e-30)) / log(10.0) # dB of 1 / |A|^2
	var peaks := []
	for g in range(1, _GRID_COUNT - 1):
		if _envelope[g] > _envelope[g - 1] and _envelope[g] >= _envelope[g + 1]:
			# a parabola through the three points places the peak between the grid values
			var left := _envelope[g - 1]
			var right := _envelope[g + 1]
			var bend := left - 2.0 * _envelope[g] + right
			var shift := 0.5 * (left - right) / bend if bend < -1.0e-9 else 0.0
			peaks.append([_GRID_FIRST + _GRID_STEP * (float(g) + clampf(shift, -1.0, 1.0)), _envelope[g]])
	var first := -1
	for i in peaks.size():
		var f: float = (peaks[i] as Array)[0]
		if f >= 180.0 and f <= 1100.0:
			first = i
			break
	if first < 0:
		return []
	var f1: float = (peaks[first] as Array)[0]
	var level1: float = (peaks[first] as Array)[1]
	for i in range(first + 1, peaks.size()):
		var f2: float = (peaks[i] as Array)[0]
		if f2 > f1 + 200.0 and f2 <= 3300.0:
			if level1 - float((peaks[i] as Array)[1]) > _MAX_DROP_DB:
				return []
			return [f1, f2]
	return []


## Distance in Bark between a measured pair of formants (already in Bark) and a prototype (in Hz); the second formant counts less.
static func _distance(b1: float, b2: float, prototype: Array) -> float:
	var d1 := b1 - _bark(float(prototype[0]))
	var d2 := 0.7 * (b2 - _bark(float(prototype[1])))
	return sqrt(d1 * d1 + d2 * d2)


static func _bark(hz: float) -> float:
	return 26.81 * hz / (1960.0 + hz) - 0.53


func _classify(f1: float, f2: float, periodicity: float, level: float) -> Dictionary:
	var b1 := _bark(f1)
	var b2 := _bark(f2)
	var best := ""
	var best_d := INF
	var second_d := INF
	for letter: String in _PROTOTYPES:
		var nearest := INF
		for p: Array in _PROTOTYPES[letter]:
			nearest = minf(nearest, _distance(b1, b2, p))
		if letter == "e" and profile == EUROPEAN:
			nearest = minf(nearest, _distance(b1, b2, _OPEN_E))
		if nearest < best_d:
			second_d = best_d
			best_d = nearest
			best = letter
		elif nearest < second_d:
			second_d = nearest
	if collect_features:
		last_features["f1"] = f1
		last_features["f2"] = f2
		last_features["distance"] = best_d
	if best_d > _MAX_DISTANCE:
		return _none(level)
	var margin := 1.0 if second_d == INF else clampf((second_d - best_d) / maxf(second_d, 1.0e-6), 0.0, 1.0)
	var closeness := clampf(1.0 - best_d / _MAX_DISTANCE, 0.0, 1.0)
	return {"vowel": best, "confidence": clampf(0.5 * margin + 0.5 * closeness, 0.0, 1.0) * clampf(periodicity, 0.0, 1.0), "level": level}
