// LOD Kit: crossfade helpers shared by every layer of a LOD chain.
//
// A band is vec4(in_start, in_end, out_start, out_end) in metres for a 25 m reference object: the
// layer fades in over in_start..in_end and out over out_start..out_end (0 = never). Distances scale
// with the object height (projected-size LOD: a 3 m hazel switches four times closer than a 30 m fir),
// clamped so tiny shrubs still keep their detail for a few metres. Adjacent layers use the same band
// edges, so the pixels one layer keeps are exactly the ones the next layer does not: the screen-door
// dither (lod_dither) hands every pixel to exactly one layer, no double object and no hole.
//
// lod_camera is the camera the distance is measured from. LodForest (or LodGlobals.set_camera) sets
// it every frame; it is a global shader parameter, so all layers use the same value, also in shadow
// passes, where the engine's own camera position would be the light's.
//
// CPU twins of these functions: impostor_math.gd.

#ifndef LOD_FADE_GLSL
#define LOD_FADE_GLSL

global uniform vec3 lod_camera;

const float LOD_REF_HEIGHT = 25.0;

vec4 lod_band_for_height(vec4 band, float height) {
	float k = clamp(height / LOD_REF_HEIGHT, 0.35, 1.6);
	return vec4(band.xy * k, band.z > 0.0 ? band.zw * k : vec2(0.0));
}

// Horizontal distance from lod_camera to a world position.
float lod_distance(vec3 world_position) {
	return length(world_position.xz - lod_camera.xz);
}

// Does this layer draw the pixel with dither value t at distance d? A layer fading in takes the
// pixels t >= 1 - vin, a layer fading out keeps t < vout. Where two layers meet, the outgoing vout is
// exactly 1 - vin of the incoming one, so every pixel belongs to exactly one layer.
bool lod_keep(vec4 band, float d, float t) {
	float vin = band.y > 0.0 ? smoothstep(band.x, band.y, d) : 1.0;
	float vout = band.w > 0.0 ? 1.0 - smoothstep(band.z, band.w, d) : 1.0;
	return t >= 1.0 - vin && t < vout;
}

// Interleaved gradient noise: a stable per-pixel threshold in [0,1).
float lod_dither(vec2 frag) {
	return fract(52.9829189 * fract(dot(floor(frag), vec2(0.06711056, 0.00583715))));
}

#endif
