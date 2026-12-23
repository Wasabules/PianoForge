// SPDX-License-Identifier: AGPL-3.0-or-later
// A hall, seen from its stage: a crowd that goes back into the dark, thousands of light sticks that sway together, tiers up
// to the roof, screens over them, lamps that sweep the smoke. What is played sets the lamps off (place.cpp).
const float kDeep = 74.0; // where the floor ends and the tiers begin

vec3 crowdTint(float h, vec2 where_) // the sticks take the colours of what is played, by whole sides of the hall
{
	vec3 a = mix(vec3(0.10, 0.75, 1.0), vec3(1.0, 0.16, 0.55), step(0.5, fract(floor(where_.x * 0.05 + 40.0) * 0.5 + floor(time() * 0.13) * 0.5)));
	a = mix(a, vec3(0.45, 1.0, 0.30), step(0.90, h));
	return mix(a, flash.rgb / max(max(flash.r, max(flash.g, flash.b)), 0.05), 0.65 * clamp(flash.a, 0.0, 1.0));
}
// What the screens show: rings from each strike, bars that leap, letters of light that go by.
vec3 shown(vec2 p, float which)
{
	float kind = mod(floor(time() / 11.0) + which, 3.0);
	vec3 c = vec3(0.010, 0.008, 0.030);
	if (kind < 0.5) {
		float r = length(p * vec2(1.7, 1.0)), a = atan(p.y, p.x * 1.7);
		c += (0.5 + 0.5 * cos(vec3(0.0, 2.1, 4.2) + r * 5.0 - time() * 2.0)) * cut(0.62, 0.5 + 0.5 * sin(r * 17.0 - time() * 6.0 + 1.5 * sin(a * 5.0 + time())), 0.08) * 0.75;
	} else if (kind < 1.5) {
		float id = floor(p.x * 16.0), h = noise(vec3(id * 0.137, time() * 0.32, which)).g, high = -0.8 + (0.4 + 1.9 * energy()) * smoothstep(0.30, 0.75, h) * 1.3;
		c += mix(vec3(0.10, 0.6, 1.0), vec3(1.0, 0.12, 0.5), clamp(p.y * 0.6 + 0.5, 0.0, 1.0)) * step(p.y, high) * step(0.18, fract(p.x * 16.0)) * step(0.25, fract(p.y * 9.0)) * 1.1;
	} else {
		vec2 u = vec2(p.x * 1.6 - time() * 0.25, p.y);
		float s = noise(vec3(u.x * 0.30, u.y * 0.30 + time() * 0.05, time() * 0.04)).r, w = noise(vec3(u * 0.55 + s, time() * 0.05)).g;
		c += (0.5 + 0.5 * cos(vec3(0.0, 1.6, 3.6) + w * 9.0 + time() * 0.7)) * cut(0.50, fract(w * 7.0), 0.06) * 0.8;
	}
	for (int i = 0; i < 3; i++) { // the strikes, wherever they were
		vec4 a = happening[2 * i], b = happening[2 * i + 1];
		float r = length((p - vec2(a.x, -0.2)) * vec2(1.7, 1.0)) - 2.2 * (1.0 - exp(-a.w * 1.6));
		c += b.rgb * a.z * exp(-sq(r / 0.07)) * exp(-a.w * 1.6) * 0.9;
	}
	return c * (0.72 + 0.28 * step(0.25, fract(p.x * 90.0)) * step(0.25, fract(p.y * 50.0)));
}

vec3 place()
{
	vec3 o = from, d = way, c = vec3(0.0050, 0.0040, 0.0120);
	float t = 1e9, beat = energy();
	// the tiers: a bowl about the floor, in three rings
	for (int i = 0; i < 3; i++) {
		float f = float(i), low = 3.5 + 9.5 * f, foot = kDeep + 13.0 * f, slope = 0.62 + 0.14 * f; // its foot, how far it is, how steep it goes up
		// an ellipse: the sides are nearer than the back
		vec2 e = d.xz * vec2(1.32, 1.0), g = (o.xz - vec2(0.0, 6.0)) * vec2(1.32, 1.0);
		// on a cone: |g + e t| = foot + (y - low) / slope
		float a = 1.0 / slope, k0 = foot + (o.y - low) * a, k1 = d.y * a, A = dot(e, e) - k1 * k1, B = dot(g, e) - k0 * k1, C = dot(g, g) - k0 * k0, D = B * B - A * C;
		if (D < 0.0) continue;
		float k = (-B + sqrt(D)) / A;
		float y = o.y + d.y * k - low;
		if (k < 0.0 || k > t || y < -2.2 || y > 7.4) continue;
		vec3 p = o + d * k;
		float round_ = atan(p.x * 1.32, p.z - 6.0), along = round_ * (foot + y * a);
		t = k;
		if (y < 0.0) { // its parapet: a band of light that runs around the hall
			float run = fract(round_ * 1.6 - time() * 0.22 + 0.33 * f);
			c = vec3(0.012, 0.010, 0.022) + mix(vec3(0.10, 0.45, 1.0), vec3(1.0, 0.10, 0.5), 0.5 + 0.5 * sin(round_ * 3.0 + time() * 0.6 + f)) * step(abs(y + 1.1), 0.55) * (0.10 + 0.9 * cut(0.62, run, 0.25)) * (0.35 + 0.9 * beat);
			continue;
		}
		float rows = y / 0.62, row = floor(rows), u = along / 0.62 + 0.5 * mod(row, 2.0), seat = floor(u);
		vec2 in_ = vec2(fract(u) - 0.5, fract(rows)), h = hash2(vec2(seat, row + 31.0 * f));
		float stairs = step(0.045, abs(fract(along / 21.0) - 0.5));
		c = vec3(0.011, 0.008, 0.020) * (0.7 + 0.6 * step(in_.y, 0.6)) + flash.rgb * 0.016;
		float sway = sin(time() * 3.1 + along * 0.05 + f) * 0.22, fade = min(1.0, 0.30 / (thin * k));
		vec2 s = in_ - vec2(sway * (in_.y - 0.1), 0.55);
		float stick = exp(-sq(s.x / max(0.10, thin * k * 1.1)) - sq(s.y / max(0.34, thin * k * 1.1))) * step(0.30, h.x) * stairs;
		c += crowdTint(h.y, vec2(along, row)) * stick * fade * (0.55 + 0.45 * h.y + 0.6 * beat) * 0.95;
		c += vec3(1.0, 0.97, 0.9) * step(0.985, h.x) * pow(0.5 + 0.5 * sin(time() * (1.0 + 2.0 * h.y) + h.y * 60.0), 24.0) * 3.0 * exp(-dot(s, s) * 9.0); // (someone takes a picture)
	}
	// the roof: beams of steel, lamps along them
	if (d.y > 0.02) {
		float k = (31.0 - o.y) / d.y;
		if (k < t && k > 0.0) {
			vec3 p = o + d * k;
			float grid = max(smoothstep(0.42 + thin * k * 0.2, 0.36, abs(fract(p.z / 9.0) - 0.5) * 9.0 * 0.5), smoothstep(0.42 + thin * k * 0.2, 0.36, abs(fract(p.x / 12.0) - 0.5) * 12.0 * 0.5));
			t = k;
			c = mix(vec3(0.0035, 0.003, 0.009), vec3(0.030, 0.026, 0.048) + flash.rgb * 0.012, grid) * smoothstep(110.0, 40.0, p.z);
		}
	}
	// the screens, one large over the far end, one on each side
	for (int i = 0; i < 3; i++) {
		vec3 at = i == 0 ? vec3(0.0, 21.0, 70.0) : vec3(i == 1 ? -33.0 : 33.0, 19.0, 55.0), n = normalize(vec3(i == 0 ? 0.0 : i == 1 ? 0.55 : -0.55, 0.0, -1.0));
		vec2 half_ = i == 0 ? vec2(15.0, 6.2) : vec2(8.5, 5.0);
		float k = dot(at - o, n) / dot(d, n);
		vec3 e = o + d * k - at;
		vec2 p = vec2(dot(e, vec3(-n.z, 0.0, n.x)), e.y) / half_;
		if (k > 0.0 && k < t && max(abs(p.x), abs(p.y)) < 1.03) {
			t = k;
			c = max(abs(p.x), abs(p.y)) > 1.0 ? vec3(0.02) : shown(p, float(i)) * (0.55 + 0.6 * beat);
		} else if (k > 0.0 && k < t) c += vec3(0.20, 0.10, 0.40) * 0.05 * exp(-length(max(abs(p) - 1.0, 0.0)) * 3.0);
	}
	// the floor's crowd, row after row: heads, shoulders, arms raised with their sticks
	if (d.y < 0.06) {
		vec3 glow = vec3(0.0);
		for (int i = 0; i < 22; i++) {
			float f = float(i), z = 7.5 + 1.30 * f + 0.045 * f * f, k = (z - o.z) / d.z, id, w = thin * k;
			if (k > t) break;
			vec3 p = o + d * k;
			if (p.y > 3.1) { if (d.y >= 0.0) break; continue; }
			float every = 0.80, x = p.x + 0.4 * mod(f, 2.0);
			id = floor(x / every);
			vec2 h = hash2(vec2(id, f + 3.0));
			float jump = (0.05 + 0.16 * beat) * abs(sin(time() * 3.1 + 0.4 * f * 0.2 + h.x)), tall = 1.52 + 0.24 * h.y + jump;
			vec2 m = vec2((fract(x / every) - 0.5) * every - 0.16 * (h.x - 0.5), p.y);
			float head = length((m - vec2(0.0, tall)) * vec2(1.0, 0.86)) - 0.125, body = max(abs(m.x) - 0.27 + 0.16 * smoothstep(tall - 0.34, tall - 0.16, m.y), m.y - tall + 0.18);
			float swing = 0.42 * sin(time() * 3.1 + p.x * 0.05 + 0.3 * h.x), up = step(0.35, h.y);
			vec2 hand = vec2(0.20 + 0.24 * swing, tall + 0.34 + 0.05 * h.x), stick = hand + vec2(0.30 * swing, 0.36), ha = m - vec2(0.20, tall - 0.24), hb = hand - vec2(0.20, tall - 0.24);
			float arm = length(ha - hb * clamp(dot(ha, hb) / dot(hb, hb), 0.0, 1.0)) - 0.045;
			ha = m - hand; hb = stick - hand;
			float light = length(ha - hb * clamp(dot(ha, hb) / dot(hb, hb), 0.0, 1.0)), dark = min(min(head, body), up > 0.5 ? arm : 1.0);
			vec3 tint = crowdTint(fract(h.x * 7.0), p.xz);
			glow += tint * up * (1.5 * smoothstep(0.035 + w, 0.020, light) * min(1.0, 0.05 / w) + 0.10 * exp(-light * 7.0)) * (0.7 + 0.7 * beat);
			if (dark < 0.0) {
				t = k;
				c = vec3(0.0060, 0.0045, 0.0120) + (tint * 0.050 + flash.rgb * 0.045) * smoothstep(-0.050, -0.005, dark) * smoothstep(tall - 0.30, tall + 0.05, p.y) + vec3(0.05, 0.03, 0.09) * f * 0.012;
				break;
			}
			if (p.y < 0.2) { t = k; c = vec3(0.004); break; }
		}
		if (t > 60.0 && d.y < 0.0) { // further, it is a sea of points
			float k = (1.9 - o.y) / d.y;
			if (k > 0.0 && k < t) {
				vec3 p = o + d * k;
				vec2 u = p.xz * vec2(1.1, 0.9), id = floor(u), h = hash2(id), s = fract(u) - 0.5 - vec2(0.25 * sin(time() * 3.1 + p.x * 0.05), 0.0);
				t = k;
				c = vec3(0.006, 0.005, 0.014) + crowdTint(h.y, p.xz) * step(0.35, h.x) * exp(-dot(s, s) * 10.0) * (0.55 + 0.7 * beat);
			}
		}
		c += glow;
	}
	// the lamps: rays in the smoke, from the roof, from behind us, and fans of thin ones
	float smoke = 0.55 + 0.9 * noise(vec3((o + d * 26.0) * 0.011 + vec3(time() * 0.012, 0.0, 0.0))).g;
	vec3 rays = vec3(0.0);
	for (int i = 0; i < 10; i++) {
		float f = float(i), side = i % 2 == 0 ? 1.0 : -1.0, s = time() * (0.35 + 0.05 * f) + f * 1.3;
		vec3 a = vec3(side * (4.0 + 5.5 * floor(f * 0.5)), 30.0, 26.0 + 5.0 * mod(f, 5.0)), b = normalize(vec3(-side * 0.35 + 0.65 * sin(s), -1.0, -0.25 + 0.55 * cos(s * 0.8)));
		vec3 tint = mix(0.5 + 0.5 * cos(vec3(0.0, 2.1, 4.2) + f * 0.9 + floor(time() * 0.25) * 1.7), flash.rgb / max(max(flash.r, max(flash.g, flash.b)), 0.05), 0.6 * clamp(flash.a, 0.0, 1.0));
		rays += tint * (ray(o, d, a, b, 44.0, 0.42, 0.055, t) * (0.22 + 0.50 * beat) + 0.6 * exp(-sq(passesRay(o, d, a, b, 0.1).x / 0.5)) * step(length(a - o), t + 2.0));
	}
	for (int i = 0; i < 8; i++) { // those that the strikes light, from the stage over the crowd
		vec4 a = happening[2 * i], b = happening[2 * i + 1];
		if (a.z <= 0.001) continue;
		for (int j = 0; j < 2; j++) {
			vec3 foot = vec3(a.x * 22.0, 0.5, 5.0), to = normalize(vec3(a.x * 0.5 + (float(j) - 0.5) * (0.5 + 0.6 * a.w), 0.62 + 0.25 * fract(a.y * 9.0), 1.0));
			rays += b.rgb * a.z * ray(o, d, foot, to, 70.0, 0.20, 0.018, t) * exp(-a.w * 1.9) * 0.85;
		}
	}
	float fans = clamp(beat * 1.6 - 0.35, 0.0, 1.0);
	if (fans > 0.0)
		for (int i = 0; i < 12; i++) {
			float f = float(i) - 5.5;
			vec3 b = normalize(vec3(f * 0.13, 0.20 + 0.16 * sin(time() * 0.9 + abs(f) * 0.35), 1.0));
			rays += vec3(0.10, 1.0, 0.55) * ray(o, d, vec3(0.0, 9.0, 2.0), b, 80.0, 0.055, 0.0, t) * fans * 0.7;
		}
	c += rays * smoke;
	return c * 0.62;
}
