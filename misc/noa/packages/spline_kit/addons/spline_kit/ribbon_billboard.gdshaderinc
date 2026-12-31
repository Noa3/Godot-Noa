// Vertex part of the ribbons of the Spline Kit.
//
// A ribbon mesh stores, for every vertex, the point on the line plus a small recipe for the offset
// (see RibbonGeometry.offset in ribbon_geometry.gd, which has the same function):
//   CUSTOM0.xyz = direction of the segment before the joint, CUSTOM0.w = half width, negative on the right side
//   CUSTOM1.xyz = direction after the joint (for an end cap: the forward direction), CUSTOM1.w = position on the arc
//   UV2.x       = kind: 0 plain joint, 1 joint with rounded corners, 2 end cap
// Meshes of the flat alignments carry no CUSTOM0 and are left alone.
//
// Use it in your own ribbon shader like this:
//   #include "res://addons/spline_kit/ribbon_billboard.gdshaderinc"
//   void vertex() { ribbon_vertex(VERTEX, NORMAL, CUSTOM0, CUSTOM1, UV2.x, MODELVIEW_MATRIX, 3.0); }

vec3 ribbon_offset(vec3 view, vec4 c0, vec4 c1, float kind, float miter_limit) {
	float w = abs(c0.w);
	float sg = c0.w < 0.0 ? -1.0 : 1.0;
	vec3 t0 = c0.xyz;
	vec3 t1 = c1.xyz;
	float s = c1.w;
	vec3 b0 = sg * normalize(cross(view, t0));
	if (kind > 1.5) {
		return w * (cos(3.14159265 * s) * b0 + sin(3.14159265 * s) * t1);
	}
	vec3 b1 = sg * normalize(cross(view, t1));
	float c = dot(b0, b1);
	vec3 miter = (b0 + b1) / max(1.0 + c, 0.0001);
	float miter_length = length(miter);
	if (miter_length > miter_limit) {
		miter *= miter_limit / miter_length;
	}
	if (kind < 0.5 || dot(b0, t1) > 0.0) {
		return w * miter;
	}
	float a = acos(clamp(c, -1.0, 1.0));
	if (a < 0.0001) {
		return w * b0;
	}
	if (a > 3.1405) {
		return w * (cos(3.14159265 * s) * b0 + sin(3.14159265 * s) * t0);
	}
	return w * (sin((1.0 - s) * a) * b0 + sin(s * a) * b1) / sin(a);
}

void ribbon_vertex(inout vec3 vertex, inout vec3 normal, vec4 c0, vec4 c1, float kind, mat4 modelview, float miter_limit) {
	if (dot(c0.xyz, c0.xyz) > 0.0) {
		vec3 camera = (inverse(modelview) * vec4(0.0, 0.0, 0.0, 1.0)).xyz;
		vec3 view = vertex - camera;
		vertex += ribbon_offset(view, c0, c1, kind, miter_limit);
		normal = -normalize(view);
	}
}


// The vertex colour is what the developer typed as a Color (sRGB). Forward+ and Mobile do their maths in linear light and
// encode at the end, so the colour has to be decoded first; Compatibility shows unshaded colours as they are.
vec4 ribbon_vertex_color(vec4 c) {
	if (CURRENT_RENDERER != RENDERER_COMPATIBILITY) {
		c.rgb = mix(pow((c.rgb + vec3(0.055)) * (1.0 / 1.055), vec3(2.4)), c.rgb * (1.0 / 12.92), lessThan(c.rgb, vec3(0.04045)));
	}
	return c;
}
