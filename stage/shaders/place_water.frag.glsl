// SPDX-License-Identifier: AGPL-3.0-or-later
// Under the sea: a bed of sand and reefs where the light from above plays, weeds that sway, shoals and jellyfish
// (place.cpp), and now and then something very large that goes by. The strikes light the water where they fall.
const float kWide = 190.0;
const vec2 kCorner = vec2(-95.0, 0.0);
vec4 landAt(vec2 p) { return textureLod(map, (p - kCorner) / kWide, 0.0); } // how high, what grows on it, how open, how flat

#ifdef GROUND
float raised(vec2 p)
{
	float reef = smoothstep(0.50, 0.66, noise(vec3(p * 0.0105, 0.35)).g + 0.0016 * abs(p.x) - 0.10 * smoothstep(30.0, 8.0, p.y));
	float lump = noise(vec3(p * 0.030, 0.2)).b * 0.7 + noise(vec3(p * 0.085, 0.6)).b * 0.35;
	return 2.2 * (noise(vec3(p * 0.006, 0.7)).r - 0.5) + reef * (1.6 + 9.5 * lump) + 0.10 * sin(p.y * 3.1 + 5.0 * noise(vec3(p * 0.02, 0.4)).r * 6.0) * (1.0 - reef);
}
vec4 mapped(vec2 at)
{
	vec2 p = kCorner + at * kWide;
	float h = raised(p), e = 0.35, around = 0.0;
	for (int i = 0; i < 8; i++) around += raised(p + 2.6 * vec2(cos(float(i) * 0.785), sin(float(i) * 0.785)));
	vec3 n = normalize(vec3(h - raised(p + vec2(e, 0.0)), e, h - raised(p + vec2(0.0, e))));
	return vec4(h, smoothstep(0.50, 0.66, noise(vec3(p * 0.0105, 0.35)).g + 0.0016 * abs(p.x) - 0.10 * smoothstep(30.0, 8.0, p.y)), clamp(1.0 - 0.45 * (around / 8.0 - h), 0.15, 1.3), n.y);
}
#endif

#if !defined(GROUND) && !defined(FAR)
float net(vec2 p) // the light that the waves above gather in moving nets
{
	float a = noise(vec3(p * 0.050 + time() * 0.010, time() * 0.055)).r, b = noise(vec3(p * 0.071 - time() * 0.012, time() * 0.047 + 0.4)).a;
	return pow(1.0 - abs(2.0 * a - 1.0), 6.0) + 0.8 * pow(1.0 - abs(2.0 * b - 1.0), 8.0);
}
vec3 depth(vec3 d) { return mix(vec3(0.0020, 0.0170, 0.0400), vec3(0.018, 0.170, 0.270), smoothstep(-0.20, 0.85, d.y + 0.12 * d.x)); }

// A whale (b.z 0), a ray (1): what it covers of the water behind it, from its side.
float giant(vec3 o, vec3 d, vec4 a, vec4 b, out float k)
{
	k = (a.z - o.z) / d.z;
	vec2 p = ((o + d * k).xy - a.xy) / a.w * vec2(b.x, 1.0);
	if (k < 0.0 || abs(p.x) > 1.4 || abs(p.y) > 0.9) return 0.0;
	float beat = b.y, soft = 0.012 + 0.0006 * k;
	if (b.z < 0.5) {
		float bend = 0.10 * sin(beat - 1.6 * p.x) * smoothstep(0.1, -1.0, p.x);
		p.y -= bend;
		float thick = 0.235 * sqrt(max(1.0 - sq((p.x - 0.22) / 0.80), 0.0)) * (p.x < 0.22 ? mix(0.22, 1.0, smoothstep(-0.75, 0.15, p.x)) : 1.0), body = abs(p.y + 0.02) - thick;
		body = p.x < -0.4 ? min(body, max(abs(p.y) - 0.030, -p.x - 0.98)) : body;
		vec2 f = p - vec2(-0.95, 0.06 * cos(beat + 1.5)); // its tail
		float tail = max(abs(f.y - 0.55 * abs(f.x + 0.05) * cos(beat + 1.5)) - 0.040, abs(f.x + 0.04) - 0.17);
		vec2 g = p - vec2(0.30, -0.18); // a fin
		g = turn(0.9 + 0.35 * sin(beat * 0.7)) * g;
		float fin = max(abs(g.y) - 0.055 * (1.0 - g.x / 0.42), max(-g.x, g.x - 0.42));
		return 1.0 - smoothstep(-soft, soft, min(body, min(tail, fin)));
	}
	float wing = 0.34 * sin(beat) * p.x * p.x * sign(1.0), thick = 0.10 * pow(max(1.0 - abs(p.x), 0.0), 0.8) + 0.05 * exp(-sq(p.x / 0.16));
	float body = abs(p.y - wing) - thick, tail = max(abs(p.x - 0.03 * sin(beat - p.y * 4.0)) - 0.012, max(p.y, -p.y - 0.75));
	return 1.0 - smoothstep(-soft, soft, min(body, tail));
}

vec3 place()
{
	vec3 d = way, water = depth(d), c = water;
	float t = 1.5, past = t, met = -1.0;
	if (d.y < 0.22)
		for (int i = 0; i < 56; i++) {
			vec3 p = from + d * t;
			float over_ = p.y - landAt(p.xz).x;
			if (over_ < 0.0) {
				for (int k = 0; k < 5; k++) { float m = 0.5 * (past + t); vec3 e = from + d * m; if (e.y < landAt(e.xz).x) t = m; else past = m; }
				met = t;
				break;
			}
			past = t;
			t += max(over_ * 0.45, 0.10 + 0.012 * t);
			if (t > 150.0) break;
		}
	float far = met > 0.0 ? met : 150.0;
	if (met > 0.0) {
		vec3 p = from + d * met;
		vec4 l = landAt(p.xz);
		vec4 a = noise(vec3(p.xz * 0.085, p.y * 0.09)), b = noise(vec3(p.xz * 0.31, p.y * 0.30));
		vec3 sand = vec3(0.34, 0.31, 0.24) * (0.75 + 0.5 * b.g), rock = mix(vec3(0.050, 0.060, 0.065), vec3(0.150, 0.130, 0.115), b.a);
		vec3 coral = a.r < 0.42 ? vec3(0.85, 0.20, 0.24) : a.r < 0.50 ? vec3(0.95, 0.50, 0.14) : a.r < 0.57 ? vec3(0.50, 0.18, 0.62) : vec3(0.16, 0.55, 0.42);
		vec3 stuff = mix(sand, mix(rock, coral, smoothstep(0.46, 0.60, a.g + 0.35 * (b.b - 0.45)) * smoothstep(0.35, 0.8, l.w + 0.2)), smoothstep(0.25, 0.6, l.y));
		stuff *= mix(1.0, 0.55 + 0.9 * b.b, l.y);
		c = stuff * l.z * (vec3(0.060, 0.200, 0.250) + vec3(0.42, 0.80, 0.85) * net(p.xz + p.y * 0.4) * (0.35 + 0.65 * l.w) * 1.15);
	}
	// weeds: ribbons that rise from the bed and lean all together with the swell
	for (int i = 0; i < 15; i++) {
		vec2 h = hash2(vec2(float(i), 2.0)), g = hash2(vec2(float(i), 6.0));
		float z = 9.0 + 4.1 * float(i) + 3.0 * h.x, side = i % 3 == 2 ? (g.x - 0.5) * 0.7 : (i % 2 == 0 ? 1.0 : -1.0) * (0.42 + 0.50 * g.x);
		vec2 at = vec2(side * z * 0.95, z), k = passes(from, d, at);
		if (k.y < 0.0 || k.y > far || abs(k.x) > 4.5) continue;
		float foot = landAt(at).x, y = from.y + d.y * k.y - foot, tall = 5.0 + 11.0 * h.y, w = thin * k.y;
		if (y < -0.3 || y > tall) continue;
		for (int j = 0; j < 4; j++) {
			float f = float(j), up = y / tall, mine = tall * (0.65 + 0.35 * fract(h.x * 7.0 + f * 0.31)), sway = (0.10 * y + 0.018 * y * y) * (0.55 * sin(time() * 0.55 + z * 0.15) + 0.25 * sin(time() * 0.9 + y * 0.45 + f)) + 0.28 * sin(y * 0.8 - time() * 0.9 + f * 2.0 + h.x * 9.0);
			float s = k.x - (f - 1.5) * (0.30 + 0.07 * y) - sway, blade = fract(y * 1.15 + f * 0.37), leaf = 0.035 + 0.30 * blade * (1.0 - blade) * (1.0 - blade) * 3.0 * (0.6 + 0.4 * h.y);
			if (y > mine || abs(s) > leaf + w) continue;
			float in_ = (1.0 - smoothstep(leaf - w, leaf + w, abs(s))) * smoothstep(mine, mine - 0.8, y);
			vec3 green = mix(vec3(0.012, 0.045, 0.022), vec3(0.090, 0.170, 0.030), 0.5 + 0.5 * s / leaf) * (0.25 + 0.7 * up + 0.4 * net(at + y * 0.4));
			c = mix(c, mix(green, water, 1.0 - exp(-k.y * 0.026)), in_ * 0.96);
		}
	}
	// something very large
	for (int i = 0; i < 2; i++) {
		float k, in_ = happening[2 * i + 1].w > 0.001 ? giant(from, d, happening[2 * i], happening[2 * i + 1], k) * happening[2 * i + 1].w : 0.0;
		if (in_ > 0.0 && k < far) c = mix(c, mix(vec3(0.006, 0.024, 0.040) + 0.030 * net((from + d * k).xy * 1.5), water, 0.42), in_);
	}
	c = mix(c, water, 1.0 - exp(-far * 0.026));
	// the surface, from under; the shafts of light that come down from it
	if (d.y > 0.0) {
		float k = (38.0 - from.y) / max(d.y, 0.02);
		vec2 p = from.xz + d.xz * k;
		c += vec3(0.30, 0.75, 0.85) * net(p * 0.6) * smoothstep(0.12, 0.62, d.y) * 0.55 * exp(-k * 0.006);
	}
	float shafts = 0.0, grain = fract(52.9829 * fract(dot(gl_FragCoord.xy, vec2(0.06711, 0.00584))));
	for (int i = 0; i < 6; i++) {
		float k = min(far, 62.0) * (float(i) + grain) / 6.0;
		vec3 p = from + d * k;
		vec2 u = p.xz + vec2(0.62, 0.15) * p.y;
		shafts += 2.6 * pow(noise(vec3(u * 0.024 + time() * 0.004, time() * 0.020)).r, 6.0) * exp(-k * 0.022) * (0.35 + 0.030 * p.y);
	}
	c += vec3(0.10, 0.46, 0.56) * shafts * 0.36 * (0.7 + 0.8 * energy());
	// what the strikes light: a ball of light that opens in the water
	for (int i = 2; i < 8; i++) {
		vec4 a = happening[2 * i], b = happening[2 * i + 1];
		if (a.w <= 0.001) continue;
		vec3 to = a.xyz - from;
		float k = clamp(dot(to, d), 0.0, far), r = length(to - d * k), wide = 1.0 + 9.0 * (1.0 - exp(-b.w * 1.3));
		c += b.rgb * a.w * (exp(-b.w * 1.4) * (0.24 * exp(-r * 0.95) + 0.020 * exp(-r * 0.16)) + 0.11 * exp(-sq((r - wide) / (0.16 + 0.05 * wide))) * exp(-b.w * 1.9)) * exp(-length(to) * 0.018);
	}
	return c * 0.85;
}
#endif
