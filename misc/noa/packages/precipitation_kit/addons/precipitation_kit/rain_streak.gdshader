shader_type spatial;
// A raindrop seen as a thin streak (motion blur of a 2 to 4 mm drop). Drops are faint, never a colour of their own:
// the streak takes the colour given by the node (light grey-blue by default) and fades out
//  - right in front of the eyes (a drop 20 cm from the lens would be a white bar),
//  - towards the edge of the rain volume, where the volume ends and drops would otherwise pop into view,
//  - along its length, so the ends are soft.
render_mode unshaded, blend_mix, depth_draw_never, cull_disabled, shadows_disabled, fog_disabled;

uniform vec4 streak_color : source_color = vec4(0.78, 0.84, 0.92, 1.0);
uniform float strength : hint_range(0.0, 1.0) = 0.32;
uniform float half_length = 0.35;
uniform float near_start = 1.4;
uniform float near_end = 4.0;
uniform float fade_start = 8.0;    // m: the volume's radius sets these two
uniform float fade_end = 14.0;

varying float dist;
varying float along;

void vertex() {
	dist = length((MODELVIEW_MATRIX * vec4(VERTEX, 1.0)).xyz);
	along = VERTEX.y / half_length;
}

void fragment() {
	float near = smoothstep(near_start, near_end, dist);
	float far = 1.0 - smoothstep(fade_start, fade_end, dist);
	ALBEDO = streak_color.rgb;
	ALPHA = strength * near * far * (1.0 - along * along) * COLOR.a;
}
