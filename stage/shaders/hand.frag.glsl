// SPDX-License-Identifier: AGPL-3.0-or-later
// A hand of glass with light in its bones. The ray is walked to the skin, bends, is walked through the hand to where it
// comes out, and finds there what is already drawn: the keys, the notes, the sparks. The light runs from the tip of a
// finger that strikes up to the wrist.
in vec3 world;
uniform sampler2D behind;
uniform sampler2D notesPicture;
uniform sampler3D cloud;
uniform int which;
uniform float solid;  // how much of a body it is, 0 to 1
out vec4 colour;

#define hand hands[which]
vec4 noise(vec3 p) { return textureLod(cloud, p, 0.0); }
bool drawn() { return mood.x > 9.5 && mood.x < 16.5; }

vec3 normalAt(vec3 p, int parts)
{
	const vec2 e = vec2(1.0, -1.0) * 0.006;
	return normalize(e.xyy * handAt(which, p + e.xyy, parts).x + e.yyx * handAt(which, p + e.yyx, parts).x + e.yxy * handAt(which, p + e.yxy, parts).x + e.xxx * handAt(which, p + e.xxx, parts).x);
}
vec3 seenAt(vec3 p) { vec4 s = viewProjection * vec4(p, 1.0); return textureLod(behind, clamp(s.xy / s.w * 0.5 + 0.5, vec2(0.002), vec2(0.998)), 0.0).rgb; }

// The light in the bones at a point: along each finger, brightest at the tip that plays, a wave of it going up at each strike.
vec3 inBones(vec3 p, out float near, out int finger)
{
	vec3 tint = hands[which].tint.rgb;
	float sum = 0.0;
	near = 1e3;
	finger = 0;
	for (int f = 0; f < 5; f++) {
		vec4 light = hands[which].light[f];
		float along = 0.0, d = 1e3, at = 0.0; // of the bone nearest to p, on that finger
		for (int k = 2; k >= -1; k--) {
			if (k < 0 && f == 0) break; // (the thumb's root is in the wrist)
			vec3 a = hands[which].fingers[4 * f + max(k, 0) + (k < 0 ? 0 : 1)].xyz, b = k < 0 ? hands[which].palm[f - 1].xyz : hands[which].fingers[4 * f + k].xyz;
			vec3 pa = p - a, ba = b - a;
			float l = length(ba), t = clamp(dot(pa, ba) / (l * l), 0.0, 1.0), away = length(pa - ba * t);
			if (away < d) { d = away; at = along + t * l; }
			along += l;
		}
		if (d < near) { near = d; finger = f; }
		float wave = light.y < 1.5 ? exp(-sq((at - light.y * 16.0) / 0.9)) * exp(-light.y * 2.2) : 0.0;
		float core = exp(-d * d * 60.0) + 0.16 * exp(-d * 5.0);
		sum += core * smoothstep(0.0, 1.4, along - at) * (0.16 + 0.10 * exp(-at * 0.5) + 2.1 * light.x * exp(-at * 0.55) + 2.4 * light.x * wave + 0.9 * wave);
	}
	return tint * sum;
}

float line(float x, float wide) { return 1.0 - smoothstep(wide * 0.4, wide, abs(x)); }

// What the hand is made of in each mood: what is seen inside it or on its skin (added), how it lets see through it, and
// the light of its bones. p: on the skin, q: inside, both also as the hand itself has them (s), so that what is drawn
// there goes with it.
vec3 made(int what, vec3 s, vec3 m, float thick, float rim, vec3 tint, inout vec3 clear, inout vec3 light)
{
	float t = misc.x, beat = pulse.w;
	vec4 a = noise(s * 0.16 + 0.3), b = noise(s * 0.47);
	vec3 more = vec3(0.0);
	if (what == 1 || what == 13) { // water: light dancing in it, foam at its edge
		float net = pow(1.0 - abs(2.0 * noise(vec3(s.x * 0.30, s.z * 0.30 + t * 0.10, t * 0.05)).r - 1.0), 9.0) + pow(1.0 - abs(2.0 * noise(vec3(s.x * 0.24 - t * 0.07, s.z * 0.26, 0.5 + t * 0.04)).a - 1.0), 9.0);
		more = (tint * 0.7 + 0.25) * net * 0.55 + vec3(0.7, 0.85, 0.95) * smoothstep(0.55, 0.9, rim + 0.4 * b.g) * 0.35;
		light *= 0.75;
	} else if (what == 2) { // fire: a coal, the flame climbing in it
		float bend_ = (noise(vec3(s.x * 0.10, t * 0.07, s.z * 0.09 + t * 0.10)).r - 0.5) * 0.5;
		float flame = noise(vec3(s.x * 0.20 + bend_, 0.3, s.z * 0.060 + t * 0.13)).g * 0.75 + noise(vec3(s.x * 0.42 + bend_ * 1.6, 0.8, s.z * 0.13 + t * 0.30)).r * 0.40;
		float hot = smoothstep(0.46, 0.86, flame + 0.30 * min(dot(light, vec3(0.4)), 1.2));
		more = mix(tint * 0.10, vec3(1.0, 0.26, 0.03) * 0.8 + tint * 0.5, hot) * hot * 1.05 + vec3(1.0, 0.75, 0.35) * pow(hot, 6.0) * 0.55;
		light *= 0.8;
		clear *= 0.45;
	} else if (what == 3) { // sap: the veins of a leaf, seeds of light
		float vein = line(noise(vec3(s.x * 0.34, 0.2, s.z * 0.12)).r - 0.5, 0.055) + 0.6 * line(noise(vec3(s.x * 0.55, 0.7, s.z * 0.42)).a - 0.5, 0.035);
		more = mix(tint, vec3(0.25, 0.75, 0.12), 0.65) * vein * (0.16 + 0.5 * beat) + vec3(0.10, 0.22, 0.04) * smoothstep(0.5, 0.75, a.g) * 0.6;
	} else if (what == 4 || what == 12) { // the night sky in it
		clear *= 0.35;
		more = mix(vec3(0.03, 0.01, 0.10), tint * 0.45, smoothstep(0.35, 0.75, a.g * 0.6 + b.r * 0.4)) * 0.9;
		for (int i = 0; i < 2; i++) {
			vec3 g = s * (3.4 + 2.6 * float(i)), id = floor(g), at = fract(g) - 0.5;
			float h = hash(id.xy + id.z * 7.3);
			at -= 0.5 * (vec3(fract(h * 71.0), fract(h * 113.0), fract(h * 37.0)) - 0.5);
			more += vec3(0.85, 0.92, 1.1) * step(0.72, h) * exp(-dot(at, at) * 90.0) * (0.35 + 0.65 * pow(0.5 + 0.5 * sin(t * (1.0 + 3.0 * h) + h * 60.0), 2.0)) * 1.6;
		}
	} else if (what == 5 || what == 15) { // lightning under the skin
		float when = floor(t * 14.0), arc = 0.0;
		for (int i = 0; i < 2; i++) arc += line(noise(vec3(s.x * 0.20 + float(i) * 0.37, s.y * 0.2 + fract(when * 0.137), s.z * 0.13)).r - 0.5 + 0.10 * (b.b - 0.5), 0.022);
		more = (tint * 1.4 + 0.5) * arc * (0.06 + 1.1 * beat * step(0.35, hash(vec2(when, 3.0))) + 0.5 * min(dot(light, vec3(0.3)), 1.5));
	} else if (what == 6) { // ice: ferns of frost, cracks that catch the light
		float fern = pow(1.0 - abs(2.0 * noise(vec3(s.x * 0.36 + b.r * 0.22, s.y * 0.2, s.z * 0.26)).a - 1.0), 4.0), crack = line(noise(s * 0.13 + 0.6).r - 0.5 + 0.05 * (b.g - 0.5), 0.012);
		float frost = clamp(0.25 + 0.55 * fern + 0.5 * rim, 0.0, 1.0);
		clear = mix(clear, vec3(0.30, 0.38, 0.45) * (0.35 + 0.65 * max(m.y, 0.0)) + tint * 0.12, frost * 0.75);
		more = vec3(0.75, 0.92, 1.1) * crack * 0.55;
		light = light * 0.7 + dot(light, vec3(0.33)) * 0.2;
	} else if (what == 7) { // lacquer mended with gold
		float vein = line(noise(s * vec3(0.12, 0.12, 0.10)).r - 0.5 + 0.06 * (b.r - 0.5), 0.020);
		clear *= 0.40;
		more = vec3(1.0, 0.62, 0.20) * (vein * (0.55 + 0.6 * max(m.y, 0.0) + 1.2 * beat) + rim * 0.30) + vec3(0.9, 0.6, 0.25) * step(0.985, hash(floor(s.xz * 16.0))) * 0.8;
	} else if (what == 8 || what == 16) { // tubes of light in smoked glass, a grid running over it
		vec3 other = what == 8 ? tint.brg : 0.5 + 0.5 * cos(6.2832 * (vec3(0.0, 0.33, 0.67) + s.z * 0.08 - t * 0.25));
		clear *= 0.40;
		light *= 1.5;
		more = other * (line(fract(s.z * 0.62 - t * 0.35) - 0.5, 0.030) * (0.25 + 0.9 * beat) + rim * 0.75);
	} else if (what == 9) { // petals held in it
		for (int i = 0; i < 2; i++) {
			vec2 g = s.xz * (1.25 + 0.5 * float(i)) + float(i) * 3.7, id = floor(g);
			float h = hash(id + float(i)), turn = h * 40.0 + t * 0.15;
			vec2 at = (fract(g) - 0.5 - 0.22 * vec2(sin(h * 50.0), cos(h * 90.0))) * mat2(cos(turn), -sin(turn), sin(turn), cos(turn)) / 0.22;
			float y = at.y * 0.5 + 0.5, w = y > 0.0 && y < 1.0 ? sqrt(y) * sqrt(max(1.0 - pow(y, 5.0), 0.0)) * 0.72 - 0.2 * exp(-at.x * at.x * 30.0) * smoothstep(0.8, 1.0, y) : -1.0;
			float petal = smoothstep(0.08, -0.05, abs(at.x) - w) * step(0.35, h);
			more = mix(more, mix(vec3(0.85, 0.28, 0.45), vec3(0.95, 0.65, 0.75), y) * 0.62, petal * 0.85);
		}
	} else if (what == 10) { // the shade of leaves passing over it
		more = vec3(0.55, 0.50, 0.32) * smoothstep(0.50, 0.58, noise(vec3(s.x * 0.12 + 0.01 * sin(t), 0.2, s.z * 0.13 + 0.01 * sin(t * 1.3))).b) * 0.45;
	} else if (what == 11) { // paper, a flame behind it
		float rib = line(fract(s.z * 1.1) - 0.5, 0.06);
		more = (vec3(1.0, 0.45, 0.12) * 0.20 + tint * 0.12) * (0.75 + 0.12 * sin(t * 7.0 + s.x)) * (1.0 - 0.45 * rib);
		clear *= 0.5;
	} else if (what == 14) { // mother-of-pearl, and glitter
		vec3 pearl = 0.5 + 0.5 * cos(6.2832 * (vec3(0.0, 0.33, 0.67) + dot(m, vec3(0.7, 0.4, 0.9)) + a.r * 0.8 + t * 0.03));
		float h = hash(floor(s.xz * 13.0));
		more = pearl * vec3(1.0, 0.75, 0.95) * (0.16 + 0.35 * rim) + vec3(1.0, 0.85, 0.95) * step(0.955, h) * pow(0.5 + 0.5 * sin(t * (1.5 + 2.0 * h) + h * 700.0), 8.0) * 1.3;
	}
	return more;
}

void main()
{
	vec3 v = normalize(world - eye.xyz);
	float angle = max(length(dFdx(v)), length(dFdy(v))); // a pixel's
	// The parts this ray comes near, and where it does.
	int parts = 0;
	float from = 1e9, to = -1e9;
	for (int i = 0; i < 6; i++) {
		vec3 c = hand.bounds[i].xyz - eye.xyz;
		float along = dot(c, v), r = hand.bounds[i].w + 0.35, far2 = dot(c, c) - along * along;
		if (far2 > r * r) continue;
		float half_ = sqrt(r * r - far2);
		parts |= i == 5 ? 32 : 1 << i;
		from = min(from, along - half_);
		to = max(to, along + half_);
	}
	{ // the forearm: how near the ray passes to its middle line
		vec3 a = 0.5 * (hand.arm[0].xyz + hand.arm[1].xyz), b = 0.5 * (hand.arm[2].xyz + hand.arm[3].xyz), u = b - a, w = eye.xyz - a;
		float uu = dot(u, u), uv = dot(u, v), uw = dot(u, w), vw = dot(v, w), n = max(uu - uv * uv, 1e-4);
		float s = clamp((uw - uv * vw) / n, 0.0, 1.0), t = dot(a + u * s - eye.xyz, v);
		if (length(a + u * s - eye.xyz - v * t) < 1.9) { parts |= 64 | 32; from = min(from, t - 2.6); to = max(to, t + 2.6); }
	}
	if (parts == 0) discard;
	if ((parts & 31) != 0) parts |= 32;

	float t = max(from, 0.0), nearest = 1e3, at = t;
	bool hit = false;
	for (int i = 0; i < 56 && t < to; i++) {
		float d = handAt(which, eye.xyz + v * t, parts).x;
		if (d < nearest) { nearest = d; at = t; }
		if (d < 0.004) { hit = true; break; }
		t += max(d, 0.006);
	}
	vec3 tint = hand.tint.rgb;
	float there = hand.tint.w;
	if (!hit) { // its glow in the air about it, and the smooth edge of its outline
		float cover = clamp(1.0 - nearest / (angle * at * 1.3), 0.0, 1.0), halo = exp(-nearest * 7.0) * 0.10 * look.w;
		if (halo * there < 0.002) discard;
		colour = vec4((tint * halo * (1.0 - cover) + (tint * 0.85 + 0.12) * 0.6 * look.w * cover) * there, cover * there);
		return;
	}
	vec3 p = eye.xyz + v * t, m = normalAt(p, parts), own = (p - hand.fingers[8].xyz) * vec3(hand.back.w, 1.0, 1.0);
	int what = int(mood.x + 0.5);
	vec3 smooth_ = m;
	if (what == 1 || what == 13) // the water's skin is never still
		m = normalize(m + (noise(vec3(own.x * 0.28, own.y * 0.28 + misc.x * 0.12, own.z * 0.28 - misc.x * 0.10)).rgb - 0.5) * 0.85);
	// It condenses out of the air from the arm to the tips, and goes the same way.
	float dust = noise(p * 0.21).g * 0.6 + noise(p * 0.63).b * 0.4 + 0.10 * (p.z - 8.0), gone = there * 1.9 - 0.55 - dust;
	if (there < 0.999 && gone < 0.0) discard;
	float seam = there < 0.999 ? exp(-gone * 14.0) : 0.0;

	// Through it.
	vec3 d = refract(v, m, 1.0 / 1.22), q = p - m * 0.02;
	float thick = 0.0, bones = 1e3;
	for (int i = 0; i < 11; i++) {
		vec2 s = handAt(which, q, parts);
		bones = min(bones, s.y);
		if (s.x > -0.004) break;
		float step_ = max(-s.x, 0.05);
		q += d * step_;
		thick += step_;
	}
	vec3 out_ = normalize(mix(v, d, 0.6));
	vec3 back = seenAt(q + out_ * 0.6);
	int finger, other;
	float near, facing = clamp(-dot(v, m), 0.0, 1.0), rim = pow(1.0 - facing, 2.6);
	vec3 middle = 0.5 * (p + q), light = inBones(middle, near, other) * 0.8 + inBones(p + d * thick * 0.25, near, finger) * 0.35;

	float f = min(fresnel(facing, 0.045), 0.30), lift = max(dot(m, vec3(0.0, 1.0, 0.0)), 0.0);
	vec3 seen = mirrored(notesPicture, p + m * 0.05, reflect(v, m), 0.05);
	vec3 clear = back * exp(-(1.0 - tint * 0.85) * thick * (0.55 + 1.6 * solid));
	vec3 body = tint * (0.030 + 0.085 * lift + 0.05 * exp(-thick * 1.4)) + vec3(0.010, 0.012, 0.016) * lift;
	vec3 more = made(what, own, smooth_, thick, rim, tint, clear, light);
	vec3 c;
	if (drawn()) { // as on a cel: two tones, a third where the lamp falls, its light cut in steps, a line around it
		float lamp = dot(smooth_, normalize(vec3(-0.35, 1.0, 0.25))), glow = dot(light, vec3(0.5));
		vec3 flat_ = tint * mix(0.30, 0.62, smoothstep(0.44, 0.48, lamp)) + vec3(0.03, 0.03, 0.05);
		flat_ = mix(flat_, tint * 0.60 + 0.24, smoothstep(0.962, 0.975, lamp) * 0.75);
		c = mix(clear, flat_, 0.42 + 0.45 * solid) + (tint * 0.55 + 0.10) * (0.7 * smoothstep(0.24, 0.30, glow) + 0.8 * smoothstep(0.75, 0.85, glow)) * look.w + more;
		c = mix(c, tint * 0.10 + vec3(0.010, 0.008, 0.020), smoothstep(0.50, 0.40, facing) * 0.85);
		c += (tint * 0.7 + 0.35) * smoothstep(0.20, 0.10, facing) * 0.5 * look.w;
	} else {
		c = mix(clear, body * 2.2, 0.18 + 0.55 * solid) + light * look.w * (0.8 + 0.5 * solid) + more * (0.55 + 0.45 * look.w);
		c += (tint * 0.85 + 0.12) * rim * (0.55 + 0.25 * lift) * look.w;
	}
	{ // its nail: a plate a little clearer, its edge drawn
		vec3 tip = hand.fingers[4 * finger + 3].xyz, u = normalize(hand.fingers[4 * finger + 2].xyz - tip), side = normalize(cross(u, hand.back.xyz)), up = cross(side, u);
		if (finger == 0) { up = normalize(up - side * hand.back.w * 0.9); side = normalize(cross(u, up)); }
		float w = hand.fingers[4 * finger + 3].w;
		vec2 at = vec2(dot(p - tip, side) / (w * 0.72), (dot(p - tip, u) - w * 0.42) / (w * 1.02));
		float shape = pow(pow(abs(at.x), 2.6) + pow(abs(at.y), 2.6), 1.0 / 2.6), on = smoothstep(0.25, 0.55, dot(m, up)) * smoothstep(3.0 * w, 2.0 * w, length(p - tip));
		c += on * (tint * 0.55 + 0.14) * (0.16 * smoothstep(1.0, 0.85, shape) + 0.40 * exp(-sq((shape - 0.97) / 0.10)));
	}
	if (!drawn()) c = mix(c, seen * 1.25, f);
	c += (tint + 0.4) * seam * 1.6;
	colour = vec4(c, 1.0);
	if (look.y > 0.5) colour.a = clamp(max(max(f, rim), 0.35 + 0.55 * solid), 0.0, 1.0);
}
