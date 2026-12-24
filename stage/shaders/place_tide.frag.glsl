// SPDX-License-Identifier: AGPL-3.0-or-later
// The tide at dusk: a line that crosses a shallow sea, a train that comes by on it (place.cpp: its way, its cars, its colour),
// an island with a light, towers of cloud. The water shows all of it again.
const vec2 kLineAt = vec2(4.0, 60.0);
const vec2 kLineWay = vec2(0.8480, -0.5300); // the line comes from far away on the left, and passes near on the right

#ifdef FAR
vec4 beyond(vec3 d)
{
	float up = max(d.y, 0.0), late = 0.5 + 0.5 * sin(time() * 0.017 + 0.8), x = d.x / max(d.z, 0.05), low = d.y / max(d.z, 0.05);
	vec3 c = mix(mix(vec3(0.62, 0.270, 0.160), vec3(0.34, 0.130, 0.150), 1.0 - late), vec3(0.135, 0.120, 0.235), smoothstep(0.0, 0.26, up));
	c = mix(c, vec3(0.020, 0.044, 0.135), smoothstep(0.16, 0.62, up));
	float sun = length(vec2(x + 0.42, low - 0.012 - 0.030 * late)), hides = 0.0;
	c += vec3(1.0, 0.46, 0.18) * (0.34 * exp(-sun * 4.5) + 0.35 * exp(-sun * 16.0)) + vec3(1.0, 0.72, 0.42) * 2.2 * (1.0 - smoothstep(0.034, 0.036, sun)) * step(0.0, d.y);
	// combed clouds, very high
	float wisp = noise(vec3(x * 0.30 - low * 0.25 + time() * 0.0012, low * 1.5 + 0.10 * x, 0.15)).g, thick = smoothstep(0.50, 0.72, wisp) * smoothstep(0.08, 0.35, low) * 0.55;
	c = mix(c, mix(vec3(0.42, 0.210, 0.250), vec3(0.86, 0.42, 0.32), smoothstep(0.55, 0.75, wisp)), thick);
	hides = thick;
	// towers that rise from the sea, lit from the side where the sun goes down
	Heap h = Heap(420.0, 7.5, 0.80, 520.0, 0.62, time() * 0.0040);
	float t = heapMet(from, d, 6000.0, 32000.0, h, 44);
	if (t > 0.0) {
		vec3 p = from + d * t;
		float lit = heapLit(p, normalize(vec3(-0.75, 0.25, 0.35)), h), high = clamp((p.y - 420.0) / 3400.0, 0.0, 1.0);
		float under = heapLit(p, vec3(0.30, 0.95, -0.25), h); // (in their shade, the light of the sky)
		vec3 k = mix(vec3(0.150, 0.110, 0.215), vec3(0.220, 0.140, 0.225), cut(0.42, under, 0.04));
		k = mix(k, vec3(0.36, 0.180, 0.215), max(cut(0.40, lit, 0.04), 0.7 * cut(0.62, under, 0.04)));
		k = mix(k, mix(vec3(0.62, 0.300, 0.230), vec3(0.90, 0.52, 0.36), high) * mix(0.65, 1.0, late), cut(0.60, lit, 0.04));
		k = mix(k, k * 1.35 + 0.04, cut(0.82, lit, 0.05));
		c = mix(c, mix(k, c, 0.22 + 0.55 * smoothstep(9000.0, 32000.0, t) + 0.30 * (1.0 - smoothstep(0.0, 0.18, high))), 0.97);
		hides = 1.0;
	}
	// far lands in the haze, one behind the other
	for (int i = 0; i < 3; i++) {
		float f = float(i), u = x + from.x * (0.00005 + 0.00012 * f), ridge = (0.052 - 0.014 * f) * smoothstep(0.35, 0.75, noise(vec3(u * (0.45 + 0.2 * f) + 0.31 * f, 0.2 + 0.3 * f, 0.6)).r) + 0.006 * (noise(vec3(u * 3.0, 0.4, 0.3 * f)).g - 0.5);
		float in_ = (1.0 - smoothstep(-0.0008, 0.0008, low - ridge)) * step(0.004, ridge);
		c = mix(c, mix(vec3(0.33, 0.170, 0.190), vec3(0.120, 0.080, 0.150), f * 0.5), in_);
		hides = max(hides, in_);
	}
	return vec4(c, hides);
}
#else
vec3 dusk(vec3 d)
{
	vec4 far = beyondAt(d);
	if (far.a > 0.995) return far.rgb;
	float up = max(d.y, 0.0), late = 0.5 + 0.5 * sin(time() * 0.017 + 0.8);
	return far.rgb + (stars(d, 0.30, 0.030) * 0.55 * smoothstep(0.22, 0.55, up) * (1.3 - late) + distantAt(seenAt(d))) * (1.0 - far.a);
}

// A train: `at` its front along the line, `goes` which way, its cars; what is met of it, or the way it lets through.
void train(inout float t, inout vec3 c, vec3 o, vec3 d, vec4 k)
{
	if (k.z < 0.5) return;
	const float car = 17.0, gap = 0.7;
	float whole = k.z * (car + gap), mid = k.x - k.y * 0.5 * whole;
	vec3 oo = vec3(dot(o.xz - kLineAt, kLineWay) - mid, o.y - 2.75, dot(o.xz - kLineAt, vec2(-kLineWay.y, kLineWay.x))), dd = vec3(dot(d.xz, kLineWay), d.y, dot(d.xz, vec2(-kLineWay.y, kLineWay.x))), n;
	vec2 all_ = boxWay(oo, dd, vec3(0.5 * whole + 14.0, 2.6, 1.7), n);
	if (all_.x > all_.y || all_.y < 0.0 || all_.x > t) return;
	vec3 body = k.w < 0.35 ? vec3(0.52, 0.42, 0.30) : k.w < 0.6 ? vec3(0.30, 0.42, 0.50) : k.w < 0.8 ? vec3(0.50, 0.50, 0.52) : vec3(0.26, 0.40, 0.32), band = k.w < 0.35 ? vec3(0.42, 0.055, 0.040) : k.w < 0.6 ? vec3(0.62, 0.62, 0.58) : k.w < 0.8 ? vec3(0.55, 0.20, 0.050) : vec3(0.55, 0.46, 0.24);
	for (int i = 0; i < int(k.z + 0.5); i++) {
		vec3 m = oo - vec3(-0.5 * whole + (float(i) + 0.5) * (car + gap), 0.0, 0.0);
		// the body, its roof rounded: a box, then where the way goes on inside it
		vec2 w = boxWay(m, dd, vec3(0.5 * car, 1.55, 1.42), n);
		if (w.x < w.y && w.x > 0.0 && w.x < t) {
			vec3 e = m + dd * w.x;
			float s = e.x, y = e.y, light = 0.35 + 0.65 * clamp(dot(n, normalize(vec3(-0.5, 0.5, -0.35))), 0.0, 1.0) + 0.25 * max(-n.z, 0.0);
			vec3 k1 = mix(body, band, step(abs(y + 0.62), 0.20)) * light * vec3(0.62, 0.42, 0.42);
			k1 *= 1.0 - 0.55 * smoothstep(1.25, 1.55, y);
			if (abs(n.z) > 0.5) {
				float door = min(abs(abs(s) - 5.0), abs(s)), pane = abs(fract(s / 1.55) - 0.5);
				bool isDoor = door < 0.65;
				float glass = isDoor ? step(door, 0.50) * step(0.05, door) * step(abs(y - 0.15), 0.80) : step(pane, 0.42) * step(abs(y - 0.30), 0.62);
				if (glass > 0.5) { // inside: its lamps, its seats, those who ride in it
					vec3 r = e;
					float far = (sign(dd.z) * 1.35 - r.z) / dd.z;
					vec3 back = r + dd * far;
					float up = (1.40 - r.y) / max(dd.y, 1e-3);
					vec3 in_ = vec3(1.0, 0.70, 0.36) * (0.62 + 0.20 * smoothstep(-0.8, 1.2, back.y));
					if (dd.y > 0.0 && up < far) in_ = vec3(1.0, 0.90, 0.68) * (abs((r + dd * up).z) < 0.22 ? 2.0 : 0.75);
					else if (abs(back.y - 0.30) < 0.62 && abs(fract(back.x / 1.55) - 0.5) < 0.42) in_ = vec3(0.42, 0.22, 0.24); // the other windows, and the evening in them
					float mid_ = (0.55 * sign(dd.z) - r.z) / dd.z;
					vec3 who = r + dd * mid_;
					float id = floor(who.x / 0.95), h = hash(vec2(id, float(i) + k.w * 50.0));
					vec2 a = vec2((fract(who.x / 0.95) - 0.5) * 0.95, who.y + 0.10 + 0.10 * h);
					if (h > 0.52 && min(length(a - vec2(0.0, 0.36)) - 0.13, max(abs(a.x) - 0.25 + 0.10 * max(a.y, -0.5), a.y - 0.20)) < 0.0) in_ = vec3(0.10, 0.045, 0.045);
					k1 = in_ * 1.15;
				} else if (isDoor && abs(door - 0.62) < 0.04) k1 *= 0.45;
				k1 *= 1.0 - 0.8 * smoothstep(1.44, 1.55, -y);
			} else if (abs(n.x) > 0.5) { // its face: two panes, its lamps
				float front = step(0.0, n.x * k.y);
				if (abs(y - 0.45) < 0.55 && abs(abs(e.z) - 0.65) < 0.52) k1 = mix(vec3(0.05, 0.04, 0.07), vec3(1.0, 0.70, 0.36) * 0.5, 0.6);
				vec2 lamp = vec2(abs(e.z) - 0.85, y + 0.72);
				k1 += (front > 0.5 ? vec3(1.0, 0.92, 0.70) * 5.0 : vec3(1.0, 0.06, 0.03) * 2.0) * exp(-dot(lamp, lamp) * 45.0);
			} else k1 *= 0.9 + 0.3 * step(0.8, fract(s * 0.4));
			t = w.x;
			c = k1;
		}
		// its wheels, under it
		w = boxWay(m + vec3(0.0, 1.85, 0.0), dd, vec3(0.42 * car, 0.34, 1.1), n);
		if (w.x < w.y && w.x > 0.0 && w.x < t && abs(abs((m + dd * w.x).x) - 4.9) < 1.9) { t = w.x; c = vec3(0.020, 0.014, 0.024); }
	}
	// the light it throws before it
	float s = (k.y * 0.5 * whole - oo.x) / dd.x;
	vec3 a = vec3(k.y * 0.5 * whole, -0.7, 0.0) - oo;
	float along = max(dot(a, normalize(dd)), 0.0), off = length(a - normalize(dd) * along);
	if (along < t + 4.0) c += vec3(1.0, 0.80, 0.50) * (0.30 * exp(-off * 0.9) + 0.05 * exp(-off * 0.16)) * (0.4 + 0.6 * step(0.0, -dd.x * k.y));
}

vec3 seen(vec3 o, vec3 d, bool mirrored, out float t)
{
	t = 1e9;
	vec3 c = dusk(d);
	// an island: its trees, a house, a light that turns
	{
		float z = 420.0, k = (z - o.z) / d.z;
		vec3 e = o + d * k;
		vec2 p = e.xy - vec2(100.0, 0.0);
		float trees = 0.62 * noise(vec3(p * vec2(0.030, 0.040), 0.3)).b + 0.38 * noise(vec3(p * vec2(0.085, 0.11), 0.7)).b, hill = 17.0 * exp(-sq((p.x + 8.0) / 25.0)) + 6.5 * exp(-sq((p.x - 30.0) / 16.0)) + 16.0 * (trees - 0.45) * exp(-sq((p.x + 4.0) / 24.0)) - 1.0;
		if (k > 0.0 && p.y < hill) { t = k; c = mix(mix(vec3(0.030, 0.030, 0.050), vec3(0.120, 0.075, 0.075), cut(0.50, 0.62 * noise(vec3((p + vec2(1.6, -1.3)) * vec2(0.030, 0.040), 0.3)).b + 0.38 * noise(vec3((p + vec2(0.8, -0.7)) * vec2(0.085, 0.11), 0.7)).b - trees + 0.44 + 0.012 * p.y, 0.05)), vec3(0.26, 0.14, 0.17), 0.30); }
		float w = 1.9 - 0.055 * p.y;
		if (k > 0.0 && abs(p.x - 33.0) < w && p.y < 25.0 && p.y > 3.0) { t = k; c = mix(vec3(0.62, 0.38, 0.33), vec3(0.30, 0.20, 0.25), smoothstep(-0.5, 1.0, (p.x - 33.0) / w)) * (abs(fract(p.y * 0.12) - 0.5) < 0.25 ? 1.0 : 0.62); }
		if (k > 0.0 && abs(p.x - 33.0) < 1.3 && p.y >= 25.0 && p.y < 28.0) { t = k; c = vec3(1.0, 0.72, 0.38) * 1.2; }
		float turn_ = time() * 0.62, face = cos(turn_), side = sin(turn_);
		vec2 l = p - vec2(33.0, 26.5);
		if (k > 0.0) c += vec3(1.0, 0.80, 0.50) * (exp(-length(l) * 0.55) * (0.35 + 2.4 * pow(max(face, 0.0), 24.0)) + 0.16 * step(0.0, l.x * side) * exp(-abs(l.y - 0.02 * l.x) / (0.7 + 0.075 * abs(l.x))) * exp(-abs(l.x) * 0.009) * pow(abs(side), 0.7));
		vec2 home = p - vec2(12.0, 6.0);
		if (k > 0.0 && abs(home.x) < 3.4 && home.y > -5.0 && home.y < 2.2 + 1.6 * (1.0 - abs(home.x) / 3.4)) { c = home.y > 2.0 ? vec3(0.14, 0.060, 0.070) : abs(abs(home.x) - 1.5) < 0.55 && abs(home.y - 0.3) < 0.7 ? vec3(1.0, 0.62, 0.28) * 0.9 : vec3(0.36, 0.24, 0.24); t = k; }
	}
	// the line: its rails just over the water, its posts and their wires
	vec2 side = vec2(-kLineWay.y, kLineWay.x);
	float k = dot(kLineAt - o.xz, side) / dot(d.xz, side);
	if (k > 0.0 && k < t) {
		vec3 e = o + d * k;
		float s = dot(e.xz - kLineAt, kLineWay), w = thin * k;
		float pier = abs(fract(s / 7.0) - 0.5) * 7.0;
		if ((e.y > 0.42 && e.y < 0.85) || (e.y > -0.1 && e.y < 0.5 && pier < 0.45)) { t = k; c = e.y > 0.72 ? vec3(0.46, 0.25, 0.21) : vec3(0.060, 0.040, 0.066); }
		float every = 28.0, u = (fract(s / every) - 0.5) * every, wire = 7.6 - 0.9 * (1.0 - sq(u / (0.5 * every)));
		c = mix(c, vec3(0.045, 0.030, 0.055), max(smoothstep(0.05 + w, 0.02, abs(e.y - wire)), smoothstep(0.04 + w, 0.02, abs(e.y - wire - 1.5 + 0.4 * (1.0 - sq(u / (0.5 * every)))))) * 0.8);
	}
	for (int i = 0; i < 2; i++) { float t0 = t; train(t, c, o, d, happening[i]); }
	// posts, on this side of the line
	vec2 beside = kLineAt - side * 2.6;
	float where_ = dot(o.xz - beside, kLineWay) + dot(d.xz, kLineWay) * (dot(beside - o.xz, side) / dot(d.xz, side)), id = floor(where_ / 28.0 + 0.5);
	for (int i = -1; i < 2; i++) {
		vec2 at = beside + kLineWay * (id + float(i)) * 28.0, m = pastPost(o, d, at);
		if (m.y < 0.0 || m.y > t + 3.0) continue;
		float y = o.y + d.y * m.y, w = thin * m.y;
		c = mix(c, vec3(0.040, 0.026, 0.048), smoothstep(0.13 + w, 0.11 - w, m.x) * step(y, 9.4) * step(-0.2, y));
		vec2 arm = vec2(o.x + d.x * m.y - at.x, y);
		c = mix(c, vec3(0.040, 0.026, 0.048), step(-0.2, arm.x) * step(arm.x, 2.6) * smoothstep(0.09 + w, 0.05, abs(arm.y - 8.3)) * 0.9);
	}
	return c;
}

vec3 place()
{
	float t;
	vec3 c;
	if (way.y > -1e-4) c = seen(from, way, false, t);
	else {
		float k = -from.y / way.y, t1;
		c = seen(from, way, false, t1);
		if (t1 > k) {
			vec3 p = from + way * k, g = ground(q.y, facing.z, 11.0);
			vec2 lean = rippled(g) * 0.16;
			float calm = 1.0 / (1.0 + k * 0.010);
			vec2 small = (vec2(noise(vec3(p.x * 0.060, p.z * 0.030 - time() * 0.020, time() * 0.050)).g, noise(vec3(p.x * 0.050 + 0.4, p.z * 0.026 - time() * 0.030, time() * 0.045)).a) - 0.5) * (0.055 + 0.075 * calm);
			// the wake of the train on the water by its line
			vec3 r = normalize(reflect(way, normalize(vec3(small.x + lean.x, 1.0, small.y * 1.6 + lean.y))));
			r.y = max(r.y, 0.003);
			float t2, grazing = pow(1.0 - max(-way.y, 0.0), 5.0);
			c = seen(vec3(p.x, 0.0, p.z), r, true, t2) * mix(vec3(0.42, 0.52, 0.72), vec3(0.94, 0.95, 1.0), grazing) + vec3(0.004, 0.014, 0.034) * (1.0 - grazing);
			// the bottom shows through, near: sand in ripples, the light that plays on it
			float shallow = smoothstep(26.0, 7.0, k), play = noise(vec3(p.xz * 0.14 + small * 3.0, time() * 0.06)).b * noise(vec3(p.xz * 0.11 - small * 3.0, time() * 0.05 + 0.5)).b;
			c += (vec3(0.090, 0.080, 0.080) * (0.7 + 0.5 * noise(vec3(p.x * 0.06, p.z * 0.30, 0.2)).g) + vec3(0.22, 0.20, 0.19) * smoothstep(0.30, 0.46, play)) * shallow * 0.55;
			c += vec3(1.0, 0.62, 0.38) * smoothstep(0.66, 0.72, noise(vec3(p.x * 0.045, p.z * 0.020, time() * 0.07)).g + 0.02 * calm) * 0.13 * exp(-abs(p.x / max(p.z, 1.0) + 0.42) * 2.0);
			for (int i = 1; i < 8; i++) { // what lives in it shines where it is disturbed, and drifts apart
				vec4 a = happening[2 * i], b = happening[2 * i + 1];
				if (a.z <= 0.001) continue;
				vec2 u = p.xz - a.xy + small * 6.0;
				float l = length(u * vec2(1.0, 0.75)), wide = 1.2 + 4.6 * (1.0 - exp(-a.w * 0.9));
				if (l > wide * 2.4) continue;
				float veils = noise(vec3(u * 0.075 + a.x, 0.2 + a.w * 0.05)).g, sparks = step(0.955, hash(floor(p.xz * 7.0) + a.x)) * pow(0.5 + 0.5 * sin(time() * 5.0 + p.x * 31.0), 4.0);
				c += mix(b.rgb, vec3(0.20, 0.75, 1.0), 0.35) * a.z * exp(-a.w * 0.95) * smoothstep(0.0, 0.12, a.w) * exp(-sq(l / wide)) * (smoothstep(0.40, 0.66, veils) * 0.75 + 0.12 + 2.2 * sparks);
			}
			c = rings(c, g);
		}
	}
	return c * mix(vec3(0.44, 0.47, 0.55), vec3(0.54), smoothstep(0.05, 0.6, dot(c, vec3(0.33))));
}
#endif
