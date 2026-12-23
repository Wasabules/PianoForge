// SPDX-License-Identifier: CC0-1.0
// A window at night, with rain on it. Behind it the lights of a city, out of focus; and a light for each of the last notes.
//
// `vec3 place()` is called for each point of the window behind the piano, and says what colour is seen there: light, so that 1 is
// a white and more than 1 a glow. It has `q`, where the point is (x: 0 in the middle; y: 0 at the foot, 1 at the top), `time()` in
// seconds, `played()` from 0 to 1, and `strike(0)` to `strike(7)`, the last notes. All of it is told in moods/README.md.

// A disc of light with a soft edge, as a lamp out of focus.
float disc(vec2 p, float r)
{
	return smoothstep(r, r * 0.86, length(p)) * (0.75 + 0.25 * smoothstep(r * 0.5, r * 0.9, length(p)));
}

// The city: rows of lamps, each row nearer, larger and lower than the one before. `p` as q.
vec3 city(vec2 p)
{
	vec3 c = mix(vec3(0.030, 0.026, 0.050), vec3(0.004, 0.006, 0.018), smoothstep(0.1, 0.9, p.y)); // the sky, lit from below
	for (int row = 0; row < 4; row++) {
		float size = 0.05 + 0.022 * float(row), y = 0.62 - 0.14 * float(row);
		vec2 u = vec2(p.x + 0.004 * float(row + 1) * time() + 7.3 * float(row), p.y - y) / (size * 2.6);
		float id = floor(u.x);
		for (int k = -1; k <= 1; k++) { // the lamp of this place in the row, and its neighbours, which may reach over it
			vec2 h = hash2(vec2(id + float(k), float(row)));
			vec2 at = vec2(fract(u.x) - float(k) - h.x, u.y - 1.3 * (h.y - 0.5));
			float beat = 0.7 + 0.3 * sin(time() * (0.3 + h.x) + 40.0 * h.y);
			vec3 lamp = h.y < 0.6 ? mix(vec3(1.0, 0.42, 0.10), vec3(1.0, 0.80, 0.52), h.x) : h.y < 0.82 ? vec3(0.95, 0.12, 0.10) : vec3(0.20, 0.75, 0.85); // street lamps, brakes, signs
			c += lamp * disc(at, 0.42) * beat * (0.07 + 0.10 * h.x);
		}
	}
	return c;
}

// The lights of the last notes: each opens where it was played, then goes out in three seconds.
vec3 notes(vec2 p)
{
	vec3 c = vec3(0.0);
	for (int i = 0; i < kStrikes; i++) {
		Strike s = strike(i);
		if (s.force <= 0.0 || s.age > 3.0) continue;
		vec2 at = p - vec2(s.x, 0.22 + 0.5 * s.lot);
		float size = (0.05 + 0.07 * s.force) * (1.0 - exp(-9.0 * s.age)) * (1.0 + 0.15 * s.age);
		c += s.colour * disc(at, size) * s.force * exp(-1.1 * s.age) * 1.5;
	}
	return c;
}

// The drops that run down the glass: which way each point of it bends the light, and how much of a drop is there.
vec3 runs(vec2 p, float many, float seed)
{
	vec2 u = vec2(p.x * many, p.y * many * 0.22);
	float column = floor(u.x), h = hash(vec2(column, seed));
	u.y += time() * (0.05 + 0.10 * h) + 9.0 * h;
	vec2 cell = vec2(column, floor(u.y));
	vec2 lot = hash2(cell + seed);
	vec2 in_ = vec2(fract(u.x) - 0.5, fract(u.y));
	float sway = 0.18 * sin(p.y * 30.0 + 20.0 * h) * (0.4 + h); // it does not go straight
	vec2 at = vec2(in_.x - sway - 0.4 * (lot.x - 0.5), (in_.y - 0.25 - 0.3 * lot.y) / 0.22);
	float drop = smoothstep(0.16, 0.05, length(at * vec2(1.0, 0.8))) * step(0.35, lot.x);
	float trail = smoothstep(0.07, 0.0, abs(at.x)) * smoothstep(0.0, 0.3, at.y) * smoothstep(3.0, 0.5, at.y) * step(0.35, lot.x);
	return vec3(at * drop, drop + 0.35 * trail);
}
// The small ones that stay where they fell, and dry.
vec3 beads(vec2 p, float many)
{
	vec2 u = turn(0.5) * p * many, cell = floor(u), lot = hash2(cell + many);
	float size = 0.10 + 0.22 * lot.y * lot.y, age = fract(time() * 0.05 + lot.x * 7.0);
	vec2 at = fract(u) - 0.5 - (0.96 - 2.0 * size) * (hash2(cell + 5.1) - 0.5); // anywhere in its cell, but whole
	float bead = smoothstep(size, size * 0.4, length(at)) * smoothstep(1.0, 0.7, age) * smoothstep(0.0, 0.03, age) * step(0.45, fract(lot.x * 31.0));
	return vec3(at * bead, bead);
}

vec3 place()
{
	vec2 p = q + vec2(0.02 * sin(0.11 * time()), 0.01 * sin(0.17 * time())) * framing.w; // (framing.w: how much its mood lets it wander)
	vec3 drop = runs(p, 11.0, 1.0) + runs(p * 1.3 + 3.1, 17.0, 5.0) + beads(p, 22.0) + beads(p, 41.0);
	vec2 bent = p - drop.xy * 0.9; // a drop is a lens: what is above is seen below
	vec3 c = city(bent) + notes(bent);
	c *= 1.0 + 0.5 * played();     // the city wakes up as it is played
	return c * (1.0 + 0.45 * drop.z) + vec3(0.02, 0.025, 0.035) * drop.z;
}
