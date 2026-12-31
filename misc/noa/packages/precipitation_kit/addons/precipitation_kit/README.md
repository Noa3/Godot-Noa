# Precipitation Kit

Rain and snowfall that cost almost nothing, plus the small models around them. GDScript and shaders only, no C#, no textures, runs in Forward+, Mobile and Compatibility.

- **A volume around the camera, nowhere else.** `Precipitation` is a node with two `GPUParticles3D` in a box (12 m radius, 14 m high) that follows the camera. The cost does not depend on the size of the world. Defaults are a few thousand rain drops and about two thousand flakes at full intensity; intensity scales how many are drawn. Drops stay where they are in the world when the camera moves (rain does not stick to the lens).
- **Not visible as particles.** Drops fade out at the edge of the volume and right in front of the eyes, so you never see a drop appear or a streak across the lens. Rain is a faint, thin streak (a motion-blurred drop), snow a soft disk that faces the camera and sways.
- **Wind.** `wind` (m/s, x/z) leans the rain and drifts the snow. With the Wind Kit: `precipitation.wind = WindGlobals.flow_at(Vector2(camera.x, camera.z))`.
- **What has fallen.** `PrecipitationState` (also `precipitation.state`) turns rain and snow into ground `wetness` and `snow_cover` (0 to 1): rain soaks the ground, it dries slowly, snow settles in the cold and melts when it is warm, faster in rain.
- **The weather module is optional.** Assign a `SurfaceWeather` node to `surface_weather` and its `wetness` and `snow` follow `state`; assign a `CloudLayer` to `cloud_layer` and its `weather_boost` follows the rain and snow intensity. Without them the node works alone.
- **Snow line.** `SnowLine.for_day_of_year()` (season curve between a summer and a winter height), `SnowLine.from_temperature()` (freezing level minus a margin), `SnowLine.amount()` (how much of the ground at a height is covered, with slope and shaded side) and `SnowLine.apply_to_material()` which sets `snow_line` of the Terrain Layers material.
- **Weather schedule.** `WeatherSchedule.sample(seconds)` is a pure function of the time and a seed: the same time gives the same weather (clear, overcast, rain, snow, temperature, cloud cover, snow line), so nothing has to be saved and skipping time reproduces it.

## Install

Pick **Precipitation Kit** in the package manager (installs to `res://addons/precipitation_kit`, nothing to enable), then:

```gdscript
var precipitation := Precipitation.new()
add_child(precipitation)
precipitation.surface_weather = $SurfaceWeather        # optional
precipitation.cloud_layer = $CloudLayer                # optional
precipitation.set_weather(0.7, 0.0, 20.0)              # heavy rain, eased in over 20 s

# or let the schedule decide, once per second or so:
var w := schedule.sample(game_seconds)
precipitation.temperature_c = w.temperature_c
precipitation.set_weather(w.rain, w.snow, 30.0)
SnowLine.apply_to_material(terrain_material, w.snow_line_m)
```

Run `addons/precipitation_kit/demo/precipitation_demo.tscn`: `1` clear, `2` rain, `3` heavy rain, `4` snow, `T` an hour per second under the schedule.

## Settings

`radius`, `height` of the volume; `max_rain_particles`, `max_snow_particles` (what full intensity shows); `rain_speed`, `snow_speed`; `rain_color`, `snow_color`; `temperature_c` for the snow cover model. Lower the particle counts if you want it even cheaper: with `radius` 12 m the defaults already cover the view densely.

## Notes

- The shaders are unshaded and use no screen texture, so there is nothing to convert between colour spaces; colours are `source_color`. The render check (`tests/render_check.tscn`) passes in Forward+, Mobile and Compatibility; exact colour parity in Compatibility needs a look on the fork build.
- Particles are not lit and not fogged: in thick fog the streaks should be a bit darker (`rain_color`).
- The numbers of `WeatherSchedule` and `PrecipitationState` are plausible, not measured. Change them for your world.
