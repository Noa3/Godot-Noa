shader_type spatial;
// Draws the liquid of a FluidVolume3D: a ray is marched through the density field the simulation writes
// (a 3D texture), the surface is where the density crosses 0.5. Lights, reflections and the sky are applied by the
// engine's own lighting (the shader only sets the surface); the picture behind the liquid is bent and tinted by the
// thickness of the liquid (Beer-Lambert), foam is added where the liquid moves fast.
render_mode cull_front, depth_draw_always, shadows_disabled;

uniform sampler3D field : filter_linear, repeat_disable;
uniform sampler2D screen_tex : hint_screen_texture, filter_linear_mipmap, repeat_disable;
uniform vec3 domain_min;
uniform vec3 domain_size = vec3(2.0);
uniform float voxel = 0.02;
uniform int max_steps = 72;
uniform float iso = 0.5;
uniform vec4 color : source_color = vec4(0.3, 0.62, 0.85, 1.0);
uniform vec4 deep_color : source_color = vec4(0.02, 0.1, 0.22, 1.0);
uniform float absorption = 6.0;
uniform float refraction = 0.25;
uniform float roughness = 0.04;
uniform float foam = 0.4;
uniform float opacity = 0.0;
uniform vec3 glow = vec3(0.0);

float dens(vec3 p) {
	vec3 uv = (p - domain_min) / domain_size;
	if (any(lessThan(uv, vec3(0.0))) || any(greaterThan(uv, vec3(1.0)))) {
		return 0.0;
	}
	return textureLod(field, uv, 0.0).r;
}

vec3 dens_normal(vec3 p) {
	float e = voxel * 1.0;
	vec3 g = vec3(
			dens(p + vec3(e, 0, 0)) - dens(p - vec3(e, 0, 0)),
			dens(p + vec3(0, e, 0)) - dens(p - vec3(0, e, 0)),
			dens(p + vec3(0, 0, e)) - dens(p - vec3(0, 0, e)));
	float l = length(g);
	return l > 1e-5 ? -g / l : vec3(0.0, 1.0, 0.0);
}

float hash12(vec2 p) {
	vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	return fract((p3.x + p3.y) * p3.z);
}

void fragment() {
	vec3 ro = INV_VIEW_MATRIX[3].xyz;
	vec3 rd = normalize((INV_VIEW_MATRIX * vec4(normalize(VERTEX), 0.0)).xyz);
	// Ray against the box of the domain.
	vec3 inv = 1.0 / rd;
	vec3 t0v = (domain_min - ro) * inv;
	vec3 t1v = (domain_min + domain_size - ro) * inv;
	vec3 tmin = min(t0v, t1v);
	vec3 tmax = max(t0v, t1v);
	float tn = max(max(tmin.x, max(tmin.y, tmin.z)), 0.0);
	float tf = min(tmax.x, min(tmax.y, tmax.z));
	if (tf <= tn) {
		discard;
	}
	float step_len = max(voxel * 0.8, length(domain_size) / float(max_steps));
	float t = tn + step_len * hash12(FRAGCOORD.xy);
	bool hit = false;
	float prev_t = t;
	for (int i = 0; i < 512; i++) {
		if (i >= max_steps || t > tf) {
			break;
		}
		float d = dens(ro + rd * t);
		if (d > iso) {
			hit = true;
			break;
		}
		prev_t = t;
		t += step_len;
	}
	if (!hit) {
		discard;
	}
	// Refine the hit between the last empty and the first filled sample.
	float lo = prev_t;
	float hi = t;
	for (int k = 0; k < 6; k++) {
		float mid = 0.5 * (lo + hi);
		if (dens(ro + rd * mid) > iso) {
			hi = mid;
		} else {
			lo = mid;
		}
	}
	vec3 hp = ro + rd * hi;
	vec3 n = dens_normal(hp);
	if (dot(n, rd) > 0.0) {
		n = -n;
	}
	// Thickness behind the surface along the ray.
	float thick = 0.0;
	{
		float tt = hi;
		float st = voxel * 1.5;
		for (int k = 0; k < 40; k++) {
			tt += st;
			if (tt > tf || dens(ro + rd * tt) < iso) {
				break;
			}
			thick += st;
		}
	}
	float speed = textureLod(field, (hp - domain_min) / domain_size, 0.0).g;
	vec3 nv = normalize((VIEW_MATRIX * vec4(n, 0.0)).xyz);
	float fres = 0.02 + 0.98 * pow(1.0 - clamp(dot(nv, -normalize(VERTEX)), 0.0, 1.0), 5.0);
	vec2 uv = SCREEN_UV + nv.xy * refraction * 0.08 * clamp(0.3 + thick * 4.0, 0.0, 1.0);
	vec3 behind = textureLod(screen_tex, uv, 0.0).rgb;
	vec3 coef = absorption * (vec3(1.0) - color.rgb) + vec3(0.02);
	vec3 transmitted = behind * exp(-thick * coef) + deep_color.rgb * (1.0 - exp(-thick * absorption * 0.5));
	float foam_amount = foam * smoothstep(0.8, 2.5, speed);
	ALBEDO = mix(vec3(0.0), color.rgb, opacity) + vec3(foam_amount);
	EMISSION = transmitted * (1.0 - opacity) * (1.0 - fres) * (1.0 - foam_amount) + glow;
	ROUGHNESS = mix(roughness, 0.6, foam_amount);
	SPECULAR = 0.5;
	METALLIC = 0.0;
	NORMAL = nv;
	vec4 clip = PROJECTION_MATRIX * (VIEW_MATRIX * vec4(hp, 1.0));
	DEPTH = clip.z / clip.w;
}
