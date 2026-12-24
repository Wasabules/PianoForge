// SPDX-License-Identifier: AGPL-3.0-or-later
// A summer festival, from a boat on the river: houses on both banks, lanterns on lines from one to the other, a gate in the
// water, a pagoda, a bridge, hills; over them the fireworks (place.cpp), which light it all and are seen again in the water.
vec3 nightOver(vec3 d, vec2 at)
{
	float up = max(d.y, 0.0);
	vec3 c = mix(vec3(0.040, 0.022, 0.066), vec3(0.0035, 0.0055, 0.0230), smoothstep(0.0, 0.55, up));
	c += stars(d, 0.35, 0.030) * 0.55 * smoothstep(0.10, 0.40, up);
	// the smoke of what has burst drifts there, and what bursts lights it
	float smoke = noise(vec3(d.x * 0.55 + time() * 0.006, d.y * 0.9, time() * 0.008)).g * 0.65 + noise(vec3(d.x * 1.7 + time() * 0.012, d.y * 2.4, 0.4)).a * 0.35;
	c += (vec3(0.010, 0.008, 0.014) + flash.rgb * 0.045) * smoothstep(0.42, 0.75, smoke) * smoothstep(0.0, 0.2, up);
	return c + distantAt(at);
}
// Stuff that is lit by a warm fair and by the sky's bursts.
vec3 inLight(vec3 stuff, vec3 n, float warm) { return stuff * (vec3(0.030, 0.034, 0.075) + vec3(1.0, 0.42, 0.13) * warm + flash.rgb * (0.10 + 0.35 * max(n.y, 0.0) + 0.12 * abs(n.x))); }

void nearer(inout float t, inout vec3 c, float u, vec3 k) { if (u > 0.0 && u < t) { t = u; c = k; } }
void block(inout float t, inout vec3 c, vec3 o, vec3 d, vec3 at, vec3 h, vec3 stuff, float warm)
{
	vec3 n;
	vec2 k = boxWay(o - at, d, h, n);
	if (k.x < k.y && k.x > 0.0 && k.x < t) { t = k.x; c = inLight(stuff, n, warm); }
}

// One bank's row of houses: `o` and `d` turned so that it is on the right.
void houses(inout float t, inout vec3 c, vec3 o, vec3 d, float side)
{
	if (d.x < 1e-3) return;
	const float bank = 15.0, every = 8.5;
	// the quay's wall, and people along it
	float u = (bank - o.x) / d.x;
	vec3 p = o + d * u;
	if (p.y > -0.2 && p.y < 1.5) {
		float stones = 0.6 + 0.5 * hash(floor(vec2(p.z * 0.9 + 0.5 * floor(p.y * 2.2), p.y * 2.2)));
		nearer(t, c, u, inLight(vec3(0.060, 0.055, 0.062) * stones, vec3(-1.0, 0.0, 0.0), 0.10 + 0.45 * exp(-sq(fract(p.z / 6.0) * 6.0 - 3.0) * 0.5) * p.y));
	} else if (p.y < 3.3 && p.y > 1.4) {
		for (int i = 0; i < 2; i++) {
			float goes = (i == 0 ? 0.7 : -0.9) * (0.9 + 0.2 * side), z = p.z - goes * time() * 0.8 + 31.0 * float(i), id = floor(z / 1.7), h = hash(vec2(id, 5.0 + side + float(i) * 3.0));
			if (h < 0.45) continue;
			vec2 m = vec2((fract(z / 1.7) - 0.5) * 1.7 + 0.4 * (h - 0.7), p.y - 1.5 - 0.03 * abs(sin(time() * 5.0 + h * 40.0)));
			float tall = 1.35 + 0.35 * fract(h * 31.0), body = max(abs(m.x) - 0.20 - 0.05 * (1.0 - m.y / tall), abs(m.y - 0.36 * tall) - 0.40 * tall), head = length(m - vec2(0.0, tall * 0.88)) - 0.13;
			if (min(body, head) < 0.0) nearer(t, c, u - 0.01 * float(i), head < 0.0 ? vec3(0.014, 0.008, 0.007) : inLight(hsvLike(fract(h * 77.0)) * 0.30, vec3(-1.0, 0.0, 0.0), 0.32));
		}
	}
	float t0 = max((bank + 1.2 - o.x) / d.x, 0.0), z = o.z + d.z * t0, id = floor(z / every);
	for (int i = 0; i < 16; i++, id += 1.0) {
		float h = hash(vec2(id, side * 3.0 + 9.0)), h2 = fract(h * 57.0), tall = 3.4 + 3.0 * step(0.40, h) + 0.7 * h2, deep = 4.0, back = 1.4 + 1.3 * h2, half_ = 0.47 * every;
		vec3 at = vec3(bank + back + deep, 1.5 + 0.5 * tall, (id + 0.5) * every), n;
		vec3 oo = o - at;
		// its roof: two slopes that go past the walls, turned up a little
		float over_ = deep + 1.1, rise = 2.1;
		vec2 near_ = boxWay(oo - vec3(0.0, 0.5 * tall + 0.5 * rise, 0.0), d, vec3(over_, 0.5 * rise + 0.15, half_ + 0.25), n);
		if (near_.x < near_.y && near_.y > 0.0 && near_.x < t) {
			vec2 slope = normalize(vec2(rise, over_));
			for (int s = 0; s < 2; s++) {
				vec3 m = vec3(s == 0 ? -slope.x : slope.x, slope.y, 0.0);
				float off = dot(vec3(0.0, 0.5 * tall + rise, 0.0), m), k = (off - dot(oo, m)) / dot(d, m);
				vec3 w = oo + d * k;
				if (k > near_.x - 0.02 && k < near_.y + 0.02 && k < t && k > 0.0) {
					float tiles = 0.55 + 0.45 * smoothstep(0.1, 0.4, abs(fract(w.z * 2.6) - 0.5)), edge = smoothstep(over_ - 0.35, over_ - 0.10, abs(w.x));
					t = k;
					c = inLight(mix(vec3(0.045, 0.048, 0.070) * tiles, vec3(0.10, 0.09, 0.10), edge), m, 0.05 + 0.35 * edge);
				}
			}
			if (near_.x > 0.0 && near_.x < t && abs(n.z) > 0.5) { // its gable
				vec3 w = oo + d * near_.x;
				if (w.y - 0.5 * tall < rise * (1.0 - abs(w.x) / over_)) { t = near_.x; c = inLight(vec3(0.050, 0.032, 0.022), n, 0.12); }
			}
		}
		vec2 k = boxWay(oo, d, vec3(deep, 0.5 * tall, half_ - 0.25), n);
		if (k.x < k.y && k.x > 0.0 && k.x < t) {
			vec3 w = oo + d * k.x;
			t = k.x;
			vec3 wood = vec3(0.055, 0.030, 0.018) * (0.7 + 0.4 * hash(vec2(floor(w.z * 3.0), id)));
			c = inLight(wood, n, 0.16);
			if (n.x < -0.5) { // its front: paper windows lit from inside, a shop open under them, a cloth over its door
				float y = w.y + 0.5 * tall, s = w.z / (half_ - 0.25);
				bool shop = h2 > 0.35;
				vec2 pane = vec2(s * 3.0, (y - (tall > 5.0 ? 4.0 : 1.0)) / 1.5);
				float on = step(0.30, hash(vec2(floor(pane.x), id + 11.0))) * (0.85 + 0.15 * sin(time() * 0.7 + id));
				if (pane.y > 0.0 && pane.y < 1.0 && (tall > 5.0 || !shop)) {
					float bars = max(step(0.88, fract(pane.x)), max(step(0.92, fract(pane.x * 4.0)), step(0.90, fract(pane.y * 3.0))));
					vec3 inside = vec3(1.0, 0.56, 0.22) * (0.55 + 0.35 * noise(vec3(pane * 0.4, id * 0.13)).r);
					c = mix(c, inside * (1.0 - 0.80 * bars), on * step(abs(s), 0.94));
				}
				if (shop && y < 2.7) {
					float cloth = step(1.75, y) * step(0.05, abs(fract(s * 3.5 + 0.03 * sin(time() * 1.3 + y * 4.0)) - 0.5));
					vec3 in_ = vec3(1.0, 0.62, 0.30) * (0.45 + 0.5 * noise(vec3(w.z * 0.09, y * 0.12, id * 0.31)).b);
					c = mix(in_, inLight(hsvLike(h) * 0.22, n, 0.55), cloth) * step(abs(s), 0.93) + c * step(0.93, abs(s));
				}
				// round lanterns under its eaves
				vec2 l = vec2((fract(w.z * 0.55) - 0.5) / 0.55, y - min(tall, 3.15) + 0.42);
				float r = length(l * vec2(1.0, 0.85)) / 0.27;
				vec3 paper = hash(vec2(floor(w.z * 0.55), 2.0)) < 0.7 ? vec3(1.0, 0.17, 0.06) : vec3(1.0, 0.72, 0.36);
				c = mix(c, paper * (0.35 + 1.2 * exp(-r * r * 1.4)), 1.0 - cut(1.0, r, 0.08)) + paper * 0.13 * exp(-r * 0.8);
			}
		}
		if (t < 1e8) break; // (nothing further along the row is nearer)
	}
}

vec3 town(vec3 o, vec3 d, bool mirrored)
{
	float t = 1e9;
	vec3 c = vec3(0.0);
	vec3 side = vec3(d.x > 0.0 ? 1.0 : -1.0, 1.0, 1.0);
	houses(t, c, o * side, d * side, side.x);
	// the pagoda, behind the roofs on the right: five floors, each a little smaller, its eaves turned up
	vec3 at = vec3(38.0, 0.0, 104.0), n;
	if (boxWay(o - at - vec3(0.0, 20.0, 0.0), d, vec3(9.0, 21.0, 9.0), n).x < boxWay(o - at - vec3(0.0, 20.0, 0.0), d, vec3(9.0, 21.0, 9.0), n).y) {
		for (int i = 0; i < 5; i++) {
			float f = float(i), y = 5.0 + 5.2 * f, wide = 4.4 - 0.52 * f;
			vec3 foot = at + vec3(0.0, y, 0.0);
			vec2 k = boxWay(o - foot, d, vec3(wide, 1.9, wide), n);
			if (k.x < k.y && k.x > 0.0 && k.x < t) {
				vec3 w = o + d * k.x - foot;
				float s = abs(n.x) > 0.5 ? w.z : w.x, post = step(0.84, fract(s / wide * 1.5 + 0.5)), lit = step(abs(w.y + 0.2), 1.0) * (1.0 - post);
				t = k.x;
				c = inLight(vec3(0.20, 0.035, 0.020), n, 0.25) + vec3(1.0, 0.50, 0.18) * lit * 0.55;
			}
			float eaves = wide + 2.1;
			vec3 w = o - foot - vec3(0.0, 2.35, 0.0);
			k = boxWay(w, d, vec3(eaves, 0.75, eaves), n);
			if (k.x < k.y && k.x > 0.0 && k.x < t) { // a flat pyramid whose edges lift
				float a = k.x, b = k.y;
				for (int j = 0; j < 7; j++) {
					float m = mix(a, b, float(j) / 6.0);
					vec3 e = w + d * m;
					float r = max(abs(e.x), abs(e.z)) / eaves, roof = 0.75 - 1.75 * r + 0.95 * r * r * r;
					if (e.y < roof && e.y > roof - 0.75 && m < t) { t = m; c = inLight(vec3(0.040, 0.046, 0.066), vec3(0.0, 1.0, 0.0), 0.10 + 0.25 * r); break; }
				}
			}
		}
		block(t, c, o, d, at + vec3(0.0, 33.5, 0.0), vec3(0.16, 3.6, 0.16), vec3(0.14, 0.10, 0.05), 0.2);
	}
	// the gate that stands in the water
	at = vec3(-7.0, 0.0, 66.0);
	for (int i = 0; i < 2; i++) block(t, c, o, d, at + vec3(i == 0 ? -4.2 : 4.2, 4.6, 0.0), vec3(0.45, 5.0, 0.45), vec3(0.42, 0.050, 0.022), 0.45);
	block(t, c, o, d, at + vec3(0.0, 7.6, 0.0), vec3(5.0, 0.32, 0.30), vec3(0.42, 0.050, 0.022), 0.30);
	{
		vec3 w = o - at - vec3(0.0, 9.7, 0.0); // its lintel, bent
		float k = -w.z / d.z;
		vec3 e = w + d * k;
		if (k > 0.0 && k < t && abs(e.x) < 6.6 && abs(e.y - 0.020 * e.x * e.x) < 0.48) { t = k; c = inLight(e.y - 0.020 * e.x * e.x > 0.12 ? vec3(0.045, 0.040, 0.050) : vec3(0.42, 0.050, 0.022), vec3(0.0, 0.3, -1.0), 0.25); }
	}
	// a bridge, further
	{
		float k = (150.0 - o.z) / d.z;
		vec3 e = o + d * k;
		float arch = 2.6 + 4.2 * (1.0 - sq(e.x / 17.0)), under = 1.6 + 3.8 * (1.0 - sq(e.x / 12.5));
		if (k > 0.0 && k < t && abs(e.x) < 17.5) {
			if (e.y < arch && e.y > max(under, arch - 1.5) - step(12.5, abs(e.x)) * 9.0) { t = k; c = inLight(vec3(0.30, 0.040, 0.022), vec3(0.0, 0.2, -1.0), 0.35); }
			else if (e.y > arch && e.y < arch + 1.2 && (fract(e.x * 0.6) < 0.14 || abs(e.y - arch - 1.05) < 0.10)) { t = k; c = inLight(vec3(0.34, 0.045, 0.024), vec3(0.0, 0.4, -1.0), 0.45); }
			vec2 l = vec2((fract(e.x / 4.2) - 0.5) * 4.2, e.y - arch - 1.9);
			if (k <= t) c += (t < 1e8 ? 1.0 : 0.0) * vec3(1.0, 0.55, 0.22) * exp(-dot(l, l) * 1.5);
		}
	}
	bool sky = t > 1e8;
	if (sky) {
		// hills behind it all, a few lights on them
		float x = d.x / max(d.z, 0.05), ridge = 0.075 + 0.11 * (noise(vec3(x * 0.42, 0.6, 0.3)).r - 0.3) + 0.012 * noise(vec3(x * 3.0, 0.2, 0.8)).g, low = d.y / max(d.z, 0.05);
		vec2 at_ = seenAt(d);
		if (low < ridge) {
			c = mix(vec3(0.0050, 0.0060, 0.0180), vec3(0.030, 0.018, 0.038), smoothstep(ridge, 0.0, low)) + flash.rgb * (0.010 + 0.030 * smoothstep(ridge - 0.03, ridge, low));
			vec2 u = vec2(x, low) * 95.0;
			float home = step(0.86, hash(floor(u) + 4.0)) * smoothstep(0.7, 0.1, low / ridge);
			c += vec3(0.80, 0.42, 0.15) * home * exp(-dot(fract(u) - 0.5, fract(u) - 0.5) * 18.0) * 0.8;
		} else
			c = nightOver(d, at_);
	} else {
		float far = 1.0 - exp(-t * 0.0045); // the warm haze of the fair
		c = mix(c, vec3(0.040, 0.021, 0.030) + flash.rgb * 0.020, far);
	}
	// lanterns on their lines, across the river; the wind and the loud chords swing them
	if (!mirrored || d.z > 0.0)
		for (int i = 0; i < 7; i++) {
			float f = float(i), z = 15.0 * pow(1.36, f) + 3.0, k = (z - o.z) / d.z;
			if (k < 0.0 || k > t) break;
			vec3 e = o + d * k;
			float swing = 0.25 * sin(time() * 0.8 + f * 1.7) + 0.35 * pulse.w * sin(time() * 5.0 + f), high = 11.0 + 0.4 * f, sag = 3.2 + 0.4 * sin(f * 2.3);
			if (abs(e.x) > 15.5) continue;
			float rope = high - sag * (1.0 - sq(e.x / 15.5)), w = thin * k;
			c = mix(c, vec3(0.006, 0.004, 0.006), smoothstep(0.05 + w, 0.03, abs(e.y - rope)));
			float every = 1.75, id = floor(e.x / every), x = (id + 0.5) * every;
			vec2 l = vec2(e.x - x - 0.35 * swing * (0.6 + 0.4 * sin(id * 2.0)), e.y - (high - sag * (1.0 - sq(x / 15.5))) + 0.58);
			float r = length(l * vec2(1.0, 0.84)) / 0.46, h = hash(vec2(id, f));
			vec3 paper = h < 0.55 ? vec3(1.0, 0.15, 0.05) : h < 0.85 ? vec3(1.0, 0.66, 0.30) : vec3(1.0, 0.40, 0.55);
			float ribs = 0.80 + 0.20 * smoothstep(0.1, 0.35, abs(fract(l.y * 5.5) - 0.5)), round_ = 0.35 + 0.95 * exp(-r * r * 1.5);
			c = mix(c, paper * round_ * ribs * (0.92 + 0.08 * sin(time() * 7.0 + h * 60.0)) + flash.rgb * 0.06 * max(l.y, 0.0), 1.0 - cut(1.0, r, 0.05 + w));
			c += paper * 0.050 * exp(-r * 0.62);
			c = mix(c, vec3(0.010, 0.006, 0.004), step(abs(l.x), 0.17) * step(abs(abs(l.y) - 0.53), 0.055));
		}
	return c;
}

vec3 place()
{
	if (way.y > -1e-4) return town(from, way, false);
	float t = -from.y / way.y;
	vec3 p = from + way * t;
	vec3 n;
	if (abs(p.x) > 15.0) return town(from, way, false); // (the quay stands before the water there)
	float t1 = 1e9;
	vec3 g = ground(q.y, facing.z, 9.0);
	vec2 lean = rippled(g) * 0.35, small = vec2(noise(vec3(p.x * 0.050, p.z * 0.020 - time() * 0.030, time() * 0.045)).g, noise(vec3(p.x * 0.040 + 0.4, p.z * 0.016 - time() * 0.024, time() * 0.040)).a) - 0.5;
	vec3 up = normalize(vec3(small.x * 0.16 + lean.x, 1.0, small.y * 0.30 + lean.y)), r = reflect(way, up);
	r.y = max(r.y, 0.004);
	vec3 seen = town(vec3(p.x, 0.0, p.z), normalize(r), true);
	float grazing = pow(1.0 - max(dot(-way, up), 0.0), 3.0);
	vec3 c = seen * mix(vec3(0.42, 0.50, 0.72), vec3(0.88, 0.90, 0.98), grazing) + vec3(0.0020, 0.0040, 0.0110);
	c += (vec3(0.010, 0.012, 0.028) + flash.rgb * 0.05) * cut(0.60, noise(vec3(p.x * 0.03, p.z * 0.010 - time() * 0.03, time() * 0.05)).g, 0.05);
	return rings(c, g);
}
