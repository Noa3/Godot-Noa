class_name PuppeteerVowelDetector
extends RefCounted
## Finds the vowel (a, i, u, e, o) in a short piece of a voice, from the shape of its spectrum. No model and no training:
## it is plain signal processing, so it runs on any machine and gives the same answer every time.
##
## [codeblock]
## var detector := PuppeteerVowelDetector.new()
## var result := detector.analyze(samples, 44100.0)     # samples: mono, -1..1, about 60 ms of the sound
## print(result["vowel"], " ", result["confidence"], " ", result["level"])   # "a" 0.85 0.4  ("" = no vowel found)
##
## # a whole sound at once, as a vowel file for PuppeteerLipTrack
## var timeline := PuppeteerVowelDetector.analyze_pcm(pcm, 44100.0)
## [/codeblock]
##
## The method is that of mesh-avatar-studio's vowel detector (MIT, Yuki Shindo; see THIRD_PARTY_NOTICES.md in this folder's
## parent): the frame is reduced to about 8 kHz, a pitch is looked for (normalized autocorrelation, 55-425 Hz), a smooth
## spectral envelope is made with linear prediction (order 10), and the peaks and the energy in a few bands, scaled to the
## speaker's pitch, are compared with the thresholds that tell the five vowels apart. A frame that is not a voiced sound (noise,
## a click, a hiss, silence) gives no vowel. The constants are those of the original; the code is written for GDScript.
##
## It is made for speech and is approximate: it separates the five vowels of the mouth shapes reasonably, it does not
## recognize words, and a sung, whispered or very noisy voice gives gaps. Where a frame gives no vowel the track keeps the
## last one for a short time.

const JAPANESE := "japanese"
const EUROPEAN := "european"
const WINDOW := 512
const ORDER := 10
const FIRST_BIN := 125
const BIN_HZ := 25
const BINS := 135
## Vowel letters in the order of a vowel file's weights.
const VOWELS := "aiueo"
## Frames per second of [method analyze_pcm] when nothing else is given.
const DEFAULT_FPS := 50.0
## A frame without a vowel keeps the last vowel for this long (seconds), as long as it is not silent.
const HOLD := 0.12

## What the thresholds are tuned for. [constant JAPANESE] is the original: its "e" is a close-mid vowel. [constant EUROPEAN] adds the
## open "e" of German, English, French and others (as in "bed", "Bett"), which the original reads as "a".
var profile := JAPANESE
var gain := 1.0
## Keeps the measurements of the last frame in [member last_features] (for tuning; costs nothing noticeable).
var collect_features := false
## The measurements the last [method analyze] decided with: first, second_low, front, shoulder, ... (only with [member collect_features]).
var last_features := {}

var _signal := PackedFloat64Array()
var _hann := PackedFloat64Array()
var _raw := PackedFloat64Array()
var _emphasized := PackedFloat64Array()
var _autocorrelation := PackedFloat64Array()
var _lpc := PackedFloat64Array()
var _real := PackedFloat64Array()
var _imaginary := PackedFloat64Array()
var _goertzel := PackedFloat64Array()
var _envelope := PackedFloat64Array()
var _power := PackedFloat64Array()
var _fir := PackedFloat64Array()
var _stride := 1
var _rate := 0.0
var _input_rate := 0.0
var _window_length := 0
var _speaker_scale := 0.0
var _periodicity := 0.0
var _clear_pitch := false


func _init(p_gain := 1.0, p_profile := JAPANESE) -> void:
	gain = p_gain
	profile = p_profile
	_signal.resize(WINDOW)
	_hann.resize(WINDOW)
	_raw.resize(WINDOW)
	_emphasized.resize(WINDOW)
	_autocorrelation.resize(ORDER + 1)
	_lpc.resize(ORDER + 1)
	_real.resize(BINS * ORDER)
	_imaginary.resize(BINS * ORDER)
	_goertzel.resize(BINS)
	_envelope.resize(BINS)
	_power.resize(BINS + 1)


## Forgets the speaker (the pitch the thresholds were scaled to). Call it between two different voices.
func reset() -> void:
	_speaker_scale = 0.0


## Loudness the way the original measures it: the RMS minus a noise gate of 0.008, times [param gain] and 5, clamped to 0..1.
static func audio_level(samples: PackedFloat32Array, p_gain := 1.0) -> float:
	if samples.is_empty():
		return 0.0
	var sum := 0.0
	for v in samples:
		sum += v * v
	var level := (sqrt(sum / float(samples.size())) - 0.008) * clampf(p_gain, 0.0, 10.0) * 5.0
	return clampf(level, 0.0, 1.0) if is_finite(level) else 0.0


## How many samples [method analyze] looks at for a sound of [param sample_rate]: the last that many of the buffer are used
## (a longer buffer is fine, a shorter one gives less or no result).
static func window_size(sample_rate: float) -> int:
	var stride := _stride_for(sample_rate)
	return WINDOW * stride + 12 * stride + 1


static func _stride_for(sample_rate: float) -> int:
	return maxi(1, mini(int(round(sample_rate / 8000.0)), int(floor(sample_rate / 7200.0))))


## Looks at the end of [param samples] (mono floats, -1..1). Returns [code]{level, vowel, confidence}[/code]: [code]level[/code]
## 0..1, [code]vowel[/code] one of "a", "i", "u", "e", "o" or "" if the frame has no voiced vowel, [code]confidence[/code] 0..1.
func analyze(samples: PackedFloat32Array, sample_rate: float) -> Dictionary:
	var level := audio_level(samples, gain)
	if not (level > 0.025) or not is_finite(sample_rate) or sample_rate < 8000.0:
		return _none(level)
	if _input_rate != sample_rate:
		_prepare(sample_rate)
	var length := _decimate(samples)
	if length == 0:
		return _none(level)
	var pitch := _voiced_pitch(length)
	if pitch <= 0.0 or not _estimate_envelope(length) or not _has_voiced_harmonics(pitch, length):
		return _none(level)
	var scale := clampf(1.0 + (pitch - 145.0) * 0.00085, 0.93, 1.12)
	_speaker_scale = _speaker_scale + 0.06 * (scale - _speaker_scale) if _speaker_scale != 0.0 else scale
	_measure_bands(length)
	return _classify(level)


## Analyses a whole sound and returns a vowel file (version 1, see [PuppeteerLipTrack]): [code]{version, rate, vowels, w, vol}[/code].
## [param options]: [code]fps[/code] (frames per second, default 50; the analysis costs about 10 ms of script time per frame),
## [code]gain[/code], [code]profile[/code] ([constant JAPANESE] or [constant EUROPEAN]), [code]progress[/code] (a Callable that gets 0..1; return true from it to stop, the result is then empty).
## [code]w[/code] has one entry per frame: the weights of a, i, u, e, o (0 everywhere where no vowel is sounding).
static func analyze_pcm(pcm: PackedFloat32Array, mix_rate: float, options := {}) -> Dictionary:
	var fps := clampf(float(options.get("fps", DEFAULT_FPS)), 10.0, 100.0)
	var detector := PuppeteerVowelDetector.new(float(options.get("gain", 1.0)), String(options.get("profile", JAPANESE)))
	var progress: Callable = options.get("progress", Callable())
	var frames := int(ceil(float(pcm.size()) / mix_rate * fps))
	var need := window_size(mix_rate)
	var vol := PuppeteerLipTrack.loudness(pcm, mix_rate)
	var w: Array = []
	w.resize(frames)
	var vol_out: Array = []
	vol_out.resize(frames)
	var last := [0.0, 0.0, 0.0, 0.0, 0.0]
	var last_at := -1000
	var hold_frames := int(round(HOLD * fps))
	var zeros := [0.0, 0.0, 0.0, 0.0, 0.0]
	for i in frames:
		if progress.is_valid() and i % 8 == 0 and progress.call(float(i) / float(maxi(1, frames))):
			return {}
		var center := int(round((float(i) + 0.5) / fps * mix_rate))
		var a := center - need / 2
		var b := a + need
		var chunk: PackedFloat32Array
		if a >= 0 and b <= pcm.size():
			chunk = pcm.slice(a, b)
		else:
			chunk = PackedFloat32Array()
			chunk.resize(need)
			var from := maxi(a, 0)
			var to := mini(b, pcm.size())
			if to > from:
				var part := pcm.slice(from, to)
				for k in part.size():
					chunk[from - a + k] = part[k]
		var r := detector.analyze(chunk, mix_rate)
		var k := VOWELS.find(String(r["vowel"])) if String(r["vowel"]) != "" else -1
		var row: Array
		if k >= 0:
			row = [0.0, 0.0, 0.0, 0.0, 0.0]
			row[k] = float(r["confidence"])
			last = row
			last_at = i
		elif i - last_at <= hold_frames and float(r["level"]) > 0.0:
			row = last
		else:
			row = zeros
		w[i] = row
		vol_out[i] = vol[mini(vol.size() - 1, int(float(i) / fps * PuppeteerLipTrack.LOUDNESS_RATE))] if not vol.is_empty() else 0.0
	return {"version": 1, "rate": fps, "vowels": VOWELS, "w": w, "vol": vol_out}


static func _none(level: float) -> Dictionary:
	return {"level": level, "vowel": "", "confidence": 0.0}


func _prepare(sample_rate: float) -> void:
	_input_rate = sample_rate
	_stride = _stride_for(sample_rate)
	_rate = sample_rate / float(_stride)
	# A Hann-windowed sinc removes the frequencies above the Nyquist limit of the reduced rate.
	var half := 6 * _stride
	_fir.resize(2 * half + 1)
	var cutoff := 0.43 / float(_stride)
	var weight := 0.0
	for offset in range(-half, half + 1):
		var sinc := 2.0 * cutoff if offset == 0 else sin(2.0 * PI * cutoff * offset) / (PI * offset)
		var tap := sinc * (0.5 + 0.5 * cos(PI * offset / float(half)))
		_fir[offset + half] = tap
		weight += tap
	for i in _fir.size():
		_fir[i] /= weight
	for bin in BINS:
		var angle := 2.0 * PI * float(FIRST_BIN + bin * BIN_HZ) / _rate
		_goertzel[bin] = 2.0 * cos(angle)
		for i in ORDER:
			_real[bin * ORDER + i] = cos(angle * float(i + 1))
			_imaginary[bin * ORDER + i] = sin(angle * float(i + 1))


func _decimate(samples: PackedFloat32Array) -> int:
	var taps := _fir.size()
	var length := mini(WINDOW, (samples.size() - taps) / _stride + 1)
	if length < 105:
		return 0
	var mean := 0.0
	var start := samples.size() - taps - (length - 1) * _stride
	for i in length:
		var value := 0.0
		var offset := start + i * _stride
		for tap in taps:
			value += samples[offset + tap] * _fir[tap]
		_signal[i] = value
		mean += value
	mean /= float(length)
	for i in length:
		_signal[i] -= mean
	return length


func _estimate_pitch(samples: PackedFloat64Array, length: int) -> float:
	var min_lag := maxi(2, int(floor(_rate / 425.0)))
	var max_lag := mini(int(floor(_rate / 55.0)), int(floor(float(length) * 0.52)))
	var previous := 0.0
	var previous_previous := 0.0
	var strongest := 0.0
	var lag_at_peak := 0.0
	for lag in range(min_lag, max_lag + 1):
		var sum := 0.0
		var left := 0.0
		var right := 0.0
		for i in range(lag, length):
			var x := samples[i]
			var y := samples[i - lag]
			sum += x * y
			left += x * x
			right += y * y
		var norm := sqrt(left * right)
		var correlation := sum / (norm if norm != 0.0 else 1.0)
		if previous > previous_previous and previous >= correlation and previous > strongest:
			strongest = previous
			var fraction := 0.5 * (previous_previous - correlation) / (previous_previous - 2.0 * previous + correlation)
			lag_at_peak = float(lag) - 1.0 + fraction
			if strongest >= 0.84:
				break
		previous_previous = previous
		previous = correlation
	_periodicity = strongest
	return lag_at_peak


func _voiced_pitch(length: int) -> float:
	var lag := _estimate_pitch(_signal, length)
	if _periodicity >= 0.48:
		return _rate / lag if lag > 0.0 else 0.0
	# High-frequency noise can dilute the periodicity of the full frame: look at the lower band, where the voice has most energy.
	var lower := _signal[0]
	var mix := 1.0 - exp(-2.0 * PI * 680.0 / _rate)
	for i in length:
		lower += mix * (_signal[i] - lower)
		_raw[i] = lower
	var low_lag := _estimate_pitch(_raw, length)
	if _periodicity < 0.66 or low_lag <= 0.0:
		return 0.0
	return _rate / low_lag if _correlation_at(low_lag, length) >= 0.32 else 0.0


func _correlation_at(lag: float, length: int) -> float:
	var cross := 0.0
	var left := 0.0
	var right := 0.0
	var offset := int(ceil(lag))
	var fraction := float(offset) - lag
	for i in range(offset, length):
		var a := _signal[i - offset]
		var b := _signal[i - offset + 1]
		var x := _signal[i]
		var y := a + (b - a) * fraction
		cross += x * y
		left += x * x
		right += y * y
	var norm := sqrt(left * right)
	return cross / (norm if norm != 0.0 else 1.0)


func _estimate_envelope(length: int) -> bool:
	if _window_length != length:
		_window_length = length
		for i in length:
			_hann[i] = 0.5 - 0.5 * cos(2.0 * PI * float(i) / float(length - 1))
	var prior := _signal[0]
	for i in length:
		var value := _signal[i]
		_raw[i] = value * _hann[i]
		_emphasized[i] = (value - 0.7 * prior) * _hann[i]
		prior = value
	for lag in ORDER + 1:
		var sum := 0.0
		for i in range(lag, length):
			sum += _emphasized[i] * _emphasized[i - lag]
		_autocorrelation[lag] = sum
	_lpc.fill(0.0)
	var residual := _autocorrelation[0] * 1.0001
	if residual < 1e-9:
		return false
	# The Levinson-Durbin recursion gives a smooth envelope above the pitch harmonics.
	for order in range(1, ORDER + 1):
		var cross := _autocorrelation[order]
		for i in range(1, order):
			cross += _lpc[i] * _autocorrelation[order - i]
		var reflection := clampf(-cross / residual, -0.999, 0.999)
		var i := 1
		while i * 2 <= order:
			var j := order - i
			var left := _lpc[i]
			var right := _lpc[j]
			_lpc[i] = left + reflection * right
			_lpc[j] = right + reflection * left
			i += 1
		_lpc[order] = reflection
		residual *= 1.0 - reflection * reflection
		if order == 2 and residual < 0.001 * _autocorrelation[0]:
			return false
	for bin in BINS:
		var x := 1.0
		var y := 0.0
		for i in ORDER:
			x += _lpc[i + 1] * _real[bin * ORDER + i]
			y += _lpc[i + 1] * _imaginary[bin * ORDER + i]
		_envelope[bin] = -log(x * x + y * y + 1e-12)
	return true


## Power of the (un-emphasised, windowed) frame at the frequency a Goertzel [param multiplier] stands for.
func _window_power(multiplier: float, length: int) -> float:
	var previous := 0.0
	var earlier := 0.0
	for i in length:
		var value := _raw[i] + multiplier * previous - earlier
		earlier = previous
		previous = value
	return maxf(0.0, previous * previous + earlier * earlier - multiplier * previous * earlier)


func _has_voiced_harmonics(pitch: float, length: int) -> bool:
	var lag := _rate / pitch
	var repeat := _correlation_at(lag, length)
	var repeat_twice := _correlation_at(2.0 * lag, length)
	var angle := 2.0 * PI * pitch / _rate
	var on_total := 0.0
	var off_total := 0.0
	var strongest := 0.0
	var runner_up := 0.0
	var below := _window_power(2.0 * cos(angle * 0.5), length)
	var multiple := 1
	while float(multiple) * pitch < 2900.0:
		var on := _window_power(2.0 * cos(angle * multiple), length)
		var above := _window_power(2.0 * cos(angle * (multiple + 0.5)), length)
		on_total += on
		off_total += 0.5 * (below + above)
		var supported := on - maxf(below, above)
		if supported > strongest:
			runner_up = strongest
			strongest = supported
		else:
			runner_up = maxf(runner_up, supported)
		below = above
		multiple += 1
	# A single tone has at most one supported partial. Broadband noise can have peaks, but their energy does not follow the pitch.
	var repeats: bool
	if repeat >= 0.65:
		repeats = repeat >= 0.82 or repeat_twice >= 0.33
	else:
		repeats = repeat >= 0.52 and repeat_twice >= 0.75
	_clear_pitch = on_total > 2.55 * off_total and repeats
	return repeat >= 0.44 and on_total > 1.35 * off_total and runner_up > 0.004 * strongest


func _measure_bands(length: int) -> void:
	_power[0] = 0.0
	for bin in BINS:
		# Power per bin compares densities without favoring the wider bands.
		_power[bin + 1] = _power[bin] + _window_power(_goertzel[bin], length)


func _density(lo: float, hi: float) -> float:
	var start := maxi(0, int(ceil((lo * _speaker_scale - FIRST_BIN) / BIN_HZ)))
	var end := mini(BINS, int(ceil((hi * _speaker_scale - FIRST_BIN) / BIN_HZ)))
	return 10.0 * log(maxf(0.0, _power[end] - _power[start]) / maxf(1.0, float(end - start)) + 1e-15) / log(10.0)


func _resonance_power(lo: float, hi: float) -> float:
	var peak := -INF
	var hz := lo + 60.0
	while hz <= hi - 60.0:
		peak = maxf(peak, _density(hz - 60.0, hz + 60.0))
		hz += 30.0
	return peak


func _vowel(level: float, letter: String, confidence: float) -> Dictionary:
	return {"level": level, "vowel": letter, "confidence": confidence}


func _classify(level: float) -> Dictionary:
	var first := 0.0
	var second_low := 0.0
	var has_front_peak := false
	for bin in range(1, BINS - 1):
		var left := _envelope[bin - 1]
		var center := _envelope[bin]
		var right := _envelope[bin + 1]
		if center <= left or center < right:
			continue
		var fraction := 0.5 * (left - right) / (left - 2.0 * center + right)
		var hz := (FIRST_BIN + (bin + fraction) * BIN_HZ) / _speaker_scale
		if first == 0.0 and hz >= 155.0 and hz <= 1080.0:
			first = hz
		elif second_low == 0.0 and hz >= maxf(680.0, first + 180.0) and hz <= 1810.0:
			second_low = hz
		if hz >= 1700.0 and hz <= 3300.0:
			has_front_peak = true
	var low := _density(0, 430)
	var shoulder := _density(430, 700) - low
	var low_mid := _density(700, 1050) - low
	var middle := _density(1050, 1550) - low
	var upper := _density(1550, 2150) - low
	var high := _density(2150, 3300) - low
	var front := _resonance_power(1850, 3130) - low
	var back := _resonance_power(730, 1550) - low
	var front_rise := front - (_density(1480, 1800) - low)
	var back_lead := back - front

	if collect_features:
		last_features = {"first": first, "second_low": second_low, "has_front_peak": has_front_peak, "low": low, "shoulder": shoulder, "low_mid": low_mid,
				"middle": middle, "upper": upper, "high": high, "front": front, "back": back, "front_rise": front_rise, "back_lead": back_lead,
				"clear_pitch": _clear_pitch}

	# Rough or noisy voiced frames can have a weaker repetition pattern: there, independent evidence of a vocal-tract pair is needed.
	var open_pair := first >= 650.0 and first <= 1050.0 and second_low > 1130.0 and second_low < 1665.0 and low_mid > -12.0
	var rounded_pair := first >= 390.0 and first < 630.0 and second_low >= 690.0 and second_low <= 1140.0 and back_lead > 7.0
	var mid_pair := first >= 180.0 and first < 445.0 and second_low >= 1050.0 and \
			((second_low < 1670.0 and middle > low_mid - 1.0) or (second_low >= 1600.0 and upper > low_mid + 3.0 and upper > high + 3.0))
	var front_pair := has_front_peak and first <= 620.0 and front_rise > 8.0 and back_lead < 0.0
	if not _clear_pitch and not open_pair and not rounded_pair and not mid_pair and not front_pair:
		return _none(level)

	# The open "e" (as in "bed"): a high F1 like "a", but nothing leads in the back: in "a" the back resonance leads the front one by 18 dB or
	# more (measured on made-up and formant-synthesised voices), here by less than 10; the second resonance is high or not seen.
	if profile == EUROPEAN and has_front_peak and first >= 575.0 and first <= 860.0 and (second_low == 0.0 or second_low >= 1650.0) \
			and low_mid > -5.0 and back_lead < 10.0:
		return _vowel(level, "e", 0.74)

	# An open vowel has a high F1 or a broad, strong low-mid resonance.
	if (first >= 645.0 and low_mid > -15.0 and (second_low > 1075.0 or low_mid > 2.0 or (back_lead > 8.0 and low_mid > shoulder + 3.0))) \
			or (low_mid > -12.0 and back_lead > 13.0 and low_mid > shoulder + 1.5 and (first >= 540.0 or (second_low > 680.0 and second_low < 885.0) or first == 0.0)):
		return _vowel(level, "a", 0.85)

	# A real second resonance in the mid band takes precedence over a high F3.
	var central_peak := second_low >= 1050.0 and second_low < 1665.0 and \
			((middle > maxf(shoulder - 4.0, upper + 2.0) and back_lead > -1.0) or (middle > low_mid - 3.0 and back_lead > 2.0 and front_rise < 7.0))
	var raised_mid := second_low >= 1590.0 and first <= 407.0 and low_mid < -20.0 and upper > low_mid + 2.0 and upper > high + 2.0 and front_rise < 7.0
	if (central_peak or raised_mid) and first > 0.0 and first < 445.0:
		return _vowel(level, "u", 0.82)

	# A high LPC peak must be backed by a rise in the actual, un-emphasised spectrum above the preceding valley: F3 alone cannot identify "i".
	var rising_front := front_rise >= 5.2 and (front > -28.4 or front_rise > 7.5)
	var close_front := front > -26.5 and front_rise >= 2.8 and back_lead < 2.4 and first > 0.0 and first <= 300.0
	if has_front_peak and (rising_front or close_front) and back_lead < 5.0 and \
			((first > 0.0 and first <= 333.0 and (shoulder < -8.5 or (back_lead < -13.0 and front_rise > 16.0))) \
			or (first <= 385.0 and back_lead < -15.0 and front_rise > 13.0 and low_mid < -11.0)):
		return _vowel(level, "i", 0.68 if (close_front and not rising_front) else 0.84)

	if first >= 350.0 and first < 650.0 and second_low > 0.0 and second_low < 1150.0 and back_lead > 4.7 and (shoulder > -10.0 or low_mid - middle > 5.0):
		return _vowel(level, "o", 0.82)
	var dark_mid := first >= 315.0 and first <= 395.0 and low_mid < -22.0 and shoulder < -9.0 and front < -20.0 and front_rise < 9.5 and back_lead > -7.5
	if dark_mid:
		return _vowel(level, "u", 0.74)
	if has_front_peak and first >= 325.0 and first < 640.0 and shoulder > -13.0 and low_mid < shoulder - 3.0 and back_lead < 10.5 and \
			(front_rise > 5.0 or (shoulder - low_mid > 11.0 and front > -24.0) or (back_lead < -1.0 and front > -10.0)):
		return _vowel(level, "e", 0.78)

	# A pair of merged low formants still has a low shoulder and a steep drop after it, even when the next visible peak is far above.
	var rounded_low := (first >= 340.0 and (second_low == 0.0 or second_low < 1060.0 or shoulder > -6.0)) \
			or (first == 0.0 and shoulder > -15.0) or (second_low > 0.0 and second_low < 845.0) \
			or (shoulder > -12.0 and low_mid - middle > 6.5 and low_mid > -23.0 and first >= 307.0)
	if back_lead > 5.0 and (shoulder > -17.0 or low_mid > -18.0) and low_mid - middle > 3.7 and rounded_low:
		return _vowel(level, "o", 0.74)
	if first > 0.0 and first < 451.0 and shoulder > -17.0 and \
			((back_lead > 4.9 and (back > -26.0 or second_low > 0.0)) or (second_low >= 1050.0 and front_rise < 6.0)):
		return _vowel(level, "u", 0.7)
	return _none(level)
