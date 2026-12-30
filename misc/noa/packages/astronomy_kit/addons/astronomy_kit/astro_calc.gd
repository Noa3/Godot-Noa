class_name AstroCalc
extends RefCounted
## Positional astronomy in plain GDScript, double precision: the sun, the moon (with phase), the five bright planets and the
## stars, for any observer and any date. Pure functions, no nodes. Accuracy: sun about 0.01 degree, moon about 0.01 to 0.05
## degree (Meeus, truncated series), planets about 0.1 degree (JPL approximate elements). That is far below what an eye sees.
##
## Conventions:
## - Time is a Julian Day in UT ([method julian_day]). Dynamical time (UT + delta T) is used inside.
## - Directions are in the horizon frame (east, north, up) or in the world frame of Godot (x = east, y = up, z = -north).
## - Altitude is geometric (no refraction, see [method refraction_deg]); azimuth 0 = north, 90 = east.
## - Right ascension and declination of date refer to the true equator and equinox of date; stars are given for J2000 and
##   moved by [member SkyFrame.j2000_to_horizon] (one matrix for a whole star sphere).
##
## [codeblock]
## var jd := AstroCalc.julian_day(2026, 6, 21, 12, 0, 0.0)
## var frame := AstroCalc.SkyFrame.new(jd, 47.0, 8.3)
## var sun := AstroCalc.sun(frame)         # alt_deg, az_deg, ra_deg, dec_deg, distance_au
## var moon := AstroCalc.moon(frame)       # alt_deg, az_deg, illuminated_fraction, waxing, bright_limb_zenith_angle_deg ...
## [/codeblock]

const J2000 := 2451545.0
const AU_KM := 149597870.7
const EARTH_RADIUS_KM := 6378.14
const D2R := PI / 180.0
const R2D := 180.0 / PI

enum Planet { MERCURY, VENUS, MARS, JUPITER, SATURN }

const ALT_SUNRISE_DEG := -0.8333
const ALT_CIVIL_DEG := -6.0
const ALT_NAUTICAL_DEG := -12.0
const ALT_ASTRONOMICAL_DEG := -18.0


## Everything that depends only on the time and the observer, computed once per update.
class SkyFrame:
	extends RefCounted
	var jd_ut := 0.0
	var jd_tt := 0.0
	var delta_t_seconds := 0.0
	## Julian centuries since J2000 (TT).
	var t := 0.0
	var lat_deg := 0.0
	var lon_deg := 0.0
	var height_m := 0.0
	var mean_obliquity_deg := 0.0
	var true_obliquity_deg := 0.0
	var nutation_lon_deg := 0.0
	var nutation_obl_deg := 0.0
	var gmst_deg := 0.0
	var gast_deg := 0.0
	## Local apparent sidereal time, degrees.
	var last_deg := 0.0
	## 3x3 matrices, row major, 9 doubles.
	var j2000_to_date := PackedFloat64Array()
	var date_to_horizon := PackedFloat64Array()
	## Equatorial J2000 unit vector -> horizon (east, north, up).
	var j2000_to_horizon := PackedFloat64Array()

	func _init(p_jd_ut: float, p_lat_deg := 47.0, p_lon_deg := 8.0, p_height_m := 0.0) -> void:
		jd_ut = p_jd_ut
		lat_deg = p_lat_deg
		lon_deg = p_lon_deg
		height_m = p_height_m
		delta_t_seconds = AstroCalc.delta_t(jd_ut)
		jd_tt = jd_ut + delta_t_seconds / 86400.0
		t = (jd_tt - AstroCalc.J2000) / 36525.0
		mean_obliquity_deg = AstroCalc.mean_obliquity(t)
		var nut := AstroCalc.nutation(t)
		nutation_lon_deg = nut[0]
		nutation_obl_deg = nut[1]
		true_obliquity_deg = mean_obliquity_deg + nutation_obl_deg
		gmst_deg = AstroCalc.gmst(jd_ut)
		gast_deg = AstroCalc.norm360(gmst_deg + nutation_lon_deg * cos(true_obliquity_deg * AstroCalc.D2R))
		last_deg = AstroCalc.norm360(gast_deg + lon_deg)
		var eps := mean_obliquity_deg * AstroCalc.D2R
		var nut_matrix := AstroCalc.mat_mul(AstroCalc.mat_mul(AstroCalc.r1(-true_obliquity_deg * AstroCalc.D2R), AstroCalc.r3(-nutation_lon_deg * AstroCalc.D2R)), AstroCalc.r1(eps))
		j2000_to_date = AstroCalc.mat_mul(nut_matrix, AstroCalc.precession_matrix(t))
		var phi := lat_deg * AstroCalc.D2R
		var sp := sin(phi)
		var cp := cos(phi)
		var hz := PackedFloat64Array([0.0, 1.0, 0.0, -sp, 0.0, cp, cp, 0.0, sp])
		date_to_horizon = AstroCalc.mat_mul(hz, AstroCalc.r3(last_deg * AstroCalc.D2R))
		j2000_to_horizon = AstroCalc.mat_mul(date_to_horizon, j2000_to_date)

	## Altitude and azimuth (degrees) of a place given in right ascension and declination of date.
	func to_horizontal(ra_deg: float, dec_deg: float) -> Vector2:
		var v := AstroCalc.sph_to_vec(ra_deg, dec_deg)
		return AstroCalc.vec_to_alt_az(AstroCalc.mat_apply(date_to_horizon, v))

	## Altitude and azimuth (degrees) of a catalogue position (J2000 right ascension and declination).
	func star_to_horizontal(ra_j2000_deg: float, dec_j2000_deg: float) -> Vector2:
		var v := AstroCalc.sph_to_vec(ra_j2000_deg, dec_j2000_deg)
		return AstroCalc.vec_to_alt_az(AstroCalc.mat_apply(j2000_to_horizon, v))


# ---------------------------------------------------------------- matrices and vectors (doubles)

static func mat_mul(a: PackedFloat64Array, b: PackedFloat64Array) -> PackedFloat64Array:
	var r := PackedFloat64Array()
	r.resize(9)
	for i in 3:
		for j in 3:
			r[i * 3 + j] = a[i * 3] * b[j] + a[i * 3 + 1] * b[3 + j] + a[i * 3 + 2] * b[6 + j]
	return r


static func mat_apply(m: PackedFloat64Array, v: PackedFloat64Array) -> PackedFloat64Array:
	return PackedFloat64Array([
		m[0] * v[0] + m[1] * v[1] + m[2] * v[2],
		m[3] * v[0] + m[4] * v[1] + m[5] * v[2],
		m[6] * v[0] + m[7] * v[1] + m[8] * v[2]])


## Rotation of the coordinate frame about x (IAU R1).
static func r1(a: float) -> PackedFloat64Array:
	var c := cos(a)
	var s := sin(a)
	return PackedFloat64Array([1.0, 0.0, 0.0, 0.0, c, s, 0.0, -s, c])


static func r2(a: float) -> PackedFloat64Array:
	var c := cos(a)
	var s := sin(a)
	return PackedFloat64Array([c, 0.0, -s, 0.0, 1.0, 0.0, s, 0.0, c])


static func r3(a: float) -> PackedFloat64Array:
	var c := cos(a)
	var s := sin(a)
	return PackedFloat64Array([c, s, 0.0, -s, c, 0.0, 0.0, 0.0, 1.0])


static func sph_to_vec(lon_deg: float, lat_deg: float) -> PackedFloat64Array:
	var l := lon_deg * D2R
	var b := lat_deg * D2R
	var cb := cos(b)
	return PackedFloat64Array([cb * cos(l), cb * sin(l), sin(b)])


## Longitude (0..360) and latitude (-90..90) in degrees of a vector.
static func vec_to_sph(v: PackedFloat64Array) -> Vector2:
	return Vector2(norm360(atan2(v[1], v[0]) * R2D), atan2(v[2], sqrt(v[0] * v[0] + v[1] * v[1])) * R2D)


## Horizon vector (east, north, up) to Vector2(altitude, azimuth) in degrees.
static func vec_to_alt_az(v: PackedFloat64Array) -> Vector2:
	return Vector2(atan2(v[2], sqrt(v[0] * v[0] + v[1] * v[1])) * R2D, norm360(atan2(v[0], v[1]) * R2D))


## Horizon vector (east, north, up) to the Godot world frame (x east, y up, z -north).
static func horizon_to_world(v: PackedFloat64Array) -> Vector3:
	return Vector3(v[0], v[2], -v[1])


## Unit vector in the world frame for altitude and azimuth in degrees.
static func alt_az_to_world(alt_deg: float, az_deg: float) -> Vector3:
	var a := alt_deg * D2R
	var z := az_deg * D2R
	return Vector3(cos(a) * sin(z), sin(a), -cos(a) * cos(z))


static func norm360(deg: float) -> float:
	var r := fmod(deg, 360.0)
	return r + 360.0 if r < 0.0 else r


static func norm_pm180(deg: float) -> float:
	var r := norm360(deg)
	return r - 360.0 if r > 180.0 else r


static func ecl_to_eq(lon_deg: float, lat_deg: float, obliquity_deg: float) -> Vector2:
	var l := lon_deg * D2R
	var b := lat_deg * D2R
	var e := obliquity_deg * D2R
	var ra := norm360(atan2(sin(l) * cos(e) - tan(b) * sin(e), cos(l)) * R2D)
	var dec := asin(sin(b) * cos(e) + cos(b) * sin(e) * sin(l)) * R2D
	return Vector2(ra, dec)


static func angular_separation_deg(ra1: float, dec1: float, ra2: float, dec2: float) -> float:
	var a := sph_to_vec(ra1, dec1)
	var b := sph_to_vec(ra2, dec2)
	var cx := a[1] * b[2] - a[2] * b[1]
	var cy := a[2] * b[0] - a[0] * b[2]
	var cz := a[0] * b[1] - a[1] * b[0]
	return atan2(sqrt(cx * cx + cy * cy + cz * cz), a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) * R2D


# ---------------------------------------------------------------- time

## Julian Day (UT) of a calendar date and time in UT. [param julian_calendar]: the date is in the Julian calendar (before
## the Gregorian reform; the reform dates differ by country). By default the proleptic Gregorian calendar is used.
static func julian_day(year: int, month: int, day: int, hour := 0, minute := 0, second := 0.0, julian_calendar := false) -> float:
	var y := year
	var m := month
	if m <= 2:
		y -= 1
		m += 12
	var b := 0
	if not julian_calendar:
		var a := int(floor(y / 100.0))
		b = 2 - a + int(floor(a / 4.0))
	var jd := floorf(365.25 * (y + 4716)) + floorf(30.6001 * (m + 1)) + day + b - 1524.5
	return jd + (hour + minute / 60.0 + second / 3600.0) / 24.0


## Julian Day (UT) of a Unix time in seconds.
static func julian_day_from_unix(unix_seconds: float) -> float:
	return 2440587.5 + unix_seconds / 86400.0


## Calendar date (Gregorian) of a Julian Day: year, month, day, hour, minute, second.
static func calendar_date(jd: float, julian_calendar := false) -> Dictionary:
	var z := floorf(jd + 0.5)
	var f := jd + 0.5 - z
	var a := z
	if not julian_calendar and z >= 2299161.0:
		var alpha := floorf((z - 1867216.25) / 36524.25)
		a = z + 1.0 + alpha - floorf(alpha / 4.0)
	var b := a + 1524.0
	var c := floorf((b - 122.1) / 365.25)
	var d := floorf(365.25 * c)
	var e := floorf((b - d) / 30.6001)
	var day := b - d - floorf(30.6001 * e)
	var month := int(e - 1.0) if e < 14.0 else int(e - 13.0)
	var year := int(c - 4716.0) if month > 2 else int(c - 4715.0)
	var seconds := f * 86400.0
	return {"year": year, "month": month, "day": int(day), "hour": int(seconds / 3600.0), "minute": int(fmod(seconds, 3600.0) / 60.0), "second": fmod(seconds, 60.0)}


## Delta T = TT - UT in seconds, Espenak and Meeus (2006) polynomials.
static func delta_t(jd: float) -> float:
	var y := 2000.0 + (jd - J2000) / 365.25
	var u: float
	var t: float
	if y < -500.0:
		u = (y - 1820.0) / 100.0
		return -20.0 + 32.0 * u * u
	if y < 500.0:
		u = y / 100.0
		return 10583.6 + u * (-1014.41 + u * (33.78311 + u * (-5.952053 + u * (-0.1798452 + u * (0.022174192 + u * 0.0090316521)))))
	if y < 1600.0:
		u = (y - 1000.0) / 100.0
		return 1574.2 + u * (-556.01 + u * (71.23472 + u * (0.319781 + u * (-0.8503463 + u * (-0.005050998 + u * 0.0083572073)))))
	if y < 1700.0:
		t = y - 1600.0
		return 120.0 - 0.9808 * t - 0.01532 * t * t + t * t * t / 7129.0
	if y < 1800.0:
		t = y - 1700.0
		return 8.83 + t * (0.1603 + t * (-0.0059285 + t * (0.00013336 - t / 1174000.0)))
	if y < 1860.0:
		t = y - 1800.0
		return 13.72 + t * (-0.332447 + t * (0.0068612 + t * (0.0041116 + t * (-0.00037436 + t * (0.0000121272 + t * (-0.0000001699 + t * 0.000000000875))))))
	if y < 1900.0:
		t = y - 1860.0
		return 7.62 + t * (0.5737 + t * (-0.251754 + t * (0.01680668 + t * (-0.0004473624 + t / 233174.0))))
	if y < 1920.0:
		t = y - 1900.0
		return -2.79 + t * (1.494119 + t * (-0.0598939 + t * (0.0061966 - t * 0.000197)))
	if y < 1941.0:
		t = y - 1920.0
		return 21.20 + t * (0.84493 + t * (-0.076100 + t * 0.0020936))
	if y < 1961.0:
		t = y - 1950.0
		return 29.07 + 0.407 * t - t * t / 233.0 + t * t * t / 2547.0
	if y < 1986.0:
		t = y - 1975.0
		return 45.45 + 1.067 * t - t * t / 260.0 - t * t * t / 718.0
	if y < 2005.0:
		t = y - 2000.0
		return 63.86 + t * (0.3345 + t * (-0.060374 + t * (0.0017275 + t * (0.000651814 + t * 0.00002373599))))
	if y < 2050.0:
		t = y - 2000.0
		return 62.92 + 0.32217 * t + 0.005589 * t * t
	u = (y - 1820.0) / 100.0
	if y < 2150.0:
		return -20.0 + 32.0 * u * u - 0.5628 * (2150.0 - y)
	return -20.0 + 32.0 * u * u


## Greenwich mean sidereal time in degrees, jd in UT.
static func gmst(jd_ut: float) -> float:
	var d := jd_ut - J2000
	var t := d / 36525.0
	return norm360(280.46061837 + 360.98564736629 * d + t * t * (0.000387933 - t / 38710000.0))


static func mean_obliquity(t: float) -> float:
	return 23.43929111111111 + t * (-46.8150 + t * (-0.00059 + t * 0.001813)) / 3600.0


## Nutation in longitude and obliquity in degrees (four main terms), as Vector2.
static func nutation(t: float) -> Vector2:
	var om := (125.04452 - 1934.136261 * t) * D2R
	var l := (280.4665 + 36000.7698 * t) * D2R
	var lm := (218.3165 + 481267.8813 * t) * D2R
	var dpsi := (-17.20 * sin(om) - 1.32 * sin(2.0 * l) - 0.23 * sin(2.0 * lm) + 0.21 * sin(2.0 * om)) / 3600.0
	var deps := (9.20 * cos(om) + 0.57 * cos(2.0 * l) + 0.10 * cos(2.0 * lm) - 0.09 * cos(2.0 * om)) / 3600.0
	return Vector2(dpsi, deps)


## IAU 1976 precession from J2000 to the mean equator and equinox of date; t in Julian centuries.
static func precession_matrix(t: float) -> PackedFloat64Array:
	var zeta := t * (2306.2181 + t * (0.30188 + t * 0.017998)) / 3600.0 * D2R
	var z := t * (2306.2181 + t * (1.09468 + t * 0.018203)) / 3600.0 * D2R
	var theta := t * (2004.3109 + t * (-0.42665 - t * 0.041833)) / 3600.0 * D2R
	return mat_mul(mat_mul(r3(-z), r2(theta)), r3(-zeta))


## Moves a catalogue position by its proper motion (arcseconds per year, the right-ascension one multiplied by cos(dec)).
static func apply_proper_motion(ra_deg: float, dec_deg: float, pm_ra_cos_dec: float, pm_dec: float, years: float) -> Vector2:
	var c := maxf(cos(dec_deg * D2R), 1e-9)
	return Vector2(norm360(ra_deg + pm_ra_cos_dec * years / 3600.0 / c), clampf(dec_deg + pm_dec * years / 3600.0, -90.0, 90.0))


## Atmospheric refraction (Bennett) in degrees for a geometric altitude, 10 C and 1010 hPa. Add it to show the sun where it
## appears to be.
static func refraction_deg(geometric_alt_deg: float) -> float:
	if geometric_alt_deg < -1.9:
		return 0.0
	var h := geometric_alt_deg
	return 1.02 / tan((h + 10.3 / (h + 5.11)) * D2R) / 60.0


# ---------------------------------------------------------------- sun

## The sun: a Dictionary with ecliptic_lon_deg, ra_deg, dec_deg, distance_au, alt_deg, az_deg (apparent place, geometric altitude).
static func sun(frame: SkyFrame) -> Dictionary:
	var t := frame.t
	var l0 := 280.46646 + t * (36000.76983 + t * 0.0003032)
	var m := (357.52911 + t * (35999.05029 - t * 0.0001537)) * D2R
	var e := 0.016708634 - t * (0.000042037 + t * 0.0000001267)
	var c := (1.914602 - t * (0.004817 + t * 0.000014)) * sin(m) + (0.019993 - 0.000101 * t) * sin(2.0 * m) + 0.000289 * sin(3.0 * m)
	var lon := norm360(l0 + c)
	var nu := m + c * D2R
	var r := 1.000001018 * (1.0 - e * e) / (1.0 + e * cos(nu))
	var lam := lon + frame.nutation_lon_deg - 20.4898 / 3600.0 / r   # nutation and aberration
	var eq := ecl_to_eq(lam, 0.0, frame.true_obliquity_deg)
	var h := frame.to_horizontal(eq.x, eq.y)
	return {"ecliptic_lon_deg": norm360(lam), "ra_deg": eq.x, "dec_deg": eq.y, "distance_au": r, "alt_deg": h.x, "az_deg": h.y}


## Equation of time in minutes: apparent minus mean solar time.
static func equation_of_time_minutes(jd_ut: float) -> float:
	var frame := SkyFrame.new(jd_ut, 0.0, 0.0, 0.0)
	var t := frame.t
	var l0 := norm360(280.4664567 + t * (36000.76982779 + t * 0.0003032028))
	var s := sun(frame)
	var e := l0 - 0.0057183 - float(s["ra_deg"]) + frame.nutation_lon_deg * cos(frame.true_obliquity_deg * D2R)
	return norm_pm180(e) * 4.0


## Time (hours of UT, 0 to 24) where the sun's geometric altitude crosses [param target_alt_deg] on the UT day starting at
## [param jd_ut_midnight] (a Julian Day ending in .5), rising or setting; NAN if it does not on that day. Pass
## ALT_SUNRISE_DEG for sunrise and sunset, ALT_CIVIL_DEG and so on for the twilights.
static func sun_crossing_hours(jd_ut_midnight: float, lat_deg: float, lon_deg: float, target_alt_deg: float, rising: bool) -> float:
	var step := 1.0 / 144.0   # ten minutes
	var prev := float(sun(SkyFrame.new(jd_ut_midnight, lat_deg, lon_deg, 0.0))["alt_deg"]) - target_alt_deg
	var t0 := 0.0
	while t0 < 1.0 - 1e-9:
		var t1 := t0 + step
		var cur := float(sun(SkyFrame.new(jd_ut_midnight + t1, lat_deg, lon_deg, 0.0))["alt_deg"]) - target_alt_deg
		var hit := (prev < 0.0 and cur >= 0.0) if rising else (prev >= 0.0 and cur < 0.0)
		if hit:
			var lo := t0
			var hi := t1
			for i in 16:
				var mid := 0.5 * (lo + hi)
				var v := float(sun(SkyFrame.new(jd_ut_midnight + mid, lat_deg, lon_deg, 0.0))["alt_deg"]) - target_alt_deg
				if (v >= 0.0) == rising:
					hi = mid
				else:
					lo = mid
			var r := 0.5 * (lo + hi) * 24.0
			return r if r < 24.0 else NAN
		prev = cur
		t0 = t1
	return NAN


# ---------------------------------------------------------------- moon

# Meeus chapter 47, tables 47.A and 47.B: arguments D, M, M', F per term.
const _MOON_LR_ARGS := [
	0,0,1,0, 2,0,-1,0, 2,0,0,0, 0,0,2,0, 0,1,0,0, 0,0,0,2, 2,0,-2,0, 2,-1,-1,0, 2,0,1,0, 2,-1,0,0,
	0,1,-1,0, 1,0,0,0, 0,1,1,0, 2,0,0,-2, 0,0,1,2, 0,0,1,-2, 4,0,-1,0, 0,0,3,0, 4,0,-2,0, 2,1,-1,0,
	2,1,0,0, 1,0,-1,0, 1,1,0,0, 2,-1,1,0, 2,0,2,0, 4,0,0,0, 2,0,-3,0, 0,1,-2,0, 2,0,-1,2, 2,-1,-2,0,
	1,0,1,0, 2,-2,0,0, 0,1,2,0, 0,2,0,0, 2,-2,-1,0, 2,0,1,-2, 2,0,0,2, 4,-1,-1,0, 0,0,2,2, 3,0,-1,0,
	2,1,1,0, 4,-1,-2,0, 0,2,-1,0, 2,2,-1,0, 2,1,-2,0, 2,-1,0,-2, 4,0,1,0, 0,0,4,0, 4,-1,0,0, 1,0,-2,0,
	2,1,0,-2, 0,0,2,-2, 1,1,1,0, 3,0,-2,0, 4,0,-3,0, 2,-1,2,0, 0,2,1,0, 1,1,-1,0, 2,0,3,0, 2,0,-1,-2,
]
const _MOON_L := [
	6288774, 1274027, 658314, 213618, -185116, -114332, 58793, 57066, 53322, 45758,
	-40923, -34720, -30383, 15327, -12528, 10980, 10675, 10034, 8548, -7888,
	-6766, -5163, 4987, 4036, 3994, 3861, 3665, -2689, -2602, 2390,
	-2348, 2236, -2120, -2069, 2048, -1773, -1595, 1215, -1110, -892,
	-810, 759, -713, -700, 691, 596, 549, 537, 520, -487,
	-399, -381, 351, -340, 330, 327, -323, 299, 294, 0,
]
const _MOON_R := [
	-20905355, -3699111, -2955968, -569925, 48888, -3149, 246158, -152138, -170733, -204586,
	-129620, 108743, 104755, 10321, 0, 79661, -34782, -23210, -21636, 24208,
	30824, -8379, -16675, -12831, -10445, -11650, 14403, -7003, 0, 10056,
	6322, -9884, 5751, 0, -4950, 4130, 0, -3958, 0, 3258,
	2616, -1897, -2117, 2354, 0, 0, -1423, -1117, -1571, -1739,
	0, -4421, 0, 0, 0, 0, 1165, 0, 0, 8752,
]
# The first 30 of the 60 terms of table 47.B (the rest are below 0.0009 degree each).
const _MOON_B_ARGS := [
	0,0,0,1, 0,0,1,1, 0,0,1,-1, 2,0,0,-1, 2,0,-1,1, 2,0,-1,-1, 2,0,0,1, 0,0,2,1, 2,0,1,-1, 0,0,2,-1,
	2,-1,0,-1, 2,0,-2,-1, 2,0,1,1, 2,1,0,-1, 2,-1,-1,1, 2,-1,0,1, 2,-1,-1,-1, 0,1,-1,-1, 4,0,-1,-1, 0,1,0,1,
	0,0,0,3, 0,1,-1,1, 1,0,0,1, 0,1,1,1, 0,1,1,-1, 0,1,0,-1, 1,0,0,-1, 0,0,3,1, 4,0,0,-1, 4,0,-1,1,
]
const _MOON_B := [
	5128122, 280602, 277693, 173237, 55413, 46271, 32573, 17198, 9266, 8822,
	8216, 4324, 4200, -3359, 2463, 2211, 2065, -1870, 1828, -1794,
	-1749, -1565, -1491, -1475, -1410, -1344, -1335, 1107, 1021, 833,
]


## Geocentric ecliptic moon (mean equinox of date): Vector3(longitude deg, latitude deg, distance km). [param t] in Julian centuries TT.
static func moon_ecliptic(t: float) -> Vector3:
	var t2 := t * t
	var t3 := t2 * t
	var t4 := t3 * t
	var lp := 218.3164477 + 481267.88123421 * t - 0.0015786 * t2 + t3 / 538841.0 - t4 / 65194000.0
	var d := 297.8501921 + 445267.1114034 * t - 0.0018819 * t2 + t3 / 545868.0 - t4 / 113065000.0
	var m := 357.5291092 + 35999.0502909 * t - 0.0001536 * t2 + t3 / 24490000.0
	var mp := 134.9633964 + 477198.8675055 * t + 0.0087414 * t2 + t3 / 69699.0 - t4 / 14712000.0
	var f := 93.2720950 + 483202.0175233 * t - 0.0036539 * t2 - t3 / 3526000.0 + t4 / 863310000.0
	var a1 := (119.75 + 131.849 * t) * D2R
	var a2 := (53.09 + 479264.290 * t) * D2R
	var a3 := (313.45 + 481266.484 * t) * D2R
	var e := 1.0 - 0.002516 * t - 0.0000074 * t2
	d = norm360(d) * D2R
	m = norm360(m) * D2R
	mp = norm360(mp) * D2R
	f = norm360(f) * D2R
	var lpr := norm360(lp) * D2R
	var sl := 0.0
	var sr := 0.0
	var sb := 0.0
	for i in _MOON_L.size():
		var k := i * 4
		var am: int = _MOON_LR_ARGS[k + 1]
		var arg: float = _MOON_LR_ARGS[k] * d + am * m + _MOON_LR_ARGS[k + 2] * mp + _MOON_LR_ARGS[k + 3] * f
		var ef := 1.0 if am == 0 else (e if (am == 1 or am == -1) else e * e)
		sl += _MOON_L[i] * ef * sin(arg)
		sr += _MOON_R[i] * ef * cos(arg)
	for i in _MOON_B.size():
		var k := i * 4
		var am: int = _MOON_B_ARGS[k + 1]
		var arg: float = _MOON_B_ARGS[k] * d + am * m + _MOON_B_ARGS[k + 2] * mp + _MOON_B_ARGS[k + 3] * f
		var ef := 1.0 if am == 0 else (e if (am == 1 or am == -1) else e * e)
		sb += _MOON_B[i] * ef * sin(arg)
	sl += 3958.0 * sin(a1) + 1962.0 * sin(lpr - f) + 318.0 * sin(a2)
	sb += -2235.0 * sin(lpr) + 382.0 * sin(a3) + 175.0 * sin(a1 - f) + 175.0 * sin(a1 + f) + 127.0 * sin(lpr - mp) - 115.0 * sin(lpr + mp)
	return Vector3(norm360(lp + sl / 1e6), sb / 1e6, 385000.56 + sr / 1000.0)


## The moon seen from the observer of [param frame]: ecliptic_lon_deg, ra_deg, dec_deg (geocentric), alt_deg, az_deg
## (topocentric, geometric), distance_km, angular_diameter_deg, phase_angle_deg (0 = full, 180 = new), illuminated_fraction,
## elongation_deg, waxing, bright_limb_zenith_angle_deg (angle of the lit side from "up" as the observer sees it).
static func moon(frame: SkyFrame) -> Dictionary:
	var ecl := moon_ecliptic(frame.t)
	var lon := ecl.x + frame.nutation_lon_deg
	var lat := ecl.y
	var dist := ecl.z
	var eq := ecl_to_eq(lon, lat, frame.true_obliquity_deg)
	var m := sph_to_vec(eq.x, eq.y)
	var mx := m[0] * dist
	var my := m[1] * dist
	var mz := m[2] * dist
	var phi := frame.lat_deg * D2R
	var u := atan(0.99664719 * tan(phi))
	var hr := frame.height_m / 6378140.0
	var rho_sin := 0.99664719 * sin(u) + hr * sin(phi)
	var rho_cos := cos(u) + hr * cos(phi)
	var lst := frame.last_deg * D2R
	var tx := mx - EARTH_RADIUS_KM * rho_cos * cos(lst)
	var ty := my - EARTH_RADIUS_KM * rho_cos * sin(lst)
	var tz := mz - EARTH_RADIUS_KM * rho_sin
	var tdist := sqrt(tx * tx + ty * ty + tz * tz)
	var topo := vec_to_sph(PackedFloat64Array([tx, ty, tz]))
	var hz := mat_apply(frame.date_to_horizon, PackedFloat64Array([tx, ty, tz]))
	var altaz := vec_to_alt_az(hz)
	var s := sun(frame)
	var sv := sph_to_vec(float(s["ra_deg"]), float(s["dec_deg"]))
	var sd := float(s["distance_au"]) * AU_KM
	var ax := sv[0] * sd - mx
	var ay := sv[1] * sd - my
	var az := sv[2] * sd - mz
	var cos_i := clampf(-(ax * tx + ay * ty + az * tz) / (sqrt(ax * ax + ay * ay + az * az) * tdist), -1.0, 1.0)
	var a0 := float(s["ra_deg"]) * D2R
	var d0 := float(s["dec_deg"]) * D2R
	var a := topo.x * D2R
	var dd := topo.y * D2R
	var limb_pa := norm360(atan2(cos(d0) * sin(a0 - a), sin(d0) * cos(dd) - cos(d0) * sin(dd) * cos(a0 - a)) * R2D)
	var h := (frame.last_deg - topo.x) * D2R
	var parallactic := atan2(sin(h), tan(phi) * cos(dd) - sin(dd) * cos(h)) * R2D
	return {
		"ecliptic_lon_deg": norm360(lon), "ecliptic_lat_deg": lat, "distance_km": dist,
		"ra_deg": eq.x, "dec_deg": eq.y, "alt_deg": altaz.x, "az_deg": altaz.y,
		"angular_diameter_deg": 2.0 * asin(1737.4 / tdist) * R2D,
		"phase_angle_deg": acos(cos_i) * R2D, "illuminated_fraction": (1.0 + cos_i) * 0.5,
		"elongation_deg": angular_separation_deg(eq.x, eq.y, float(s["ra_deg"]), float(s["dec_deg"])),
		"waxing": norm_pm180(norm360(lon) - float(s["ecliptic_lon_deg"])) > 0.0,
		"bright_limb_zenith_angle_deg": norm_pm180(limb_pa - parallactic),
	}


# ---------------------------------------------------------------- planets

# JPL "Approximate Positions of the Planets" (E. M. Standish), table 2a, valid 3000 BC to 3000 AD. Per body: a [au], rate,
# e, rate, I [deg], rate, L, rate, long. of perihelion, rate, long. of node, rate; rates per Julian century, J2000 ecliptic.
# 0..4 = Mercury..Saturn, 5 = Earth-Moon barycentre.
const _ELEM := [
	0.38709843, 0.00000000, 0.20563661, 0.00002123, 7.00559432, -0.00590158, 252.25166724, 149472.67486623, 77.45771895, 0.15940013, 48.33961819, -0.12214182,
	0.72332102, -0.00000026, 0.00676399, -0.00005107, 3.39777545, 0.00043494, 181.97970850, 58517.81560260, 131.76755713, 0.05679648, 76.67261496, -0.27274174,
	1.52371243, 0.00000097, 0.09336511, 0.00009149, 1.85181869, -0.00724757, -4.56813164, 19140.29934243, -23.91744784, 0.45223625, 49.71320984, -0.26852431,
	5.20248019, -0.00002864, 0.04853590, 0.00018026, 1.29861416, -0.00322699, 34.33479152, 3034.90371757, 14.27495244, 0.18199196, 100.29282654, 0.13024619,
	9.54149883, -0.00003065, 0.05550825, -0.00032044, 2.49424102, 0.00451969, 50.07571329, 1222.11494724, 92.86136063, 0.54179478, 113.63998702, -0.25015002,
	1.00000018, -0.00000003, 0.01673163, -0.00003661, -0.00054346, -0.01337178, 100.46691572, 35999.37306329, 102.93005885, 0.31795260, -5.11260389, -0.24123856,
]
# Extra terms b, c, s, f of table 2b for the mean anomaly of Jupiter and Saturn.
const _ELEM_EXTRA := [
	0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
	-0.00012452, 0.06064060, -0.35635438, 38.35125000,
	0.00025899, -0.13434469, 0.87320147, 38.35125000,
	0.0, 0.0, 0.0, 0.0,
]


## Heliocentric ecliptic J2000 position in au of body 0..4 (Mercury..Saturn) or 5 (Earth-Moon barycentre).
static func heliocentric_j2000(body: int, t: float) -> Vector3:
	var k := body * 12
	var a: float = _ELEM[k] + _ELEM[k + 1] * t
	var e: float = _ELEM[k + 2] + _ELEM[k + 3] * t
	var inc: float = (_ELEM[k + 4] + _ELEM[k + 5] * t) * D2R
	var l: float = _ELEM[k + 6] + _ELEM[k + 7] * t
	var peri: float = _ELEM[k + 8] + _ELEM[k + 9] * t
	var node: float = _ELEM[k + 10] + _ELEM[k + 11] * t
	var m_deg := l - peri
	var j := body * 4
	var fx: float = _ELEM_EXTRA[j + 3] * t * D2R
	m_deg += _ELEM_EXTRA[j] * t * t + _ELEM_EXTRA[j + 1] * cos(fx) + _ELEM_EXTRA[j + 2] * sin(fx)
	var m := norm_pm180(m_deg) * D2R
	var ecc := m + e * sin(m)
	for i in 12:
		var de := (m - (ecc - e * sin(ecc))) / (1.0 - e * cos(ecc))
		ecc += de
		if absf(de) < 1e-12:
			break
	var xp := a * (cos(ecc) - e)
	var yp := a * sqrt(1.0 - e * e) * sin(ecc)
	var w := (peri - node) * D2R
	var o := node * D2R
	var cw := cos(w)
	var sw := sin(w)
	var co := cos(o)
	var so := sin(o)
	var ci := cos(inc)
	var si := sin(inc)
	return Vector3(
		(cw * co - sw * so * ci) * xp + (-sw * co - cw * so * ci) * yp,
		(cw * so + sw * co * ci) * xp + (-sw * so + cw * co * ci) * yp,
		sw * si * xp + cw * si * yp)


## A planet (Planet enum): ra_deg, dec_deg (of date), alt_deg, az_deg, distance_au, helio_distance_au, phase_angle_deg, magnitude.
static func planet(body: int, frame: SkyFrame) -> Dictionary:
	var earth := heliocentric_j2000(5, frame.t)
	var p := Vector3.ZERO
	var g := Vector3.ZERO
	var delta := 0.0
	var tau := 0.0
	for it in 3:   # light time
		p = heliocentric_j2000(body, frame.t - tau / 36525.0)
		g = p - earth
		delta = g.length()
		tau = delta * 0.0057755183
	var r := p.length()
	var r_earth := earth.length()
	var ecl_to_equ := r1(-23.43929111111111 * D2R)
	var q := mat_apply(ecl_to_equ, PackedFloat64Array([g.x, g.y, g.z]))
	var dv := mat_apply(frame.j2000_to_date, q)
	var sph := vec_to_sph(dv)
	var altaz := vec_to_alt_az(mat_apply(frame.date_to_horizon, dv))
	var cos_i := clampf((r * r + delta * delta - r_earth * r_earth) / (2.0 * r * delta), -1.0, 1.0)
	var i := acos(cos_i) * R2D
	var l5 := 5.0 * log(r * delta) / log(10.0)
	var mag := 0.0
	match body:
		Planet.MERCURY: mag = -0.42 + l5 + 0.0380 * i - 0.000273 * i * i + 0.000002 * i * i * i
		Planet.VENUS: mag = -4.40 + l5 + 0.0009 * i + 0.000239 * i * i - 0.00000065 * i * i * i
		Planet.MARS: mag = -1.52 + l5 + 0.016 * i
		Planet.JUPITER: mag = -9.40 + l5 + 0.005 * i
		_:
			# Saturn: ring tilt and the sun-earth longitude difference as seen from Saturn (pole J2000 at 40.589, 83.537).
			var n := sph_to_vec(40.589, 83.537)
			var h := mat_apply(ecl_to_equ, PackedFloat64Array([p.x, p.y, p.z]))
			var to_e := Vector3(-q[0], -q[1], -q[2]) / delta
			var to_s := Vector3(-h[0], -h[1], -h[2]) / r
			var nv := Vector3(n[0], n[1], n[2])
			var sin_b := absf(nv.dot(to_e))
			var uu := to_e - nv.dot(to_e) * nv
			var vv := to_s - nv.dot(to_s) * nv
			var du := acos(clampf(uu.dot(vv) / sqrt(uu.length_squared() * vv.length_squared()), -1.0, 1.0)) * R2D
			mag = -8.88 + l5 + 0.044 * du - 2.60 * sin_b + 1.25 * sin_b * sin_b
	return {"body": body, "ra_deg": sph.x, "dec_deg": sph.y, "alt_deg": altaz.x, "az_deg": altaz.y,
		"distance_au": delta, "helio_distance_au": r, "phase_angle_deg": i, "magnitude": mag}
