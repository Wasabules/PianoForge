// SPDX-License-Identifier: AGPL-3.0-or-later
// Magic: a castle on an island that floats over a sea of cloud, smaller islands about it, great circles that turn around it
// as those of an astrolabe do; the strikes open others in the sky (place.cpp). The moon, and all the stars there can be.
#ifdef FAR
vec4 beyond(vec3 d)
{
	float low = d.y / max(d.z, 0.05), up = max(low, 0.0), x = d.x / max(d.z, 0.05);
	vec3 c = mix(vec3(0.62, 0.230, 0.430), vec3(0.200, 0.080, 0.400), smoothstep(0.0, 0.26, up));
	c = mix(c, vec3(0.022, 0.020, 0.150), smoothstep(0.14, 0.62, up));
	// veils of stardust
	vec2 p = vec2(x, up);
	vec4 a = noise(vec3(p * 0.34 + 0.2, 0.3)), b = noise(vec3(p * 0.9 + (a.rg - 0.5) * 0.5, 0.7));
	float veil = smoothstep(0.42, 0.80, a.g * 0.6 + b.a * 0.4), hides = 0.0;
	c += (mix(vec3(0.10, 0.18, 0.42), vec3(0.46, 0.12, 0.34), smoothstep(0.35, 0.65, a.r)) * veil * (0.5 + b.g)) * smoothstep(0.05, 0.4, up) * 0.75;
	// the moon, near and pale, a part of it in its own shadow
	vec2 m = vec2(x - 0.50, up - 0.52) / 0.135;
	float r = length(m), sea = noise(vec3(m * 0.13 + 0.4, 0.2)).g, lit = cut(-0.10, dot(m, normalize(vec2(-0.75, 0.35))) + 0.45 * sqrt(max(1.0 - r * r, 0.0)), 0.05);
	float in_ = 1.0 - smoothstep(0.985, 1.0, r);
	c += vec3(0.50, 0.34, 0.62) * 0.22 * exp(-max(r - 1.0, 0.0) * 1.8);
	c = mix(c, mix(vec3(0.160, 0.085, 0.30), vec3(1.05, 0.96, 0.92) * (0.80 + 0.25 * cut(0.50, sea, 0.03)), lit), in_);
	hides = in_;
	Heap h = Heap(-330.0, 2.1, 0.96, 150.0, 0.71, time() * 0.016); // the sea of cloud
	float t = heapMet(from, d, 260.0, 9000.0, h, 52);
	if (t > 0.0) {
		vec3 e = from + d * t;
		float day = heapLit(e, normalize(vec3(0.62, 0.22, 0.45)), h) + 0.10 * (noise(e * 0.0021).g - 0.5);
		vec3 k = mix(vec3(0.150, 0.070, 0.300), vec3(0.330, 0.130, 0.420), cut(0.36, day, 0.05));
		k = mix(k, vec3(0.60, 0.250, 0.500), cut(0.66, day, 0.05));
		k = mix(k, vec3(1.0, 0.62, 0.68), cut(0.90, day, 0.05));
		c = mix(k, vec3(0.62, 0.230, 0.430), smoothstep(700.0, 8000.0, t) * 0.75);
		hides = 1.0;
	} else if (low < 0.0) { c = vec3(0.55, 0.20, 0.42); hides = 1.0; }
	return vec4(c, hides);
}
#else
vec3 heaven(vec3 d)
{
	vec4 far = beyondAt(d);
	if (far.a > 0.995) return far.rgb;
	return far.rgb + (stars(d, 0.60, 0.030) * smoothstep(0.02, 0.35, d.y) + distantAt(seenAt(d))) * (1.0 - far.a);
}
float polygon(vec2 p, float n, float r) { float a = atan(p.x, p.y), k = 6.28318 / n; return abs(cos(floor(0.5 + a / k) * k - a) * length(p) - r); }
// A circle of power, on its plane (p: 1 at its rim): two rims, letters that turn between them, a star, planets on their ways.
float seal(vec2 p, float turned, float seed, float w)
{
	float r = length(p), a = atan(p.y, p.x), l = 0.0, sharp = 1.0 / max(w, 0.004);
	if (r > 1.06) return 0.0;
	l += clamp(1.2 - abs(r - 1.0) * sharp, 0.0, 1.0) + clamp(1.2 - abs(r - 0.86) * sharp, 0.0, 1.0) + 0.7 * clamp(1.0 - abs(r - 0.46) * sharp, 0.0, 1.0);
	float n = 28.0 + 8.0 * floor(seed * 4.0), u = (a + turned) / 6.28318 * n, id = floor(u); // letters
	vec2 g = vec2(fract(u), (r - 0.875) / 0.11), cell = floor(g * vec2(4.0, 5.0));
	l += step(0.0, g.y) * step(g.y, 1.0) * step(0.18, g.x) * step(g.x, 0.90) * step(0.52, hash(cell + id * 7.0 + seed * 91.0)) * 0.9;
	vec2 q2 = turn(-turned * 1.6) * p;
	float sides = 3.0 + floor(seed * 2.99);
	l += 0.8 * clamp(1.1 - polygon(q2, sides, 0.86 * cos(3.14159 / sides)) * sharp, 0.0, 1.0) * step(r, 0.87) + 0.8 * clamp(1.1 - polygon(-q2, sides, 0.86 * cos(3.14159 / sides)) * sharp, 0.0, 1.0) * step(r, 0.87);
	for (int i = 0; i < 3; i++) {
		float b = turned * (2.2 - 0.9 * float(i)) + 2.1 * float(i) + seed * 6.0;
		float o = length(p - 0.66 * vec2(cos(b), sin(b))) - 0.075;
		l = o < 0.0 ? 0.25 : l;
		l += clamp(1.2 - abs(o) * sharp, 0.0, 1.0) + 0.5 * clamp(1.0 - abs(r - 0.66) * sharp, 0.0, 1.0) * float(i == 0);
	}
	return min(l, 1.6);
}
// The same somewhere in the world: its middle, what it faces, how large.
vec3 circle(vec3 o, vec3 d, vec3 at, vec3 n, float size, float turned, float seed, vec3 tint, float until)
{
	float k = dot(at - o, n) / dot(d, n);
	if (k < 0.5 || k > until) return vec3(0.0);
	vec3 e = o + d * k - at, u = normalize(cross(n, vec3(0.31, 0.9, 0.17))), v = cross(n, u);
	vec2 p = vec2(dot(e, u), dot(e, v)) / size;
	float w = 0.007 + thin * k / size / max(abs(dot(d, n)), 0.12);
	return tint * (seal(p, turned, seed, w) + 0.10 * smoothstep(1.0, 0.7, length(p)) + 0.25 * exp(-abs(length(p) - 1.0) * 14.0));
}

// An island that floats: grass over, rock under, down to its points; it turns the same face to us.
void island(inout float t, inout vec3 c, vec3 o, vec3 d, vec3 at, float wide, float deep, float seed)
{
	vec2 k = passes(o, d, at.xz);
	if (k.y < 0.0 || k.y > t || abs(k.x) > wide * 1.1) return;
	float y = o.y + d.y * k.y - at.y, s = k.x / wide, w = thin * k.y;
	float round_ = sqrt(max(1.0 - s * s, 0.0)), a = noise(vec3(s * 0.55 + seed, 0.3, seed)).g, b = noise(vec3(s * 1.9 + seed * 3.0, 0.6, seed)).a;
	float top = wide * 0.10 * (noise(vec3(s * 0.5 + seed, 0.8, 0.1)).r - 0.3) * round_, bottom = -deep * round_ * (0.30 + 0.75 * a + 0.5 * (b - 0.4)) * (0.55 + 0.45 * round_);
	if (y > top || y < bottom) return;
	float rock = noise(vec3(s * 1.3 + seed, y / deep * 0.42, seed)).g, lit = 0.55 * s + 0.35 + 0.9 * (rock - 0.5) + 0.35 * y / deep;
	c = mix(vec3(0.070, 0.036, 0.170), vec3(0.200, 0.090, 0.290), cut(0.20, lit, 0.04));
	c = mix(c, vec3(0.62, 0.32, 0.50), cut(0.55, lit, 0.04));
	float turf = top - y - wide * (0.030 + 0.045 * noise(vec3(s * 3.1, 0.2, seed)).b);
	if (turf < 0.0) c = mix(vec3(0.040, 0.150, 0.210), vec3(0.24, 0.42, 0.36), cut(0.42, 0.5 * s + 0.4 + 0.3 * (b - 0.4), 0.05));
	c = mix(c, vec3(0.50, 0.19, 0.42), 1.0 - exp(-k.y * 0.0012));
	t = k.y;
}
// A round tower under its roof, its windows lit.
void tower(inout float t, inout vec3 c, vec3 o, vec3 d, vec3 at, float r, float high, float roof, float seed)
{
	vec2 k = passes(o, d, at.xz);
	if (k.y < 0.0 || k.y > t || abs(k.x) > r * 1.5) return;
	float y = o.y + d.y * k.y - at.y, s = k.x / r, w = thin * k.y;
	if (y < 0.0 || y > high + roof * 1.25) return;
	vec3 stone;
	if (y < high) {
		float crown = step(high - r * 0.45, y) * 0.16;
		if (abs(s) > 1.0 + crown) return;
		stone = mix(vec3(0.200, 0.120, 0.360), vec3(0.88, 0.74, 0.86), cut(0.02, s + 0.15 * crown, 0.05));
		stone = mix(stone, stone * 0.72, step(0.90, fract(y / r * 0.9)) * 0.6);
		vec2 g = vec2(asin(clamp(s, -1.0, 1.0)) * 2.2, y / (r * 1.7)), id = floor(g + vec2(0.5, 0.0));
		g = vec2(fract(g.x + 0.5) - 0.5, fract(g.y) - 0.5);
		if (hash(id + seed * 31.0) > 0.42 && abs(g.x) < 0.20 && g.y < 0.18 + 0.12 * sqrt(max(1.0 - sq(g.x / 0.20), 0.0)) && g.y > -0.20 && crown < 0.01) stone = vec3(1.25, 0.86, 0.42) * (0.9 + 0.1 * sin(time() * 1.3 + seed * 20.0 + id.y));
	} else {
		float u = (y - high) / roof, wide = 1.35 * pow(max(1.0 - u, 0.0), 1.25);
		if (u > 1.0) { // its flag
			float f = k.x - 0.0, fly = 0.10 * r * sin(time() * 4.0 + f / r * 4.0 + seed * 9.0);
			if (abs(f) < w + 0.03 * r) stone = vec3(0.7, 0.5, 0.3);
			else if (f > 0.0 && f < r * 0.9 && abs(y - high - roof * 1.17 - fly) < r * 0.24 * (1.0 - f / r)) stone = vec3(1.0, 0.36, 0.52);
			else return;
		} else {
			if (abs(s) > wide) return;
			stone = mix(vec3(0.090, 0.070, 0.340), vec3(0.30, 0.32, 0.86), cut(0.0, s / max(wide, 0.01) + 0.05, 0.06));
			stone = mix(stone, stone * 1.35, step(0.80, fract(u * 6.0)) * 0.5);
		}
	}
	c = mix(stone, vec3(0.50, 0.19, 0.42), 1.0 - exp(-k.y * 0.0012));
	t = k.y;
}

vec3 place()
{
	vec3 c = heaven(way), o = from, d = way;
	float t = 1e9, floats = 1.6 * sin(time() * 0.23);
	vec3 castle = vec3(-30.0, 26.0 + floats, 190.0);
	// the great circles that turn about it: what is behind it is drawn before it
	vec3 rings_ = vec3(0.0);
	vec3 gold = vec3(1.0, 0.72, 0.38), rose = vec3(1.0, 0.45, 0.72), blue = vec3(0.42, 0.72, 1.0);
	float s = time() * 0.10;
	vec3 heart = castle + vec3(0.0, 16.0, 0.0);
	// the castle and its island, nearest first
	tower(t, c, o, d, castle + vec3(-13.0, 0.0, -12.0), 3.0, 14.0, 9.0, 0.1);
	tower(t, c, o, d, castle + vec3(15.0, 0.0, -10.0), 3.4, 17.0, 10.0, 0.2);
	tower(t, c, o, d, castle + vec3(3.0, 0.0, -14.0), 2.2, 9.0, 6.0, 0.3);
	{ // the wall between them
		float k = (castle.z - 11.0 - o.z) / d.z;
		vec3 e = o + d * k - castle;
		if (k < t && abs(e.x) < 15.0 && e.y > 0.0 && e.y < 7.5 + 0.9 * step(0.5, fract(e.x * 0.55))) {
			t = k;
			c = mix(vec3(0.24, 0.150, 0.40), vec3(0.72, 0.56, 0.74), cut(0.0, noise(vec3(e.x * 0.02, e.y * 0.05, 0.3)).r - 0.46, 0.02));
			if (abs(e.x + 5.0) < 2.2 && e.y < 3.2 + sqrt(max(4.84 - sq(e.x + 5.0), 0.0))) c = vec3(1.1, 0.70, 0.34) * (0.5 + 0.5 * smoothstep(6.0, 0.0, e.y));
		}
	}
	tower(t, c, o, d, castle + vec3(-7.0, 5.0, -2.0), 3.6, 21.0, 12.0, 0.4);
	tower(t, c, o, d, castle + vec3(8.0, 5.0, -1.0), 3.0, 26.0, 12.0, 0.5);
	tower(t, c, o, d, castle + vec3(0.0, 6.0, 4.0), 4.6, 34.0, 17.0, 0.6);
	tower(t, c, o, d, castle + vec3(17.0, 2.0, 5.0), 2.4, 18.0, 9.0, 0.7);
	tower(t, c, o, d, castle + vec3(-18.0, 2.0, 5.0), 2.6, 20.0, 9.0, 0.8);
	island(t, c, o, d, castle + vec3(0.0, 1.5, -14.0), 30.0, 34.0, 0.13);
	// smaller ones, near and far
	for (int i = 0; i < 7; i++) {
		vec4 h = vec4(hash2(vec2(float(i), 3.0)), hash2(vec2(float(i), 8.0)));
		float z = 70.0 + 62.0 * float(i), wide = 4.0 + 7.0 * h.z;
		vec3 at = vec3((i % 2 == 0 ? 1.0 : -1.0) * (0.30 + 0.42 * h.x) * z, (0.02 + 0.34 * h.y) * z + 1.8 * sin(time() * (0.2 + 0.1 * h.w) + h.x * 9.0), z);
		if (h.w > 0.45) tower(t, c, o, d, at + vec3(wide * 0.2, 0.5, -1.0), wide * 0.13, wide * 0.7, wide * 0.45, h.x);
		island(t, c, o, d, at, wide, wide * (0.9 + 0.6 * h.x), h.y);
	}
	float beat = 0.55 + 0.45 * energy();
	rings_ += circle(o, d, heart, normalize(vec3(0.25 * sin(s), 0.92, -0.42 + 0.2 * cos(s * 0.7))), 50.0, s * 1.3, 0.30, gold, t) * 0.50;
	rings_ += circle(o, d, heart, normalize(vec3(cos(s * 0.8), 0.30, sin(s * 0.8) - 0.4)), 40.0, -s * 1.7, 0.80, rose, t) * 0.24;
	rings_ += circle(o, d, heart + vec3(0.0, 10.0, 30.0), normalize(vec3(0.12 * sin(s * 1.3), 0.10, -1.0)), 84.0, s * 0.6, 0.55, blue, t) * 0.20;
	c += rings_ * beat * 0.75;
	// those that the strikes open
	for (int i = 0; i < 8; i++) {
		vec4 a = happening[2 * i], b = happening[2 * i + 1];
		if (a.w <= 0.0) continue;
		float age = b.w, opens = 1.0 - exp(-age * 5.0), goes = smoothstep(4.2, 2.2, age), h = fract(a.w * 7.3);
		float size = a.w * (0.25 + 0.75 * opens) * (1.0 + 0.05 * age);
		c += circle(o, d, a.xyz, normalize(vec3(0.7 * (h - 0.5), 0.55 * (fract(h * 9.0) - 0.4), -1.0)), size, (h < 0.5 ? 1.0 : -1.0) * (0.5 * age + 2.2 * (1.0 - opens)), h, b.rgb, t) * goes * (0.55 + 2.4 * exp(-age * 3.5));
	}
	return c * mix(vec3(0.28, 0.28, 0.38), vec3(0.46), smoothstep(0.2, 1.0, dot(c, vec3(0.33))));
}
#endif
