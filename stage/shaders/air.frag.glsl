// SPDX-License-Identifier: AGPL-3.0-or-later
// The waves of all that was just struck, in the one air they share, once a frame, as a picture of the notes' plane. Each is
// a front that goes out from its key: what it reaches is pushed away, then comes back. They are not laid one over the
// other. A front goes through air that the others have already moved, so that it bends where it crosses one, and is carried
// on by one it catches up with. Head on, neither goes through: where both came at the same instant there is a wall, each
// stays on its own side of it, and they stand pressed against each other as two bubbles do. Crest upon crest rises, crest
// upon trough goes out.
in vec2 uv;
layout(std140) uniform WaveBlock { vec4 waves[96]; }; // three a wave: x, y, radius, strength; colour, how thick its front is; which it met, left and right
uniform vec4 part; // of the picture: where it begins, how large it is (the rest is out of their reach)
uniform vec4 air_; // how many; how much they bend each other; ripples behind the front (1) or not; for lines: crests that last (1), and that join (2)
layout(location = 0) out vec4 moved; // by how much, in keys; how pressed (below 0: stretched); how hard fronts run into each other
layout(location = 1) out vec4 lit;   // the fronts' colours, and their sum

// What is a wave's own at a point, `behind` its front: nothing where one that it met head on came first, unless that one is
// much the weaker, and gives way.
float own(int i, vec2 p, float behind)
{
	vec4 w = waves[3 * i];
	vec2 met = waves[3 * i + 2].xy;
	float left = 1.0, soft = 0.35 * waves[3 * i + 1].w;
	for (int k = 0; k < 2; k++) {
		if (met[k] < 0.0) continue;
		vec4 o = waves[3 * int(met[k])];
		left *= 1.0 - smoothstep(-soft, soft, o.z - distance(p, o.xy) - behind) * smoothstep(0.35, 0.75, o.w / max(w.w, 1e-4));
	}
	return left;
}

void main()
{
	vec2 at = part.xy + uv * part.zw, p = vec2(mix(area.x, area.y, at.x), mix(kAirLow, kAirHigh, at.y)), push = vec2(0.0), onto = vec2(0.0), toward = vec2(0.0);
	float before = 0.0, fresh = 0.0, late = 0.0, late2 = 0.0;
	int count = int(air_.x + 0.5);
	for (int i = 0; i < count; i++) {
		vec4 w = waves[3 * i];
		vec2 d = p - w.xy;
		float r = length(d), behind = w.z - r, s = behind / waves[3 * i + 1].w; // behind the front, in keys, in its thicknesses
		if (s < -1.0 || s > 14.0) continue;
		vec2 way = d / max(r, 0.4);
		push += way * (air_.w > 1.5 ? 1.0 : own(i, p, behind)) * sqrt(w.w) * smoothstep(-1.0, 0.5, s) * exp(-0.42 * max(s, 0.0));
		// What stands in the way of the others: the air it has just gone through, the more the farther in.
		float held = w.w * smoothstep(-0.3, 1.6, s) * exp(-0.22 * max(s, 0.0));
		before += held;
		onto += way * held;
		// And where two came at the same instant: what is behind them by as much. (Two of them: the mean and the spread.)
		float now = w.w * smoothstep(-0.5, 0.3, s) * exp(-0.48 * max(behind, 0.0));
		fresh += now;
		toward += way * now;
		late += now * behind;
		late2 += now * behind * behind;
	}
	float mean = late / max(fresh, 1e-4), spread = max(late2 / max(fresh, 1e-4) - mean * mean, 0.0);
	float wall = max(fresh - length(toward), 0.0) * exp(-spread * 3.5);
	vec2 q = p - push * air_.y;
	float pressed = 0.0, all = 0.0;
	vec2 ways = vec2(0.0);
	vec3 c = vec3(0.0);
	for (int i = 0; i < count; i++) {
		vec4 w = waves[3 * i], k = waves[3 * i + 1];
		vec2 d = q - w.xy;
		float r = length(d), s = (w.z - r) / k.w;
		if (s < -3.0 || s > 14.0) continue;
		vec2 way = d / max(r, 0.05);
		float against = max(0.5 * (before - dot(onto, way)), 0.0); // (its own part of it goes its own way: nothing of it stays)
		float held = 1.0 - 0.95 * against * against / (against * against + 0.08 * w.w * w.w + 1e-6), left = held * own(i, q, w.z - r);
		float front = left * w.w * (s < 0.0 ? exp(-7.0 * s * s) : exp(-1.1 * s * s) * 0.75 + 0.25 * exp(-0.9 * s));
		pressed += (air_.w > 1.5 ? held : left) * (air_.w > 0.5 ? pow(w.w, 0.35) : w.w) * (air_.z > 0.5 ? cos(2.4 * s) * exp(-0.30 * max(s, 0.0)) * smoothstep(-0.9, 0.0, s) : exp(-1.6 * s * s) - 0.42 * exp(-0.8 * sq(s - 1.9)));
		all += front;
		ways += way * front;
		c += k.rgb * front;
	}
	moved = vec4(push, pressed, sqrt(max(all * all - dot(ways, ways), 0.0)) + 3.0 * wall);
	lit = vec4(c, all);
}
