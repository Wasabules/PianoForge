// SPDX-License-Identifier: AGPL-3.0-or-later
// A deep forest, early: trunks one behind the other until the mist has them, the light that comes down between, a brook,
// ferns, mushrooms that shine; something that lives there passes far away, now and then (place.cpp).
float bed(vec2 p) { return 2.6 * (noise(vec3(p * 0.0065, 0.3)).r - 0.5) + 0.9 * (noise(vec3(p * 0.026, 0.7)).g - 0.5); }
float brook(vec2 p) { return p.x - 5.5 * sin(p.y * 0.050 + 0.6) - 3.0 * sin(p.y * 0.121) + 2.0; }
float land(vec2 p) { return bed(p) + 0.75 * smoothstep(1.4, 4.2, abs(brook(p))) + 0.045 * max(abs(brook(p)) - 6.0, 0.0); }

vec3 mistAt(vec3 d) { return mix(vec3(0.018, 0.062, 0.050), vec3(0.170, 0.250, 0.110), pow(clamp(dot(d, normalize(vec3(-0.42, 0.52, 0.80))), 0.0, 1.0), 5.0)); }

// The trunks: a wood in squares, gone through one after the other.
void trunks(inout float t, inout vec3 c, vec3 o, vec3 d, float until, vec3 mist)
{
	const float plot = 6.2;
	vec3 p = o + d * 3.0;
	float at = 3.0;
	for (int i = 0; i < 24 && at < min(t, until); i++) {
		vec2 id = floor(p.xz / plot), h = hash2(id), g = hash2(id + 41.0), foot = (id + 0.2 + 0.6 * h) * plot;
		if (g.x > 0.24 && abs(brook(foot)) > 3.4 && foot.y > 7.0) {
			vec2 k = passes(o, d, foot);
			float y = o.y + d.y * k.y, low = land(foot), r = (0.26 + 0.55 * g.y * g.y) * (1.0 + 1.5 * exp(-max(y - low, 0.0) * 1.5)) * (1.0 - 0.012 * min(y, 30.0)), w = thin * k.y;
			float x = k.x - 0.10 * sin(y * 0.22 + h.x * 9.0) - (h.y - 0.5) * 0.05 * y;
			float bark = noise(vec3(x / r * 0.30 + h.x, y * 0.045, h.y)).g;
			if (k.y > 0.5 && k.y < t && y > low - 0.5 && abs(x) < r * (0.90 + 0.22 * bark) + w) {
				float s = x / r, lit = clamp(-s * 0.75 + 0.35, 0.0, 1.0);
				vec3 k2 = vec3(0.050, 0.036, 0.024) * (0.35 + 1.4 * bark) * (0.30 + 1.0 * lit);
				float moss = smoothstep(0.50, 0.62, noise(vec3(s * 0.35 + h.y, y * 0.05, 0.4)).g + 0.22 * exp(-max(y - low, 0.0) * 0.35) + 0.08 * s);
				k2 = mix(k2, vec3(0.045, 0.115, 0.022) * (0.4 + 1.1 * lit) * (0.6 + bark), moss * 0.85);
				k2 += vec3(0.34, 0.42, 0.16) * pow(clamp(-s, 0.0, 1.0), 5.0) * 0.35;
				vec2 m = vec2(fract((y - low) * 1.1 + h.x) - 0.5, s - 0.55 * (h.y - 0.5)); // mushrooms on it, that shine
				float cap = step(0.60, hash(vec2(floor((y - low) * 1.1 + h.x), id.x + id.y * 7.0))) * smoothstep(3.6, 1.0, y - low);
				vec3 shine = (g.x < 0.6 ? vec3(0.12, 0.75, 0.85) : vec3(0.35, 0.90, 0.30)) * (0.55 + 0.45 * sin(time() * 0.8 + h.x * 20.0) + 1.6 * energy());
				k2 += shine * cap * (0.9 * smoothstep(0.24, 0.16, length(vec2(m.y * 1.0, (m.x - 0.1) * 1.7 * (m.x > 0.1 ? 1.0 : 2.6)))) + 0.20 * exp(-dot(m, m) * 9.0) * smoothstep(0.5, 0.30, abs(m.x)));
				c = mix(c, mix(k2, mist, 1.0 - exp(-k.y * 0.022)), 1.0 - smoothstep(r * (0.90 + 0.22 * bark) - w, r * (0.90 + 0.22 * bark) + w, abs(x)));
				t = k.y;
				return;
			}
		}
		vec2 to = ((id + step(vec2(0.0), d.xz)) * plot - p.xz) / d.xz;
		float go = min(to.x, to.y) + 0.02;
		p += d * go;
		at += go;
	}
}

vec3 seen(vec3 o, vec3 d, bool mirrored, out float t)
{
	vec3 mist = mistAt(d), c = mist;
	// the leaves above, holes of light in them
	float up = max(d.y, 0.0) / max(d.z, 0.1);
	vec4 a = noise(vec3(d.xy / max(d.z, 0.1) * 0.85 + vec2(0.004 * sin(time() * 0.5), 0.0), 0.3)), b = noise(vec3(d.xy / max(d.z, 0.1) * 2.6, 0.6 + 0.004 * time()));
	float leaves = smoothstep(0.42, 0.56, a.g * 0.6 + b.b * 0.45 + 0.16 * smoothstep(0.15, 0.7, up)) * smoothstep(0.10, 0.45, up);
	c = mix(c, vec3(0.012, 0.038, 0.018) + mist * 0.22 + vec3(0.10, 0.17, 0.02) * smoothstep(0.50, 0.30, b.b), leaves * 0.93);
	t = 1e9;
	if (!mirrored && d.y < 0.05) {
		float k = 2.0, past = k;
		for (int i = 0; i < 30; i++) {
			vec3 p = o + d * k;
			if (p.y < land(p.xz)) {
				for (int j = 0; j < 4; j++) { float m = 0.5 * (past + k); vec3 e = o + d * m; if (e.y < land(e.xz)) k = m; else past = m; }
				t = k;
				break;
			}
			past = k;
			k *= 1.16;
			if (k > 170.0) break;
		}
		if (t < 1e8) {
			vec3 p = o + d * t;
			vec4 g = noise(vec3(p.xz * 0.075, 0.2)), f = noise(vec3(p.xz * 0.34, 0.5));
			vec3 moss = mix(vec3(0.020, 0.060, 0.016), vec3(0.085, 0.150, 0.026), f.g), earth = vec3(0.045, 0.030, 0.018) * (0.6 + f.a);
			c = mix(earth, moss, smoothstep(0.40, 0.55, g.g)) * (0.55 + 0.6 * f.b);
			float sun = smoothstep(0.56, 0.64, noise(vec3((p.xz + vec2(0.45, 0.0) * p.y) * 0.023, 0.1 + time() * 0.002)).g); // where the light comes through
			c += c * vec3(5.5, 5.0, 2.2) * sun;
			c = mix(c, mist, 1.0 - exp(-t * 0.022));
		}
	}
	trunks(t, c, o, d, mirrored ? 60.0 : 130.0, mist);
	return c;
}

vec3 place()
{
	vec3 d = way, c;
	float t;
	c = seen(from, d, false, t);
	vec3 p = from + d * t;
	float w = brook(p.xz), level_ = 0.0;
	if (t < 1e8 && d.y < 0.0 && abs(w) < 4.0) { // the brook: what is over it, broken by its run
		float y = bed(p.xz) + 0.22;
		vec3 e = from + d * ((y - from.y) / d.y);
		if (land(e.xz) < y && abs(brook(e.xz)) < 3.6) {
			vec4 a = noise(vec3(e.xz * vec2(0.16, 0.085) - vec2(0.0, -time() * 0.055), time() * 0.03)), b = noise(vec3(e.xz * vec2(0.42, 0.22) + vec2(0.0, time() * 0.10), time() * 0.05));
			vec3 g = ground(q.y, facing.z, 9.0);
			vec2 lean = (vec2(a.r - 0.5, a.a - 0.5) * 0.5 + vec2(b.r - 0.5, b.a - 0.5) * 0.35) + rippled(g) * 0.35;
			float k2;
			vec3 r = normalize(reflect(d, normalize(vec3(lean.x * 0.35, 1.0, lean.y * 0.5))));
			r.y = max(r.y, 0.02);
			c = seen(e, r, true, k2) * (0.40 + 0.60 * pow(1.0 - max(-d.y, 0.0), 4.0)) + vec3(0.004, 0.016, 0.012);
			c += vec3(0.50, 0.62, 0.50) * smoothstep(0.64, 0.74, b.g + 0.10 * a.b) * 0.40 * exp(-t * 0.02) + airAt(airLit, g.xy).rgb * 0.10 * g.z;
			c = mix(c, mistAt(d), 1.0 - exp(-t * 0.020));
		}
	}
	// a stag, or its like, far between the trunks
	vec4 a = happening[0];
	if (a.w > 0.001) {
		float k = (a.z - from.z) / d.z;
		vec2 u = ((from + d * k).xy - vec2(a.x, land(vec2(a.x, a.z)))) * vec2(happening[1].x, 1.0);
		if (k > 0.0 && k < t + 6.0 && abs(u.x) < 2.2 && u.y > 0.0 && u.y < 3.2) {
			float walk = happening[1].y, body = length((u - vec2(0.0, 1.25)) * vec2(0.95, 1.9)) - 0.75, neck = max(abs(u.x - 0.62 - 0.42 * (u.y - 1.3)) - 0.17 + 0.05 * u.y, max(1.2 - u.y, u.y - 2.15)), head = length((u - vec2(1.10, 2.12)) * vec2(0.85, 1.7)) - 0.27, legs = 1.0;
			for (int i = 0; i < 4; i++) { float f = float(i), x = (i < 2 ? -0.52 : 0.48) + 0.24 * sin(walk + f * 1.57) * (1.2 - u.y) ; legs = min(legs, max(abs(u.x - x) - 0.055 - 0.05 * max(u.y - 0.7, 0.0), u.y - 1.3)); }
			float horn = 1.0;
			for (int i = 0; i < 3; i++) { float f = float(i); horn = min(horn, abs(length(u - vec2(0.72 - 0.05 * f, 2.75 + 0.14 * f)) - 0.42 + 0.10 * f) + 0.5 * max(2.30 - u.y, 0.0) + 0.6 * max(u.x - 1.05, 0.0) - 0.022); }
			float in_ = 1.0 - smoothstep(-0.02, 0.02 + thin * k, min(min(body, neck), min(min(head, legs), horn)));
			c = mix(c, mix(vec3(0.020, 0.022, 0.012), mistAt(d), 0.45) * 0.75, in_ * a.w);
		}
	}
	// shafts of light, broken by the leaves above
	float beams = 0.0, grain = fract(52.9829 * fract(dot(gl_FragCoord.xy, vec2(0.06711, 0.00584)))), far = min(t, 70.0);
	for (int i = 0; i < 6; i++) {
		float k = far * (float(i) + grain) / 6.0;
		vec3 e = from + d * k;
		vec2 u = vec2(e.x + 0.62 * e.y, e.z - 0.35 * e.y);
		beams += smoothstep(0.52, 0.70, noise(vec3(u * 0.021, 0.2 + time() * 0.0025)).g) * exp(-k * 0.012);
	}
	c += vec3(0.42, 0.52, 0.22) * beams * far / 70.0 * 0.075 * (1.0 + 1.6 * energy());
	// ferns at one's feet
	float x = way.x / way.z + standing.x * 0.03;
	for (int i = 0; i < 9; i++) {
		vec2 h = hash2(vec2(float(i), 4.0));
		vec2 u = vec2(x + 1.15 - 0.29 * float(i) - 0.12 * h.x, q.y + 0.055 - 0.05 * h.y);
		float side = u.x < 0.0 ? -1.0 : 1.0, s = abs(u.x), bow = 0.52 * s - (1.35 + 0.5 * h.x) * s * s + 0.010 * sin(time() * 1.1 + h.x * 9.0 + s * 9.0), along = s / 0.30, leaf = 0.055 * (1.0 - along) * step(0.12, along) * (0.35 + 0.65 * step(0.32, fract(s * 62.0 - abs(u.y - bow) * 26.0)));
		if (along < 1.0 && abs(u.y - bow) < leaf + 0.002) c = mix(vec3(0.006, 0.020, 0.007), vec3(0.040, 0.090, 0.018), step(0.0, u.y - bow) * (0.4 + 0.6 * h.y));
	}
	return c * 0.80;
}
