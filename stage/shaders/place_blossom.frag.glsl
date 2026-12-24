// SPDX-License-Identifier: AGPL-3.0-or-later
// Cherry trees in flower around a lake, as the day goes: the great mountain at the end of it, a red bridge, lamps of stone,
// boughs over one's head; paper lanterns drift on the water (place.cpp), which shows it all again and opens in rings.
#ifdef FAR
vec4 beyond(vec3 d)
{
	vec2 p = d.xy / max(d.z, 0.05);
	float up = max(p.y, 0.0);
	vec3 c = mix(vec3(0.440, 0.175, 0.205), vec3(0.150, 0.075, 0.190), smoothstep(0.0, 0.26, up));
	c = mix(c, vec3(0.026, 0.026, 0.092), smoothstep(0.16, 0.66, up));
	float a = 0.0;
	vec2 m = p - vec2(-0.33, 0.43);
	float r = length(m), seas = noise(vec3(m * 1.5 + 0.3, 0.4)).g;
	c += vec3(0.60, 0.40, 0.42) * (0.16 * exp(-r * 6.0) + 0.20 * exp(-max(r - 0.062, 0.0) * 26.0));
	c = mix(c, vec3(1.0, 0.90, 0.78) * (0.72 + 0.30 * smoothstep(0.38, 0.56, seas)), smoothstep(0.0632, 0.0612, r));
	a = smoothstep(0.066, 0.060, r);
	for (int i = 0; i < 3; i++) { // long clouds, their undersides lit
		float f = float(i);
		vec3 u = vec3(p.x * (0.30 + 0.06 * f) + time() * 0.0006 * (1.0 + f) + 0.31 * f, p.y * (0.95 + 0.25 * f), 0.2 + 0.23 * f);
		float n = noise(u).g * 0.80 + noise(u * vec3(3.4, 1.7, 1.0)).g * 0.26, n2 = noise(u - vec3(0.0, 0.040, 0.0)).g * 0.80 + noise(u * vec3(3.4, 1.7, 1.0) - vec3(0.0, 0.068, 0.0)).g * 0.26, in_ = smoothstep(0.55, 0.72, n) * smoothstep(0.03, 0.12, p.y);
		c = mix(c, mix(vec3(0.115, 0.062, 0.150), vec3(0.78, 0.31, 0.30), smoothstep(-0.02, 0.09, n - n2) * smoothstep(0.62, 0.10, p.y)), in_ * 0.62);
		a = max(a, in_ * 0.5);
	}
	// the mountain
	float x = p.x - 0.20, slope = 0.345 * exp(-abs(x) * 3.05) + 0.016 * (noise(vec3(p.x * 0.8, 0.3, 0.2)).r - 0.5), high = min(slope, 0.292 + 0.010 * noise(vec3(p.x * 3.0, 0.6, 0.2)).r);
	if (p.y < high) {
		float gully = noise(vec3(x / max(0.36 - p.y, 0.03) * 0.42, p.y * 0.35, 0.6)).r, fine = noise(vec3(x / max(0.36 - p.y, 0.03) * 1.25, p.y * 1.1, 0.3)).g, line_ = 0.165 + 0.10 * (gully - 0.5) + 0.09 * (fine - 0.5);
		float lit = clamp(0.5 - 1.6 * x + 1.1 * (gully - 0.5) + 0.8 * (fine - 0.5), 0.0, 1.0), snow = smoothstep(line_ - 0.008, line_ + 0.014, p.y);
		vec3 k = mix(vec3(0.050, 0.042, 0.105), vec3(0.165, 0.090, 0.150), lit);
		k = mix(k, mix(vec3(0.200, 0.170, 0.330), vec3(0.95, 0.60, 0.58), smoothstep(0.25, 0.75, lit)), snow);
		c = mix(k, vec3(0.340, 0.150, 0.215), smoothstep(0.17, -0.01, p.y) * 0.78);
		a = 1.0;
	}
	for (int i = 0; i < 3; i++) { // hills before it, mist between
		float f = float(i), h = 0.078 - 0.022 * f + (0.080 - 0.012 * f) * (noise(vec3(p.x * (0.24 + 0.10 * f) + 0.37 * f, 0.2 + 0.3 * f, 0.5)).r - 0.42) + 0.010 * noise(vec3(p.x * 2.6, 0.4, 0.3 * f)).b;
		if (p.y < h) { c = mix(mix(vec3(0.190, 0.095, 0.180), vec3(0.052, 0.040, 0.088), f * 0.5), vec3(0.360, 0.155, 0.205), 0.75 * smoothstep(0.050, -0.005, p.y)); a = 1.0; }
	}
	return vec4(c, a);
}
#else
const vec3 kHaze = vec3(0.250, 0.112, 0.165);
float shoreAt(vec2 p) { return abs(p.x + 5.0 * sin(p.y * 0.035 + 0.5)) - 9.5 - 0.37 * p.y; }
float land(vec2 p) { float s = shoreAt(p); return -0.8 + 1.3 * smoothstep(-1.5, 1.5, s) + 3.8 * smoothstep(0.0, 32.0, s) + 0.7 * (noise(vec3(p * 0.028, 0.4)).r - 0.5) * smoothstep(0.0, 6.0, s); }

vec3 bloom(float n, float lit) // flowers, from what is in their shade to what the last sun has
{
	vec3 c = mix(vec3(0.120, 0.034, 0.090), vec3(0.420, 0.135, 0.215), smoothstep(0.10, 0.50, lit));
	return mix(c, vec3(0.95, 0.54, 0.56), smoothstep(0.52, 0.95, lit)) * (0.72 + 0.55 * n);
}

void trees(vec3 o, vec3 d, inout float t, inout vec3 c, int many)
{
	for (int i = 0; i < many; i++) {
		vec2 h = hash2(vec2(float(i), 7.0)), g = hash2(vec2(float(i), 12.0));
		float z = 16.0 + 7.0 * float(i) * (0.85 + 0.3 * h.x), side = i % 2 == 0 ? -1.0 : 1.0;
		vec2 at = vec2(side * (14.5 + 0.38 * z + 9.0 * h.y * h.y) - 5.0 * sin(z * 0.035 + 0.5), z), k = passes(o, d, at);
		float tall = 7.5 + 4.5 * g.x, foot = land(at) - 0.2, y = o.y + d.y * k.y - foot, w = thin * k.y;
		if (k.y < 0.5 || k.y > t || y < 0.0 || y > tall * 1.35 || abs(k.x) > tall) continue;
		float bend = -side * 0.055 * y * y / tall * 2.0 + 0.3 * sin(y * 0.9 + h.x * 9.0), x = k.x - bend, trunk = abs(x) - (0.42 - 0.26 * y / tall);
		for (int j = 0; j < 3; j++) { // its boughs
			float f = float(j), from_ = tall * (0.30 + 0.10 * f), dir = j % 2 == 0 ? 1.0 : -1.0, s = (y - from_) * dir * (1.5 - 0.3 * f);
			if (y > from_) trunk = min(trunk, abs(x - s) * 0.62 - 0.17 + 0.02 * (y - from_));
		}
		vec2 u = vec2(x / (tall * 0.74), (y - tall * 0.80) / (tall * 0.42));
		vec4 a = noise(vec3(x * 0.052 + h.x, y * 0.062 + 0.004 * sin(time() * 0.8 + x), h.y)), b = noise(vec3(x * 0.17 + h.y, y * 0.19 + 0.010 * sin(time() * 1.3 + x), h.x));
		float buds = 0.45 * b.b + 0.55 * noise(vec3(x * 0.33, y * 0.36, h.y + 0.004 * time())).g, in_ = 1.0 - dot(u, u) + (a.b - 0.45) * 1.5 + (buds - 0.46) * 1.7, soft = 0.04 + w * 0.25;
		vec3 k2 = vec3(0.020, 0.012, 0.018) * (1.0 + 1.2 * smoothstep(0.1, -0.3, x));
		float solid = 1.0 - smoothstep(-w, w, trunk);
		if (y > tall * 1.02 && in_ < 0.0) solid = 0.0;
		float leaf = smoothstep(-soft, soft, in_ - 0.05), lit = clamp(0.40 + 0.42 * u.y - 0.26 * u.x + 2.1 * (buds - 0.46) + 0.8 * (a.b - 0.45), 0.0, 1.0);
		k2 = mix(k2, bloom(b.g, lit), max(leaf, 1.0 - solid));
		solid = max(solid, leaf);
		if (solid < 0.02) continue;
		c = mix(c, mix(k2, kHaze, 1.0 - exp(-k.y * 0.0062)), solid);
		if (solid > 0.5) t = k.y;
	}
}

// The bridge: two rails of it one behind the other, posts, the deck between them, what it stands on.
void bridge(vec3 o, vec3 d, inout float t, inout vec3 c)
{
	for (int i = 0; i < 2; i++) {
		float z = 47.0 + (d.z > 0.0 ? 3.4 * float(i) : 3.4 * float(1 - i)), k = (z - o.z) / d.z;
		if (k < 0.2 || k > t) continue;
		vec3 p = o + d * k;
		p.x -= 3.0;
		float arch = 1.7 + 4.4 * (1.0 - sq(p.x / 21.0)), y = p.y - arch, w = thin * k, post = abs(fract(p.x / 2.6) - 0.5) * 2.6;
		if (abs(p.x) > 21.5 || y > 2.2) continue;
		float e = min(min(abs(y - 1.45) - 0.10, abs(y - 0.78) - 0.055), max(1.3 - post, max(-y, y - 1.72)) - 0.13);
		e = min(e, abs(y + 0.18) - 0.26);
		if (y < 0.0) e = min(e, max(abs(abs(fract(p.x / 7.0 + 0.5) - 0.5) * 7.0) - 0.20, -p.y - 1.0));
		float cap = length(vec2((1.3 - post), y - 1.80) * vec2(1.0, 0.9)) - 0.20;
		float solid = 1.0 - smoothstep(-w, w, min(e, cap));
		if (solid < 0.02) continue;
		vec3 k2 = mix(vec3(0.115, 0.012, 0.014), vec3(0.62, 0.075, 0.050), clamp(0.45 + 0.35 * y + 0.2 * float(1 - i), 0.0, 1.0));
		if (cap < 0.0) k2 = vec3(0.55, 0.32, 0.10);
		if (y < -0.45) k2 *= 0.45;
		c = mix(c, mix(k2, kHaze, 1.0 - exp(-k * 0.0062)), solid);
		if (solid > 0.5) t = k;
	}
}

void lamps(vec3 o, vec3 d, inout float t, inout vec3 c)
{
	const vec2 kLamps[4] = vec2[4](vec2(-19.5, 27.0), vec2(20.0, 33.0), vec2(-31.0, 58.0), vec2(37.0, 75.0));
	for (int i = 0; i < 4; i++) {
		vec2 k = passes(o, d, kLamps[i]);
		if (k.y < 0.2) continue;
		float foot = land(kLamps[i]) - 0.1, y = o.y + d.y * k.y - foot, x = abs(k.x), w = thin * k.y, beat = 0.85 + 0.15 * noise(vec3(time() * 0.13, 0.3 * float(i), 0.5)).g * 2.0 + 0.9 * energy();
		float e = min(max(x - 0.62, abs(y - 0.18) - 0.18), max(x - 0.19 - 0.05 * abs(y - 1.0), abs(y - 1.0) - 0.8));
		e = min(e, max(x - 0.52, abs(y - 1.90) - 0.12));
		float box = max(x - 0.36, abs(y - 2.32) - 0.32), roof = max(x - 0.95 + 0.95 * max(y - 2.66, 0.0) * 1.25 + 0.10 * sin(x * 4.0), abs(y - 2.98) - 0.34);
		e = min(e, min(roof, max(x - 0.10, abs(y - 3.42) - 0.16)));
		if (k.y < t) {
			float solid = 1.0 - smoothstep(-w, w, min(e, box));
			vec3 k2 = vec3(0.060, 0.048, 0.066) * (0.75 - 0.5 * k.x) * (0.6 + 0.8 * noise(vec3(k.x * 0.3, y * 0.3, 0.4)).g);
			if (box < 0.0 && x < 0.25 && abs(y - 2.32) < 0.24) k2 = vec3(1.0, 0.56, 0.20) * 1.3 * beat;
			c = mix(c, mix(k2, kHaze, 1.0 - exp(-k.y * 0.0062)), solid);
			if (solid > 0.5) t = k.y;
		}
		if (k.y < t + 5.0) c += vec3(1.0, 0.46, 0.15) * 0.24 * beat * exp(-length(vec2(k.x, y - 2.3)) * 0.75);
	}
}

vec3 shore(vec3 o, vec3 d, bool mirrored, out float t, vec2 at)
{
	vec4 far = beyondAt(d);
	vec3 c = far.rgb + (mirrored ? vec3(0.0) : (0.5 * stars(d, 0.30, 0.034) * smoothstep(0.22, 0.5, d.y) + distantAt(at)) * (1.0 - far.a));
	t = 1e9;
	if (!mirrored && d.y < 0.03) {
		float k = 4.0, past = k;
		for (int i = 0; i < 28 && k < 330.0; i++) {
			vec3 p = o + d * k;
			if (p.y < land(p.xz)) {
				for (int j = 0; j < 4; j++) { float m = 0.5 * (past + k); vec3 e = o + d * m; if (e.y < land(e.xz)) k = m; else past = m; }
				t = k;
				break;
			}
			past = k;
			k *= 1.17;
		}
		if (t < 1e8) {
			vec3 p = o + d * t;
			vec4 g = noise(vec3(p.xz * 0.060, 0.3)), f = noise(vec3(p.xz * vec2(0.42, 0.24), 0.6));
			c = mix(vec3(0.018, 0.034, 0.024), vec3(0.066, 0.082, 0.040), f.g) * (0.6 + 0.8 * g.g);
			c = mix(c, vec3(0.330, 0.120, 0.180) * (0.6 + 0.6 * f.b), smoothstep(0.42, 0.60, g.a * 0.55 + f.b * 0.45)); // what has fallen
			c = mix(c, kHaze, 1.0 - exp(-t * 0.0062));
		}
	}
	bridge(o, d, t, c);
	trees(o, d, t, c, mirrored ? 9 : 15);
	lamps(o, d, t, c);
	return c;
}

vec3 place()
{
	vec3 d = way;
	float t, lake = d.y < 0.0 ? -from.y / d.y : 1e9;
	vec3 c = shore(from, d, false, t, q);
	if (lake < t) {
		vec3 p = from + d * lake, g = ground(q.y, facing.z, 9.0);
		vec4 a = noise(vec3(p.xz * vec2(0.075, 0.16) + vec2(time() * 0.004, -time() * 0.010), time() * 0.012)), b = noise(vec3(p.xz * vec2(0.24, 0.46) - vec2(time() * 0.008, time() * 0.016), 0.5 + time() * 0.020));
		vec2 lean = (vec2(a.r, a.a) - 0.5) * 0.050 + (vec2(b.r, b.a) - 0.5) * 0.040 * exp(-lake * 0.012) + rippled(g) * 0.10;
		vec3 glow = vec3(0.0);
		for (int i = 0; i < 8; i++) { // rings, where a strike touches the water
			vec4 s = happening[2 * i], e = happening[2 * i + 1];
			if (s.z <= 0.001) continue;
			vec2 u = p.xz - s.xy;
			float r = length(u), go = 5.5 * s.w, k = s.z * exp(-s.w * 0.75) * exp(-sq((r - go * 0.72) / (0.7 + 1.5 * s.w)));
			lean += u / max(r, 0.1) * cos((r - go) * 3.2) * k * 0.20;
			glow += e.rgb * (k * (0.5 + 0.5 * cos((r - go) * 3.2)) * 0.55 + s.z * exp(-s.w * 1.6) * 0.5 * exp(-r * 0.55));
		}
		vec3 r = normalize(vec3(d.x + lean.x, max(-d.y + lean.y, 0.004), d.z));
		float k2;
		vec3 m = shore(p, r, true, k2, vec2(9.0));
		c = mix(vec3(0.014, 0.012, 0.034), m, 0.34 + 0.60 * pow(1.0 - max(-d.y, 0.0), 4.0)) * 0.92 + glow;
		float rafts = smoothstep(0.55, 0.63, a.g + 0.22 * (b.b - 0.5)) * step(0.46, noise(vec3(p.xz * 0.95 + vec2(time() * 0.004, -time() * 0.010) * 6.0, 0.2)).b); // petals on it
		c = mix(c, vec3(0.62, 0.27, 0.32), rafts * 0.75 * exp(-lake * 0.012));
		c += airAt(airLit, g.xy).rgb * 0.12 * g.z * (0.3 + abs(rippled(g).y));
		c = mix(c, kHaze, 1.0 - exp(-lake * 0.0040));
	}
	// boughs over one's head, three deep
	for (int i = 0; i < 4; i++) {
		float f = float(i), z = 13.0 - 2.6 * f, side = i % 2 == 0 ? -1.0 : 1.0, k = (z - from.z * 0.0) / d.z;
		vec2 p = vec2(from.x * 0.5 + d.x * k, d.y * k);
		float x = side * p.x, high = 0.47 * z + 0.4 * f, along = x - 0.18 * z, sway = 0.05 * sin(time() * 0.7 + f * 2.0 + x * 0.5) * (1.0 + 0.1 * max(z - x, 0.0));
		if (along < 0.0 || p.y < high * 0.35) continue;
		float line_ = high - 0.13 * z + 0.030 * along * along + 0.35 * (noise(vec3(x * 0.10, 0.3 + 0.2 * f, 0.4)).r - 0.5) * 2.0 + sway, e = p.y - line_, w = thin * k, wood = abs(e) - 0.018 * along - 0.015;
		float twig = abs(e + 0.9 * abs(fract(x * 0.42 + 0.3 * f) - 0.5) - 0.24 + 0.1 * sin(x * 2.0)) - 0.016;
		vec4 a = noise(vec3(p.x * 0.20 + 0.3 * f, (p.y - sway) * 0.20, 0.2 + 0.3 * f)), b = noise(vec3(p.x * 0.85, (p.y - sway) * 0.85, 0.3 * f));
		float buds = 0.50 * b.b + 0.50 * noise(vec3(p.x * 1.5, (p.y - sway) * 1.5, 0.4 + 0.3 * f)).g, in_ = 0.42 - 1.9 * smoothstep(2.2, 0.0, along) - abs(e + 0.10) * 0.75 + (a.b - 0.45) * 1.7 + (buds - 0.45) * 1.5, leaf = smoothstep(-0.03 - w, 0.03 + w, in_);
		float solid = 1.0 - smoothstep(-w, w, min(wood, max(twig, abs(e) - 0.75)));
		solid *= smoothstep(-0.30, -0.02, in_);
		vec3 k2 = mix(vec3(0.016, 0.009, 0.014), bloom(b.g, clamp(0.30 + 0.42 * e + 2.2 * (buds - 0.45) + 0.6 * (a.b - 0.45), 0.0, 1.0)) * 0.85, leaf);
		c = mix(c, k2, max(solid, leaf));
	}
	return c * 0.70;
}
#endif
