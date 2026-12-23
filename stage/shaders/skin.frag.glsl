// SPDX-License-Identifier: AGPL-3.0-or-later
// Skin: what lies under it goes red where the blood is near (joints, fingertips, nails), blue over a vein; the light
// enters it and comes out a little further, so that its shade begins red; the film of oil on it shines, dull for the
// most of it and a little wet. The creases of the joints and the nails are drawn from where the point is on its finger,
// the tendons and the veins from where it is on the back of the hand.
in vec3 world, n, own;
in vec4 on;
in vec3 near, through;
in vec3 open;
in float bent, slender;
flat in vec4 raised;
uniform sampler2D notesPicture;
uniform sampler3D cloud;
uniform int which;
uniform int mirror;
out vec4 colour;

vec4 noise(vec3 p) { return textureLod(cloud, p, 0.0); }

// The veins of the back of a hand: one from between each two knuckles, to an arch, and from it one on either side of the wrist.
const vec4 kVeins[14] = vec4[14](
	vec4(-0.46, 0.30, -0.44, 1.05), vec4(-0.44, 1.05, -0.18, 1.80), vec4(0.42, 0.25, 0.30, 0.95), vec4(0.30, 0.95, 0.42, 1.62),
	vec4(1.25, 0.40, 1.22, 1.10), vec4(1.22, 1.10, 1.00, 1.85), vec4(-0.18, 1.80, 0.42, 1.62), vec4(0.42, 1.62, 1.00, 1.85),
	vec4(-0.18, 1.80, -0.34, 2.75), vec4(-0.34, 2.75, -0.10, 3.80), vec4(-0.10, 3.80, -0.40, 5.60), vec4(-0.40, 5.60, -0.30, 8.50),
	vec4(1.00, 1.85, 1.16, 2.80), vec4(1.16, 2.80, 0.92, 4.40));

float fold(float x, float wide) { return exp(-sq(x / wide)); }
// The same as a pixel sees it that is not small beside it: wider, and as much fainter (a line thinner than a pixel is a dotted one).
float thin(float x, float wide, float pixel) { float seen = sqrt(wide * wide + pixel * pixel); return wide / seen * exp(-sq(x / seen)); }

// What a film of oil sends back of a light, by how rough it is (GGX).
float shine(float nh, float nl, float nv, float rough)
{
	float a = rough * rough, d = nh * nh * (a * a - 1.0) + 1.0;
	return nl * a * a / (3.1416 * d * d) * 0.5 / max(mix(2.0 * nl * nv, nl + nv, a), 0.05);
}

void main()
{
	float there = hands[which].tint.w, tone = mood.z;
	vec3 v = normalize(world - eye.xyz), m = normalize(n), smooth_ = m;
	float pixel = max(length(dFdx(own)), length(dFdy(own))); // in keys
	vec4 a = noise(own * 0.17 + 0.2), b = noise(own * 0.61), c = noise(own * 2.3);
	bool finger = on.x > 0.0;
	float back = smoothstep(-0.25, 0.45, on.y);

	// The height of the skin: folds at the joints, drawn flat as they bend...
	float high = 0.0, folds = 0.0;
	float bend_ = 0.10 * (b.r - 0.5) + 0.05 * (c.g - 0.5), slack = 1.0 - 0.75 * smoothstep(0.10, 0.60, bent);
	for (int j = 1; j <= 2; j++) {
		float x = on.x - float(j) + bend_, size = (j == 1 ? 1.0 : 0.7) * slack;
		float over = thin(x, 0.030, pixel) + 0.8 * thin(x - 0.085, 0.022, pixel) + 0.8 * thin(x + 0.085, 0.022, pixel) + 0.45 * thin(x - 0.16, 0.020, pixel) + 0.45 * thin(x + 0.16, 0.020, pixel);
		float under = 0.8 * thin(x - 0.05, 0.036, pixel) + 0.4 * thin(x + 0.06, 0.028, pixel);
		folds += mix(under, over * size * (0.55 + 0.9 * b.a), back) * step(0.35, on.x);
	}
	folds += (1.0 - back) * 0.7 * thin(on.x - 0.28 + bend_, 0.040, pixel) * step(0.02, on.x);
	folds *= 1.0 - smoothstep(0.012, 0.075, pixel);
	high -= 0.018 * folds;
	// ...the tendons, from the wrist to each knuckle, taut as a finger goes up; the veins between them...
	const vec2 kKnuckles[4] = vec2[4](vec2(-0.92, 0.02), vec2(0.0, -0.04), vec2(0.84, -0.06), vec2(1.67, 0.21)), kWrist[4] = vec2[4](vec2(0.28, 3.9), vec2(0.43, 3.9), vec2(0.60, 3.9), vec2(0.75, 3.9));
	float tendons = 0.0, knuckles = 0.0, upper = back * smoothstep(-0.30, 0.25, own.z) * smoothstep(-1.45, -0.95, own.x);
	for (int f = 0; f < 4; f++) {
		vec2 along = kKnuckles[f] - kWrist[f], from = own.xz - kWrist[f];
		float t = dot(from, along) / dot(along, along), aside = length(from - along * clamp(t, 0.0, 1.0));
		tendons += fold(aside, 0.175) * smoothstep(0.20, 0.90, t) * smoothstep(1.10, 0.84, t) * (0.12 + 0.88 * raised[f]);
		knuckles += exp(-dot(own.xz - kKnuckles[f], own.xz - kKnuckles[f]) / 0.14);
	}
	high += 0.015 * tendons * back;
	float vein = 0.0;
	if (upper > 0.0 && own.z < 9.0) {
		vec2 here = own.xz + 0.36 * (a.rb - 0.5) + 0.05 * (b.ra - 0.5);
		float d = 9.0;
		for (int i = 0; i < 14; i++) {
			vec2 along = kVeins[i].zw - kVeins[i].xy, from = here - kVeins[i].xy;
			d = min(d, length(from - along * clamp(dot(from, along) / dot(along, along), 0.0, 1.0)));
		}
		vein = fold(d, 0.105) * upper * (0.30 + 0.70 * smoothstep(0.35, 0.65, a.a)) * smoothstep(0.30, 0.75, own.z) * smoothstep(8.5, 4.5, own.z) * (1.0 - 0.7 * min(tendons, 1.0));
	}
	high += 0.005 * vein;
	// ...and, seen from close, the net of fine lines that a skin is: cells of less than a millimetre.
	float grain = 1.0 - smoothstep(0.006, 0.020, pixel);
	if (grain > 0.0) {
		vec4 fine = noise(own * vec3(3.9, 3.9, 3.0) + 0.02 * c.rgb), finer = noise(own * vec3(8.3, 8.3, 7.1));
		high += grain * (0.0030 * (fine.b - 0.5) + 0.0012 * (finer.b - 0.5));
	}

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

	// Its colour: the blood near the joints, at the fingertips, here and there; none where a knuckle is stretched white.
	vec3 albedo = skinColour.rgb;
	float fair = 1.0 - smoothstep(0.35, 0.95, tone);
	albedo = mix(albedo, mix(palmColour.rgb, vec3(0.62, 0.36, 0.28), 0.20), 1.0 - back);
	float joint = exp(-sq((on.x - 1.0) / 0.20)) + 0.8 * exp(-sq((on.x - 2.0) / 0.16));
	float blood = clamp(0.80 * (joint + 0.75 * min(knuckles, 1.0)) * back + 0.9 * smoothstep(2.30, 3.0, on.x) + 0.55 * (a.g - 0.45) + 0.30 * (b.b - 0.5), 0.0, 1.0);
	albedo *= mix(vec3(1.0), mix(vec3(0.94, 0.85, 0.83), vec3(1.05, 0.72, 0.66), fair), blood * 0.80);
	albedo = mix(albedo, albedo * vec3(1.10, 1.12, 1.10), (joint * bent * 0.6 + 0.25 * min(tendons, 1.0)) * back);
	albedo *= mix(vec3(1.0), vec3(0.78, 0.89, 0.97), vein * 0.42 * fair);
	albedo *= 1.0 - 0.10 * (c.r - 0.5) * grain - 0.12 * (b.g - 0.5);
	albedo *= 1.0 - (0.22 + 0.20 * (1.0 - fair)) * clamp(folds, 0.0, 1.0);
	albedo *= 1.0 - 0.35 * groove;
	if (nail > 0.0) {
		vec3 bed = mix(albedo * vec3(1.18, 1.02, 1.02), vec3(0.70, 0.42, 0.36), 0.35 + 0.30 * fair);
		float moon = 1.0 - smoothstep(0.80, 1.0, length(vec2(at.x * 0.80, (at.y + 1.05) * 1.7))), edge = smoothstep(0.78 + 0.08 * at.x * at.x, 0.86 + 0.08 * at.x * at.x, at.y);
		bed = mix(bed, vec3(0.74, 0.58, 0.52), moon * 0.40);
		bed = mix(bed, vec3(0.78, 0.71, 0.62), edge * 0.75);
		albedo = mix(albedo, bed * (0.99 + 0.015 * sin(at.x * 34.0)), nail);
	}

	// The light: the keys' own lamp, a little warmer, gone round and red at the edge of the shade; a long window behind the
	// piano, high, that the back of a hand sends to whoever looks down on it; the room; the keys' white from below; the notes.
	vec3 lampWay = normalize(vec3(-0.30, 1.0, 0.42)), windowWay = normalize(vec3(0.30, 0.80, -0.62)), reach_ = mix(vec3(0.32, 0.13, 0.07), vec3(0.05), nail);
	mat3 seen_ = mat3(mix(m, smooth_, 0.80), mix(m, smooth_, 0.45), mix(m, smooth_, 0.25)); // (the red goes the furthest: it sees the least of the relief)
	vec3 lamp = max((lampWay * seen_ + reach_) / (1.0 + reach_), 0.0), window_ = max((windowWay * seen_ + reach_) / (1.0 + reach_), 0.0);
	float dark = open.y;
	vec3 shaded = vec3(pow(dark, 0.70), dark, pow(dark, 1.12));
	vec3 light = vec3(1.10, 1.0, 0.92) * 0.32 * lamp * shaded + vec3(0.92, 0.98, 1.08) * 0.13 * window_ * open.x;
	light += (vec3(0.050, 0.055, 0.068) * (0.55 + 0.45 * m.y) + vec3(0.070, 0.060, 0.055) * max(-m.y, 0.0)) * open.x;
	light *= mix(vec3(1.0), vec3(1.34, 0.86, 0.72), 1.0 - open.x); // (what comes from the skin before it is its colour)
	light += near * 1.5;
	vec3 tint = hands[which].tint.rgb;
	light += pulse.rgb * 0.10 * max(-m.z, 0.0) + tint * open.z * (0.25 + 0.55 * max(-m.y, 0.0)) * look.w;
	vec3 c_ = albedo * light;
	c_ += through * vec3(0.75, 0.16, 0.07) * smoothstep(0.4, 2.6, on.x) * 0.55 * (0.35 + 0.65 * fair); // a finger before a note, lit red
	c_ += tint * vec3(1.0, 0.45, 0.35) * open.z * 0.05 * look.w;

	if (mood.x > 9.5) { // drawn, as on a cel: two tones and a line
		float t = smoothstep(0.42, 0.47, max((dot(smooth_, lampWay) + 0.15) / 1.15, 0.0) * dark);
		vec3 flat_ = mix(albedo, skinColour.rgb, 0.35);
		c_ = flat_ * mix(vec3(0.20, 0.155, 0.20), vec3(0.47, 0.45, 0.43), t) + albedo * near * 0.9 + tint * open.z * 0.10 * look.w;
		c_ += flat_ * 0.25 * smoothstep(0.955, 0.97, dot(smooth_, lampWay)) * dark * slender * smoothstep(0.02, 0.35, on.x); // (on the fingers: on the back of the hand, each hollow of the scan made a scratch of it)
		c_ *= 1.0 - 0.45 * clamp(folds * 0.28 + groove, 0.0, 1.0);
		c_ = mix(c_, flat_ * vec3(0.10, 0.06, 0.07), smoothstep(0.38, 0.24, -dot(smooth_, v)) * 0.9);
	} else {
		float nv = max(-dot(v, m), 0.02), wet = mix(0.70 + 0.50 * a.b, 1.0, nail) * (1.0 - 0.5 * clamp(folds, 0.0, 1.0));
		c_ += mirrored(notesPicture, world, reflect(v, m), mix(0.45, 0.16, nail)) * min(fresnel(nv, mix(0.028, 0.045, nail)), 0.30) * wet * (0.25 + 0.75 * open.x);
		float dull = mix(0.50, 0.24, nail), oily = mix(0.31, 0.12, nail), some = mix(0.13, 0.45, nail);
		for (int i = 0; i < 2; i++) {
			vec3 to = i == 0 ? lampWay : windowWay, h = normalize(to - v);
			float nl = max(dot(m, to), 0.0), nh = max(dot(m, h), 0.0), f = fresnel(max(dot(to, h), 0.0), mix(0.028, 0.045, nail));
			vec3 of = i == 0 ? vec3(1.10, 1.0, 0.92) * 1.0 * dark : vec3(0.92, 0.98, 1.08) * 0.62 * open.x;
			c_ += of * f * wet * ((1.0 - some) * shine(nh, nl, nv, dull) + some * shine(nh, nl, nv, oily));
		}
		c_ += albedo * vec3(1.0, 0.92, 0.88) * pow(1.0 - nv, 3.0) * 0.10 * open.x; // the down on it, seen edgewise
	}
	colour = vec4(c_ * there, there);
}
