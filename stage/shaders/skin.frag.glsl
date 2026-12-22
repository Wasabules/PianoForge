// SPDX-License-Identifier: AGPL-3.0-or-later
// Skin: what lies under it goes red where the blood is near (joints, fingertips, nails), blue over a vein; the light
// enters it and comes out a little further, so that its shade begins red; a thin film of oil on it shines, broken by
// its grain. The creases of the joints and the nails are drawn from where the point is on its finger.
in vec3 world, n, own;
in vec4 on;
in vec3 near, through;
in vec3 open;
uniform sampler2D notesPicture;
uniform sampler3D cloud;
uniform int which;
uniform int mirror;
out vec4 colour;

vec4 noise(vec3 p) { return textureLod(cloud, p, 0.0); }

// From the fairest to the darkest, evenly.
vec3 skinOf(float t)
{
	const vec3 all[6] = vec3[6](vec3(0.66, 0.44, 0.345), vec3(0.56, 0.345, 0.245), vec3(0.43, 0.240, 0.150), vec3(0.285, 0.142, 0.080), vec3(0.150, 0.070, 0.040), vec3(0.070, 0.034, 0.022));
	float x = clamp(t, 0.0, 1.0) * 5.0;
	int i = min(int(x), 4);
	return mix(all[i], all[i + 1], x - float(i));
}

float fold(float x, float wide) { return exp(-sq(x / wide)); }

void main()
{
	float there = hands[which].tint.w, tone = mood.z;
	vec3 v = normalize(world - eye.xyz), m = normalize(n), smooth_ = m;
	float pixel = max(length(dFdx(own)), length(dFdy(own))); // in keys
	vec4 a = noise(own * 0.17 + 0.2), b = noise(own * 0.61), c = noise(own * 2.3);
	bool finger = on.x > 0.0;
	float back = smoothstep(-0.25, 0.45, on.y);

	// The height of the skin: folds at the joints, veins and grain.
	float high = 0.0, folds = 0.0;
	float bend_ = 0.10 * (b.r - 0.5) + 0.05 * (c.g - 0.5);
	for (int j = 1; j <= 2; j++) {
		float x = on.x - float(j) + bend_, size = j == 1 ? 1.0 : 0.7;
		float over = fold(x, 0.030) + 0.8 * fold(x - 0.085, 0.022) + 0.8 * fold(x + 0.085, 0.022) + 0.45 * fold(x - 0.16, 0.020) + 0.45 * fold(x + 0.16, 0.020);
		float under = 1.2 * fold(x - 0.05, 0.028) + 0.6 * fold(x + 0.06, 0.020);
		folds += mix(under, over * size * (0.55 + 0.9 * b.a), back) * step(0.35, on.x);
	}
	folds += (1.0 - back) * fold(on.x - 0.28 + bend_, 0.035) * step(0.02, on.x);
	folds *= 1.0 - smoothstep(0.03, 0.16, pixel);
	high -= 0.020 * folds;
	float vein = 0.7 * fold(noise(vec3(own.x * 0.30 + 0.03 * b.r, 0.35, own.z * 0.045)).r - 0.5, 0.055) * back * (1.0 - smoothstep(-0.55, -0.10, on.x)) * smoothstep(9.0, 4.0, own.z);
	high += 0.013 * vein;
	float grain = 1.0 - smoothstep(0.010, 0.040, pixel);
	high += grain * (0.0045 * (noise(own * 6.1).g - 0.5) + 0.0035 * (noise(own * vec3(9.0, 9.0, 5.0)).r - 0.5)) + 0.010 * (c.b - 0.5) * (1.0 - smoothstep(0.04, 0.12, pixel));

	// Its nail: a plate, its moon, its free edge.
	vec2 at = on.zw;
	float shape = pow(pow(abs(at.x), 3.2) + pow(abs(at.y), at.y < 0.0 ? 2.4 : 3.4), at.y < 0.0 ? 1.0 / 2.7 : 1.0 / 3.3), soft = clamp(pixel * 5.0, 0.02, 0.4);
	float nail = finger && on.x > 1.6 ? 1.0 - smoothstep(1.0 - soft, 1.0 + soft, shape) : 0.0;
	float groove = finger && on.x > 1.6 ? fold(shape - 1.04, 0.07 + soft * 0.5) * (at.y < 0.75 ? 1.0 : 0.3) : 0.0;
	high = mix(high, 0.012, nail) - 0.016 * groove;

	{ // the normal, turned by how the height changes from a pixel to the next (Mikkelsen)
		vec3 px = dFdx(world), py = dFdy(world), r1 = cross(py, m), r2 = cross(m, px);
		float det = dot(px, r1), hx = dFdx(high), hy = dFdy(high);
		vec3 turned_ = abs(det) * m - sign(det) * (hx * r1 + hy * r2);
		float l = length(turned_);
		if (l > 1e-12) m = normalize(mix(m, turned_ / l, 0.85));
	}
	if (dot(m, v) > 0.0) m = normalize(m - v * dot(m, v) * 1.05);

	// Its colour.
	vec3 albedo = skinOf(tone);
	float fair = 1.0 - smoothstep(0.35, 0.95, tone);
	albedo = mix(albedo, mix(skinOf(tone * 0.55), vec3(0.62, 0.36, 0.28), 0.35), 1.0 - back); // the palm's side is paler, and pinker
	float joint = finger ? exp(-sq((on.x - 1.0) / 0.20)) + 0.8 * exp(-sq((on.x - 2.0) / 0.16)) : exp(-sq((on.x + 0.02) / 0.10)) * 0.6;
	float blood = clamp(0.75 * joint * back + 0.9 * smoothstep(2.35, 3.1, on.x) + 0.35 * (a.g - 0.45) + 0.25 * (b.b - 0.5), 0.0, 1.0);
	albedo *= mix(vec3(1.0), mix(vec3(0.92, 0.78, 0.74), vec3(1.06, 0.76, 0.70), fair), blood * 0.75);
	albedo *= mix(vec3(1.0), vec3(0.80, 0.90, 0.98), vein * 0.45 * fair);
	albedo *= 1.0 - 0.16 * (c.r - 0.5) * grain - 0.18 * (b.g - 0.5);
	albedo *= 1.0 - (0.22 + 0.20 * (1.0 - fair)) * clamp(folds, 0.0, 1.0);
	albedo *= 1.0 - 0.35 * groove;
	if (nail > 0.0) {
		vec3 bed = mix(albedo * vec3(1.18, 1.02, 1.02), vec3(0.70, 0.42, 0.36), 0.35 + 0.30 * fair);
		float moon = 1.0 - smoothstep(0.80, 1.0, length(vec2(at.x * 0.80, (at.y + 1.05) * 1.7))), edge = smoothstep(0.66 + 0.10 * at.x * at.x, 0.76 + 0.10 * at.x * at.x, at.y);
		bed = mix(bed, vec3(0.74, 0.58, 0.52), moon * 0.45);
		bed = mix(bed, vec3(0.78, 0.71, 0.62), edge * 0.85);
		albedo = mix(albedo, bed * (0.97 + 0.05 * sin(at.x * 34.0)), nail);
	}

	// The light: the keys' own lamp, a little warmer, gone round and red at the edge of the shade; the room; the keys' white
	// from below; the notes.
	vec3 lampWay = normalize(vec3(-0.30, 1.0, 0.42)), reach_ = mix(vec3(0.36, 0.15, 0.09), vec3(0.05), nail);
	vec3 lamp = max((dot(mix(m, smooth_, vec3(0.6).x), lampWay) + reach_) / (1.0 + reach_), 0.0);
	float dark = open.y;
	vec3 shaded = vec3(pow(dark, 0.70), dark, pow(dark, 1.12));
	vec3 light = vec3(1.10, 1.0, 0.92) * 0.36 * lamp * shaded;
	light += (vec3(0.060, 0.066, 0.080) * (0.55 + 0.45 * m.y) + vec3(0.070, 0.060, 0.055) * max(-m.y, 0.0)) * open.x;
	light *= mix(vec3(1.0), vec3(1.12, 0.94, 0.90), 1.0 - open.x);
	light += near * 1.5;
	vec3 tint = hands[which].tint.rgb;
	light += pulse.rgb * 0.10 * max(-m.z, 0.0) + tint * open.z * (0.25 + 0.55 * max(-m.y, 0.0)) * look.w;
	vec3 c_ = albedo * light;
	c_ += through * vec3(0.75, 0.16, 0.07) * smoothstep(0.4, 2.6, on.x) * 0.55 * (0.35 + 0.65 * fair); // a finger before a note, lit red
	c_ += tint * vec3(1.0, 0.45, 0.35) * open.z * 0.05 * look.w;

	if (mood.x > 9.5) { // drawn, as on a cel: two tones and a line
		float t = smoothstep(0.42, 0.47, max((dot(smooth_, lampWay) + 0.15) / 1.15, 0.0) * dark);
		vec3 flat_ = mix(albedo, skinOf(tone), 0.35);
		c_ = flat_ * mix(vec3(0.20, 0.155, 0.20), vec3(0.47, 0.45, 0.43), t) + albedo * near * 0.9 + tint * open.z * 0.10 * look.w;
		c_ += flat_ * 0.25 * smoothstep(0.955, 0.97, dot(smooth_, lampWay)) * dark;
		c_ *= 1.0 - 0.45 * clamp(folds * 0.45 + groove, 0.0, 1.0);
		c_ = mix(c_, flat_ * vec3(0.10, 0.06, 0.07), smoothstep(0.38, 0.24, -dot(smooth_, v)) * 0.9);
	} else {
		float f = fresnel(-dot(v, m), mix(0.028, 0.045, nail)), wet = mix(0.55 + 0.35 * a.b, 1.0, nail);
		vec3 r = reflect(v, m);
		vec3 seen = mirrored(notesPicture, world, r, mix(0.55, 0.16, nail));
		c_ += seen * min(f, 0.35) * wet * (0.25 + 0.75 * open.x) * mix(0.75, 1.0, nail);
		// the lamp in the oil, wide
		vec3 h = normalize(lampWay - v);
		float d = max(dot(m, h), 0.0);
		c_ += vec3(1.05, 1.0, 0.95) * dark * lamp.g * (0.055 * pow(d, 18.0) + 0.050 * pow(d, 70.0) * (0.6 + 0.8 * c.a) + nail * 0.28 * pow(d, 160.0)) * (0.8 + 0.2 * fair);
	}
	colour = vec4(c_ * there, there);
}
