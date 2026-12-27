shader_type spatial;
render_mode cull_back, specular_schlick_ggx;

varying highp vec3 v_loc;
varying highp vec4 v_tint;
varying highp vec4 v_cust;

void vertex() {
	// plated silhouette: each ring bulges in the middle and pinches at the joints
	highp float zr = clamp(abs(VERTEX.z), 0.0, 1.0);
	highp float ridge_v = 0.5 + 0.5 * cos(VERTEX.z * 3.14159);
	highp float crease_v = smoothstep(0.35, 0.98, zr);
	VERTEX.xy *= 0.86 + 0.22 * ridge_v - 0.2 * crease_v;
	v_loc = VERTEX;
	v_tint = COLOR;
	v_cust = INSTANCE_CUSTOM;
}

// Skin height: deep creases between rings, a ridge along each ring and a
// field of rounded scales on top of that.
highp float skin_h(highp vec3 l, highp float seg, out highp float crease_out, out highp float scale_out) {
	highp float crease = smoothstep(0.35, 0.98, abs(l.z));
	highp float ang = atan(l.x, l.y);
	highp float ridge = 0.5 + 0.5 * cos(l.z * 3.14159);
	// fine wrinkles that wrap around the body and run along it
	highp float wr = sin(ang * 22.0 + seg * 1.3) * sin(l.z * 11.0 + seg * 2.0);
	highp float fine = 0.5 + 0.5 * sin(l.z * 46.0 + sin(ang * 9.0) * 1.2);
	crease_out = crease;
	scale_out = 0.5 + 0.5 * wr;
	return ridge * 1.3 + wr * 0.05 + fine * 0.06 - crease * 1.8;
}

void fragment() {
	highp float crease;
	highp float scale;
	highp float h = skin_h(v_loc, v_cust.x, crease, scale);
	// bump from screen-space derivatives of the height
	highp vec3 dpdx = dFdx(VERTEX);
	highp vec3 dpdy = dFdy(VERTEX);
	highp float dhdx = dFdx(h);
	highp float dhdy = dFdy(h);
	highp vec3 r1 = cross(dpdy, NORMAL);
	highp vec3 r2 = cross(NORMAL, dpdx);
	highp float det = dot(dpdx, r1);
	highp vec3 grad = sign(det) * (dhdx * r1 + dhdy * r2);
	NORMAL = normalize(abs(det) * NORMAL - 0.2 * grad);

	highp float belly = smoothstep(-0.05, -0.8, v_loc.y);
	highp float back = smoothstep(0.25, 0.95, v_loc.y);
	highp vec3 col = v_tint.rgb;
	// ridge highlights, dark grooves, scale tips a bit lighter
	col *= 1.0 - 0.55 * crease;
	col *= 0.95 + 0.08 * scale;
	col = mix(col, col * vec3(1.15, 1.05, 0.9) + vec3(0.03), back * 0.4);
	// dorsal band of darker plates
	col = mix(col, col * vec3(0.62, 0.5, 0.42), smoothstep(0.45, 1.0, v_loc.y) * 0.6);
	// pale underside dusted with sand
	col = mix(col, vec3(0.78, 0.56, 0.36), belly * 0.55);
	ALBEDO = col * 0.66;
	ROUGHNESS = mix(0.55, 0.85, crease);
	SPECULAR = 0.35;
	RIM = 0.4;
	RIM_TINT = 0.6;
	EMISSION = vec3(1.0, 0.42, 0.14) * crease * 0.07 * v_tint.a;
}
