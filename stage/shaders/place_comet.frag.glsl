// SPDX-License-Identifier: AGPL-3.0-or-later
// The night of the comet, from the rim of a mountain that holds a lake: the town around it, its streets and its cars, seas of
// cloud beyond, and over them a comet (place.cpp: each time another), of which the lake shows the light.
// The ground, on a map that is drawn once: 13 km each way from the foot of where one stands.
const float kWide = 13000.0;
const vec2 kCorner = vec2(-6500.0, 0.0);
const vec3 kLast = vec3(-0.82, 0.26, 0.50); // the last light comes from the left, low
vec4 landAt(vec2 p) { return textureLod(map, (p - kCorner) / kWide, 0.0); } // its height, how far from the water, how lit, its woods
float land(vec2 p) { return landAt(p).x; }

#ifdef GROUND
// Three waters that run into each other, their shores bitten by the land: how far from them one is, along the ground.
float shoreFrom(vec2 p)
{
	vec2 w = p + (vec2(noise(vec3(p * 0.00042, 0.15)).r, noise(vec3(p * 0.00042, 0.65)).r) - 0.5) * 760.0;
	float a = length((w - vec2(-260.0, 1420.0)) * vec2(0.80, 1.0)) - 560.0, b = length((w - vec2(640.0, 2250.0)) * vec2(0.72, 1.0)) - 640.0, c = length((w - vec2(-1150.0, 2500.0)) * vec2(0.8, 1.15)) - 520.0;
	float k = 210.0, h = max(k - abs(a - b), 0.0) / k, d = min(a, b) - h * h * k * 0.25;
	h = max(k - abs(d - c), 0.0) / k;
	return min(d, c) - h * h * k * 0.25 + 46.0 * (noise(vec3(p * 0.0021, 0.4)).g - 0.5) * 2.0;
}
float raised(vec2 p)
{
	float in_ = shoreFrom(p), up = smoothstep(70.0, 1500.0, in_), far = smoothstep(2300.0, 7000.0, p.y + 0.35 * abs(p.x)), lots = 0.35 + 1.25 * noise(vec3(p * 0.000060, 0.9)).r;
	float hills = 110.0 + 210.0 * (noise(vec3(p * 0.00031, 0.7)).g - 0.35);
	return clamp(in_ * 0.10, -8.0, 9.0) + up * (hills + crestsAt(p, 0.000072) * mix(400.0, 1650.0, far) * lots) * (1.0 - smoothstep(1500.0, 300.0, p.y) * smoothstep(900.0, 200.0, abs(p.x)));
}
vec4 mapped(vec2 at)
{
	vec2 p = kCorner + at * kWide;
	float h = raised(p), e = 14.0, open = 1.0;
	vec3 n = normalize(vec3(h - raised(p + vec2(e, 0.0)), e, h - raised(p + vec2(0.0, e))));
	for (int i = 0; i < 18; i++) { // what stands before the light
		float s = 40.0 * pow(1.28, float(i));
		open = min(open, 0.5 + (h + kLast.y / length(kLast.xz) * s - raised(p + normalize(kLast.xz) * s)) / (0.10 * s + 12.0));
	}
	float woods = noise(vec3(p * 0.0037 + 0.15 * noise(vec3(p * 0.004, 0.2)).r, 0.4)).b;
	return vec4(h, shoreFrom(p), clamp(dot(n, normalize(kLast)) * 1.15 + 0.10, 0.0, 1.0) * clamp(open, 0.0, 1.0) * 0.78 + 0.34 * clamp(dot(n, normalize(vec3(0.55, 0.35, -0.75))), 0.0, 1.0), woods);
}
#endif

// Where the town is: on the near shore to the right, some of it to the left, a village across; the rest is forest.
float peopled(vec2 p, float in_)
{
	float near_ = exp(-dot((p - vec2(620.0, 1180.0)) / vec2(560.0, 520.0), (p - vec2(620.0, 1180.0)) / vec2(560.0, 520.0))), left = 0.75 * exp(-dot((p - vec2(-1000.0, 1500.0)) / vec2(330.0, 420.0), (p - vec2(-1000.0, 1500.0)) / vec2(330.0, 420.0)));
	float across = 0.8 * exp(-dot((p - vec2(-250.0, 2550.0)) / vec2(420.0, 330.0), (p - vec2(-250.0, 2550.0)) / vec2(420.0, 330.0)));
	return clamp((near_ + left + across) * 1.5 - 0.15, 0.0, 1.0) * smoothstep(12.0, 34.0, in_) * smoothstep(620.0, 260.0, in_);
}

#if !defined(GROUND) && !defined(FAR)
// A comet: its head, its veils, the ray of dust that bends and is combed, the ray of gas that is straight and torn.
vec3 cometIn(vec2 p, vec4 a, vec4 b, vec4 k)
{
	if (a.w <= 0.001) return vec3(0.0);
	vec2 u = (p - a.xy) / a.z, d = b.xy;
	float l = dot(u, d), s = dot(u, vec2(-d.y, d.x)), r = length(u), t = time(), wild = b.w, side = k.y;
	if (l < -0.4 || l > 3.2 || abs(s) > 0.35 + 0.9 * max(l, 0.0) + 0.3 * l * l) return vec3(0.0); // (nothing of it goes there)
	vec3 gas = mix(vec3(0.16, 0.55, 1.0), vec3(0.18, 0.95, 0.72), smoothstep(0.55, 0.85, b.z)), dust = mix(vec3(1.0, 0.62, 0.40), vec3(1.0, 0.50, 0.66), smoothstep(0.2, 0.6, b.z));
	vec3 c = vec3(0.0);
	float along = max(l, 0.0), on = smoothstep(-0.02, 0.05, l);
	// the gas: threads that wave as the wind of the sun does, knots that run away along them
	float bent = (noise(vec3(along * 0.55 - t * 0.012, k.x, 0.2)).r - 0.5) * 0.10 * along + (noise(vec3(along * 2.2 - t * 0.03, k.x, 0.6)).r - 0.5) * 0.030 * smoothstep(0.1, 0.6, along);
	float sg = s - bent, wide = 0.012 + 0.050 * along, threads = 0.0;
	for (int i = 0; i < 5; i++) {
		float f = float(i) - 2.0, to = f * 0.42 * wide + (noise(vec3(along * 1.1 - t * 0.02, k.x + 0.17 * f, 0.4)).g - 0.5) * wide * 1.6;
		threads += exp(-sq((sg - to) / (0.0022 + 0.0065 * along))) * (0.35 + 0.9 * noise(vec3(along * 0.8 - t * 0.05, 0.3 * f, k.x)).g);
	}
	c += gas * (threads * 0.75 + 0.22 * exp(-sq(sg / wide))) * on * exp(-along * (1.7 + wild)) * 0.95;
	// the dust: wider, bent back along the comet's way, combed into bands that lean over it
	float bow = side * (0.10 + 0.16 * wild) * along * along + side * 0.05 * along, open = 0.016 + (0.20 + 0.12 * wild) * along, x = (s - bow) / open;
	float comb = noise(vec3(x * 0.42 + along * 0.55, along * 0.16 - x * 0.10, k.x)).g, fine = noise(vec3(x * 1.4 + along * 0.8, along * 0.30, k.x + 0.5)).a;
	float body = exp(-sq(x) * 1.9) * (0.16 + 1.15 * smoothstep(0.36, 0.70, comb) + 0.75 * max(fine - 0.42, 0.0)), edge = smoothstep(-1.9, -0.1, x * side) * 0.5 + 0.5;
	c += mix(vec3(1.0, 0.93, 0.80), dust, smoothstep(0.03, 0.45, along)) * body * edge * on * (0.62 * exp(-along * (2.3 - 0.6 * wild)) + 0.55 * exp(-along * 11.0));
	// the head: a point that boils, hoods of light thrown toward the sun, a halo
	float face = atan(s, -l), beat = 1.0 + 0.12 * sin(t * 1.7 + k.x * 9.0) + 0.8 * pulse.w;
	float hood = 0.0;
	for (int i = 0; i < 3; i++) hood += exp(-sq((r - 0.020 - 0.013 * float(i) - 0.006 * fract(t * 0.20 + k.x)) / 0.0035)) * (0.6 - 0.15 * float(i)) * smoothstep(2.0, 0.2, abs(face + 0.5 * sin(t * 0.3 + k.x * 7.0)));
	c += (gas * 0.5 + vec3(0.55, 0.65, 0.60)) * (1.1 * exp(-r * 60.0) + 0.055 * exp(-r * 11.0) + 0.45 * hood) * beat + vec3(1.0, 0.98, 0.92) * 7.0 * exp(-sq(r / 0.0065)) * beat;
	// what breaks off a wild one, each piece with its own small ray
	if (wild > 0.45)
		for (int i = 0; i < 4; i++) {
			float f = float(i), h = fract(k.x * 17.0 + f * 0.37), gone = clamp((k.z - 14.0 - 9.0 * f) / 40.0, 0.0, 1.0);
			vec2 m = u - d * (0.02 + 0.17 * gone * (0.6 + 0.6 * h)) - vec2(-d.y, d.x) * side * (0.03 + 0.09 * h) * gone * (mod(f, 2.0) * 2.0 - 1.0);
			float ml = dot(m, d), ms = dot(m, vec2(-d.y, d.x)) - side * 0.35 * ml * ml, mr = length(m);
			c += step(0.001, gone) * (vec3(1.0, 0.95, 0.85) * 2.6 * exp(-sq(mr / 0.0035)) + (gas * 0.4 + dust * 0.6) * (0.35 * exp(-mr * 40.0) + smoothstep(-0.004, 0.01, ml) * exp(-max(ml, 0.0) * 9.0) * exp(-sq(ms / (0.0035 + 0.06 * max(ml, 0.0)))) * 0.8)) * (0.5 + 0.5 * h);
		}
	return c * a.w * (0.75 + 0.35 * energy());
}

// What the sky holds, seen or in the lake: what is far, and what shines behind it.
vec3 heaven(vec3 d)
{
	vec4 far = beyondAt(d);
	if (far.a > 0.995) return far.rgb;
	vec2 at = seenAt(d);
	float up = max(d.y, 0.0) / max(d.z, 0.05);
	vec3 c = stars(d, 0.55, 0.021) * smoothstep(0.05, 0.30, up) * (0.75 + 6.0 * max(far.b - 0.06, 0.0));
	return far.rgb + (c + cometIn(at, happening[0], happening[1], happening[2]) + cometIn(at, happening[3], happening[4], happening[5]) + distantAt(at)) * (1.0 - far.a);
}

// The houses of the town, small boxes with roofs, met by going through their plots just over the ground.
vec4 town(vec3 o, vec3 d, float t, vec2 at)
{
	const float plot = 25.0;
	float back = min(9.5 / max(-d.y, 0.05), 90.0), level_ = land(at);
	vec3 p = o + d * (t - back);
	float left = back + 2.0;
	for (int i = 0; i < 6 && left > 0.0; i++) {
		vec2 id = floor(p.xz / plot), mid = (id + 0.5) * plot, h = hash2(id);
		float in_ = landAt(mid).y, many = peopled(mid, in_);
		if (h.x < many * (0.35 + 0.45 * smoothstep(0.35, 0.60, noise(vec3(mid * 0.0016, 0.8)).g))) {
			vec3 half_ = vec3(6.0 + 3.0 * h.y, 3.2 + 3.2 * step(0.78, h.y) + 1.0 * h.x, 5.5 + 3.0 * h.x), n, m = vec3(mid.x + 3.0 * (h.x - 0.5), land(mid) + half_.y, mid.y);
			vec2 k = boxWay(p - m, d, half_, n);
			if (k.x < k.y && k.x > -1.0) {
				vec3 w = p + d * k.x - m;
				vec3 c;
				if (n.y > 0.5) c = mix(vec3(0.018, 0.016, 0.040), vec3(0.036, 0.022, 0.034), step(0.5, h.y)) * (0.7 + 0.6 * step(w.z, 0.0));
				else {
					float s = abs(n.x) > 0.5 ? w.z : w.x;
					vec2 u = vec2(s / 3.4 + 0.5, (w.y + half_.y) / 3.2), g = fract(u);
					float on = step(0.50 + 0.35 * h.x, hash(floor(u) + id)) * (0.35 + 0.9 * fract(h.x * 37.0)) * step(0.22, g.x) * step(g.x, 0.80) * step(0.28, g.y) * step(g.y, 0.80);
					c = vec3(0.022, 0.016, 0.034) + mix(vec3(1.0, 0.46, 0.15), vec3(1.0, 0.86, 0.66), step(0.72, fract(h.y * 13.0))) * on * 1.9;
				}
				return vec4(c * mix(1.0, 0.55, smoothstep(1200.0, 2800.0, t)), 1.0);
			}
		}
		vec2 to = ((id + step(vec2(0.0), d.xz)) * plot - p.xz) / d.xz;
		float go = min(to.x, to.y) + 0.05;
		p += d * go;
		left -= go;
	}
	return vec4(0.0);
}

#endif
const vec3 kMist = vec3(0.110, 0.046, 0.088);
vec3 grounds(vec3 p, vec4 l, float t) // the colour of the land: woods, rock where it is steep and high, snow on the crests
{
	float e = 14.0, steep = length(vec2(land(p.xz + vec2(e, 0.0)) - l.x, land(p.xz + vec2(0.0, e)) - l.x)) / e;
	float woods = mix(l.w, 0.45, smoothstep(2500.0, 6500.0, t)), day = l.z + (woods - 0.45) * mix(0.75, 0.25, smoothstep(1500.0, 5000.0, t));
	vec3 c = mix(vec3(0.0070, 0.0075, 0.0250), vec3(0.026, 0.015, 0.046), cut(0.20, day, 0.04));
	c = mix(c, vec3(0.066, 0.029, 0.055), cut(0.36, day, 0.04));
	c = mix(c, vec3(0.200, 0.076, 0.076), cut(0.60, day, 0.05));
	float snow = smoothstep(700.0, 900.0, p.y + 260.0 * (woods - 0.5) - 330.0 * steep);
	return mix(c, mix(vec3(0.060, 0.050, 0.130), vec3(0.62, 0.300, 0.280), cut(0.40, l.z, 0.10)), snow);
}

#ifdef FAR
vec4 beyond(vec3 d)
{
	float up = max(d.y, 0.0) / max(length(d.xz), 0.05), late = 0.5 + 0.5 * sin(time() * 0.021); // the last of the day goes, and comes back in some minutes
	vec3 c = mix(vec3(0.42, 0.150, 0.075), vec3(0.150, 0.050, 0.130), smoothstep(0.0, 0.13, up));
	c = mix(c, vec3(0.024, 0.030, 0.120), smoothstep(0.08, 0.34, up)) * mix(0.55, 1.0, late);
	c = mix(c, vec3(0.0045, 0.0085, 0.0420), smoothstep(0.24, 0.72, up));
	float hides = 0.0;
	// the river of stars
	vec2 p = d.xy / max(d.z, 0.05);
	float band = dot(p - vec2(0.1, 0.42), normalize(vec2(-0.45, 1.0))), dustIn = noise(vec3(p * 0.42, 0.9)).g, dark = noise(vec3(p * 0.85 + 0.3, 0.2)).a;
	float milky = exp(-sq(band / 0.13)) * smoothstep(0.30, 0.80, dustIn) * (1.0 - 0.75 * smoothstep(0.50, 0.70, dark) * exp(-sq(band / 0.06)));
	c += (vec3(0.10, 0.12, 0.22) + vec3(0.12, 0.05, 0.08) * dustIn) * milky * smoothstep(0.10, 0.35, up) * 0.60 * mix(1.3, 0.7, late);
	// high thin clouds, combed, still lit from under
	float wisp = noise(vec3(p.x * 0.24 + time() * 0.0010, p.y * 1.9, 0.55)).g, under = noise(vec3(p.x * 0.24 + time() * 0.0010, p.y * 1.9 - 0.035, 0.55)).g, thick = smoothstep(0.55, 0.66, wisp) * smoothstep(0.62, 0.18, up) * 0.72;
	c = mix(c, mix(vec3(0.060, 0.034, 0.100), vec3(0.62, 0.215, 0.150), smoothstep(-0.03, 0.05, wisp - under)) * mix(0.6, 1.0, late), thick);
	hides = thick;
	// the mountains, from where the near ground ends
	float t = 3000.0, past = t, met = -1.0;
	if (d.y < 0.40)
		for (int i = 0; i < 110; i++) {
			vec3 e = from + d * t;
			float over_ = e.y - land(e.xz);
			if (over_ < 0.0) {
				for (int k = 0; k < 6; k++) { float m = 0.5 * (past + t); e = from + d * m; if (e.y < land(e.xz)) t = m; else past = m; }
				met = t;
				break;
			}
			past = t;
			t += max(over_ * 0.55, 12.0 + 0.0035 * t);
			if (t * d.z > 12800.0) break;
		}
	if (met > 0.0) {
		vec3 e = from + d * met;
		c = mix(grounds(e, landAt(e.xz), met), mix(kMist, vec3(0.30, 0.105, 0.105) * mix(0.55, 1.0, late), smoothstep(4000.0, 12000.0, met)), (1.0 - exp(-met * 0.00011 * exp(-max(e.y, 0.0) * 0.0009))) * 0.90);
		hides = 1.0;
	}
	// clouds that lie between them, in the last light
	Heap h = Heap(40.0, 2.1, 0.90, 215.0, 0.37, time() * 0.010);
	float cloud_ = heapMet(from, d, 3300.0, met > 0.0 ? met : 16000.0, h, 34);
	if (cloud_ > 0.0) {
		vec3 e = from + d * cloud_;
		float lit = heapLit(e, normalize(kLast), h);
		vec3 k = mix(vec3(0.070, 0.040, 0.125), vec3(0.56, 0.20, 0.17) * mix(0.55, 1.0, late), cut(0.52, lit, 0.05) * 0.65 + cut(0.72, lit, 0.05) * 0.35);
		float there = smoothstep(16000.0, 10000.0, cloud_) * 0.94 * smoothstep(3300.0, 3900.0, cloud_);
		c = mix(c, mix(k, kMist, 0.50 * smoothstep(3500.0, 14000.0, cloud_)), there);
		hides = max(hides, there);
	}
	return vec4(c, hides);
}
#endif

#if !defined(GROUND) && !defined(FAR)
vec3 place()
{
	vec3 d = way;
	vec3 c;
	float t = 500.0, met = -1.0;
	if (d.y < 0.16) {
		float past = t;
		for (int i = 0; i < 48; i++) {
			vec3 p = from + d * t;
			float over_ = p.y - land(p.xz);
			if (over_ < 0.0) {
				for (int k = 0; k < 5; k++) { float m = 0.5 * (past + t); vec3 e = from + d * m; if (e.y < land(e.xz)) t = m; else past = m; }
				met = t;
				break;
			}
			if (p.y < 0.0) break;
			past = t;
			t += max(over_ * 0.70, 6.0 + 0.006 * t);
			if (t > 3600.0) break;
		}
	}
	float water = d.y < 0.0 ? -from.y / d.y : 1e9;
	vec3 mist = kMist;
	if (met > 0.0 && met < water + 1.0) {
		vec3 p = from + d * met;
		vec4 l = landAt(p.xz);
		float in_ = l.y;
		c = grounds(p, l, met);
		if (in_ < 640.0 && met < 4200.0) {
			// the streets: around the lake, and up from it; their lamps, their cars
			float a = p.x + 0.35 * p.z, bent = p.x * 0.88 - p.z * 0.47 + 60.0 * sin(p.z * 0.006), homes = peopled(p.xz, in_), around = min(abs(in_ - 24.0), abs(in_ - 175.0)), up = abs(fract(bent / 165.0) - 0.5) * 165.0;
			float w = thin * met, road = min(around, homes > 0.12 ? up : 1e3), alongIt = around < up ? a : p.z * 0.88 + p.x * 0.47, on = max(homes, 0.30 * smoothstep(40.0, 20.0, in_));
			c = mix(c, vec3(0.055, 0.030, 0.038), smoothstep(5.0 + w, 3.0, road) * (0.3 + 0.7 * homes));
			float every = 40.0, lamp = length(vec2(road - 4.0, (fract(alongIt / every) - 0.5) * every));
			c += vec3(1.0, 0.56, 0.22) * (1.5 * exp(-sq(lamp / max(1.6, 1.3 * w))) * min(1.0, 2.2 / w) + 0.085 * exp(-lamp / 11.0)) * on + vec3(0.055, 0.026, 0.014) * homes;
			if (around < up) {
				float goes = in_ < 80.0 ? 1.0 : -1.0, s = alongIt / 110.0 - goes * time() * 0.12, id = floor(s), car = length(vec2(road - 1.5, (fract(s) - 0.5 + 0.3 * (hash(vec2(id, 3.0)) - 0.5)) * 110.0));
				c += (hash(vec2(id, 8.0)) < 0.5 ? vec3(1.0, 0.92, 0.75) : vec3(1.0, 0.10, 0.05)) * exp(-sq(car / max(2.2, 1.4 * w))) * 2.4 * (0.25 + homes);
			}
			vec4 house = town(from, d, met, p.xz);
			c = mix(c, house.rgb, house.a);
		}
		c += pulse.rgb * 0.010 * smoothstep(600.0, 0.0, in_);
		c = mix(c, mist, (1.0 - exp(-met * 0.00011)) * 0.90);
		t = met;
	} else if (water < 3600.0) { // the lake, a mirror hardly breathed on
		vec3 p = from + d * water, g = ground(q.y, facing.z, 9.0);
		vec2 lean = rippled(g) * 0.055, small = (vec2(noise(vec3(p.xz * 0.0022, time() * 0.05)).g, noise(vec3(p.xz * 0.0026 + 0.4, time() * 0.045)).a) - 0.5) * 0.035;
		vec3 r = normalize(reflect(d, normalize(vec3(small.x + lean.x, 1.0, small.y * 1.8 + lean.y))));
		r.y = max(r.y, 0.01);
		c = heaven(r);
		c = c * vec3(0.62, 0.68, 0.88) + vec3(0.004, 0.005, 0.016);
		// the lamps of the shore draw lines on it
		vec2 off = p.xz + vec2(d.x / max(d.z, 0.1), 1.0) * 170.0;
		c += vec3(1.0, 0.52, 0.20) * peopled(off, max(landAt(off).y, 30.0)) * (0.05 + 0.55 * smoothstep(0.54, 0.72, noise(vec3(p.x / max(p.z, 1.0) * 6.0, 0.3, 0.2)).a + 0.35 * (noise(vec3(p.x * 0.004, p.z * 0.013, time() * 0.11)).g - 0.5))) * 0.34;
		c = rings(c, g);
		t = water;
	} else {
		c = heaven(d);
		t = 1e5;
	}
	// where one stands: grass and a rail against the light, near
	float x = way.x / way.z, low = way.y / way.z + 0.300 + 0.016 * sin(x * 3.0 + standing.x * 0.02) + 0.006 * sin(x * 11.0), blade = abs(fract(x * 46.0 + 0.4 * sin(x * 9.0) + 0.10 * sin(time() * 1.4 + x * 6.0) * low * 40.0) - 0.5);
	float grass = low + 0.004 - 0.030 * (0.5 - blade) * hash(vec2(floor(x * 46.0 + 0.4 * sin(x * 9.0)), 3.0));
	c = mix(c, vec3(0.0060, 0.0050, 0.0150), 1.0 - smoothstep(-0.0015, 0.0015, grass));
	return c * 0.66;
}
#endif
