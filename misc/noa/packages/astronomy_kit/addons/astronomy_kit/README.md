# Astronomy Kit

The real sky of any place and any time, for the sky you already have. GDScript and shaders only, no C#, no textures, runs in Forward+, Mobile and Compatibility.

`SkyAstronomy` does not draw a sky of its own. It drives what is there:

- **The sun.** The first `DirectionalLight3D` of the scene is turned to where the sun is, with its energy faded over the horizon. `AtmosphereSkyMaterial` (and any sky that follows its light) then shows the right dawn, noon and dusk for that date and place. The Atmosphere module's own `apply_to_light()` can still tint the light.
- **The stars.** The night sky of the sky material (`night_sky` of `AtmosphereSkyMaterial`, the panorama of a `PanoramaSkyMaterial`) is filled with the 8404 stars of the Yale Bright Star Catalogue up to magnitude 6.5, with their colours, turned to the sidereal time of the place. The picture is redrawn on the GPU only when the sky has turned by 0.01 degree (about every 2.4 seconds of sky time). The star texture is also available as `star_texture` for any other sky.
- **The moon.** A disc with the true phase and the true tilt of the bright side (both from the real directions of sun and moon), stylised maria, no photo. An optional second light (`moon_light`) gives moonlight, weaker with the phase and low in the sky, off by day.
- **The five bright planets** as small points with their magnitude, faded in daylight.
- **Times of the day.** `AstroCalc.sun_crossing_hours()` finds sunrise, sunset and the civil, nautical and astronomical twilights for any day and place; `equation_of_time_minutes()` and `refraction_deg()` are there too.

## Install

Pick **Astronomy Kit** in the package manager (installs to `res://addons/astronomy_kit`, nothing to enable), then:

```gdscript
var sky := SkyAstronomy.new()
sky.latitude_deg = 47.0
sky.longitude_deg = 8.3
sky.set_utc(2026, 6, 21, 4, 30, 0.0)    # or sky.set_local_solar_time(6.0)
sky.time_scale = 600.0                  # ten sky minutes per real second; 0 stops the time
add_child(sky)                          # finds the sun light and the WorldEnvironment by itself
```

Set `sun_light`, `moon_light`, `world_environment` and `camera` yourself if the automatic choice (first directional light, first WorldEnvironment, current camera) is not what you want. The moon light has to come after the sun light in the scene tree, because the sky takes the first directional light as the sun. `north_offset_deg` turns the world: with 0, north is -Z and east is +X.

`get_sun_direction()`, `get_moon_direction()`, `get_sun_altitude()`, `sun_state`, `moon_state` and `planet_states` give the numbers for gameplay and a clock; the signal `sky_updated` comes after each update.

Run `addons/astronomy_kit/demo/astronomy_demo.tscn`: four compass markers on a plain under the sky of 47 N, 8.3 E. Keys `1` to `5` jump to sunrise, noon, sunset, midnight and a moon night, `space` lets time run (an hour per second), `+`/`-` change the speed, the arrow keys turn the camera.

## Accuracy

Sun about 0.01 degree, moon about 0.01 to 0.05 degree, planets about 0.1 degree, stars as the catalogue (positions to a fraction of an arcsecond at J2000; the proper motion is applied when the star picture is made). The tests check the code against the worked examples of Meeus (sun, moon, Venus, sidereal time, calendar), against known phases of the moon in January 2024, day lengths and the pole star.

The engine's own panorama mapping, which puts the stars in the sky, is not exact: measured on stock Godot 4.8 it places a point up to half a degree away from where the exact formula says. The moon and the planets are separate objects at the exact positions. Nobody can see a half degree against the stars alone, but a bright star right next to the moon is not exactly where it should be.

## Settings

`latitude_deg`, `longitude_deg`, `height_m`, `julian_day`, `time_scale`, `refraction` (lifts the sun, moon and planets by the refraction of the air), `sun_energy`, `moon_energy`, `show_stars`, `star_texture_width` (2048 for mobile, 4096 default, 8192 sharpest; the picture costs a quarter of that width squared times three bytes and the same again for the GPU texture), `star_gain`, `show_moon`, `moon_scale` (1 is true to life, half a degree), `moon_brightness`, `show_planets`.

## Notes

- Dates are proleptic Gregorian by default. For the Julian calendar pass `julian_calendar = true` to `AstroCalc.julian_day()`. The delta T polynomials reach from 500 BC far into the future, and the stars from the catalogue are moved by their proper motion to the date.
- The Julian Day is UT. The "local solar time" of `set_local_solar_time()` is mean solar time of the longitude, not a time zone.
- The moon and planet quads sit at 85 percent of the far plane of the camera and are normal transparent objects: terrain in front of them hides them, fog does not touch them.
- The stars of the Atmosphere module's night texture are shown only when the sun is below the horizon, as that module decides. With a `ProceduralSkyMaterial`, which has no night texture, the stars are not shown (the sun, moon and planets are).
