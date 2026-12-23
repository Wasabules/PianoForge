// SPDX-License-Identifier: AGPL-3.0-or-later
// The open sea at night in a storm: a swell that lifts and breaks, clouds that the lightning lights from inside, a ship that
// holds on, a lighthouse. Each hard strike is a stroke of lightning, there (place.cpp), and the water shows it.
float swell(vec2 p, bool fine)
{
	float t = time();
	float a = noise(vec3(p.x * 0.0040, p.y * 0.0062 + t * 0.0165, t * 0.006)).r, b = noise(vec3(p.x * 0.0105 + 0.3, p.y * 0.0165 + t * 0.028, t * 0.012 + 0.4)).r;
	float h = 9.5 * (a - 0.5) + 3.8 * (1.0 - 2.0 * abs(b - 0.5) * 1.6);
	if (fine) h += 1.1 * (noise(vec3(p * vec2(0.040, 0.058) + vec2(0.0, t * 0.045), t * 0.030)).r - 0.5) * 2.0 + 0.35 * noise(vec3(p * vec2(0.12, 0.16) + vec2(t * 0.02, t * 0.10), t * 0.05)).g;
	return h;
}
#ifdef FAR
vec4 beyond(vec3 d) // not colours: how thick the clouds are there, how they are shaped, how the little light of the sky falls on them
{
	vec2 p = d.xy / max(d.z, 0.05);
	float up = max(p.y, 0.0) + 0.05, t = 900.0 / up; // a ceiling, that goes back to the horizon
	vec2 u = vec2(p.x, 1.0) * t;
	vec3 s = vec3(u.x * 0.00021 + time() * 0.0016, u.y * 0.00021, time() * 0.0012);
	vec4 a = noise(s), b = noise(s * 2.7 + (a.rga - 0.5) * 0.45), c = noise(s * 7.0 + (b.rga - 0.5) * 0.35), e = noise(s * 2.7 + (a.rga - 0.5) * 0.45 + vec3(0.0, 0.05, 0.03));
	float round_ = 0.45 * a.g + 0.36 * b.b + 0.20 * c.b;
	return vec4(round_, clamp(0.40 + 4.6 * (b.b - e.b) + 1.2 * (c.b - 0.42), 0.0, 1.0), c.g, smoothstep(0.0, 0.10, p.y));
}
#elif !defined(GROUND)
// A stroke, from the clouds to the sea: a line that is broken again and again, its branches.
vec3 stroke(vec2 p, vec4 a, vec4 b)
{
	float age = b.w, beats = exp(-age * 5.5) + 0.75 * exp(-sq((age - 0.16) / 0.035)) + 0.45 * exp(-sq((age - 0.31) / 0.04));
	if (beats < 0.004) return vec3(0.0);
	float y = (p.y - facing.z) / max(a.y - facing.z, 0.05), light = 0.0;
	if (y < 0.0 || y > 1.0) return vec3(0.0);
	for (int j = 0; j < 3; j++) {
		float f = float(j), from_ = j == 0 ? 1.0 : 0.45 + 0.4 * fract(a.z * (3.0 + f)), to = j == 0 ? 0.0 : from_ - 0.30, side = j == 1 ? 1.0 : -1.0;
		if (y > from_ || y < to) continue;
		float x = a.x + 0.13 * (noise(vec3(p.y * 0.55, a.z, 0.2)).r - 0.5) + 0.075 * (noise(vec3(p.y * 1.7, a.z + 0.3, 0.6)).r - 0.5) + 0.030 * (abs(fract(p.y * 17.0 + a.z * 9.0) - 0.5) - 0.25) + (j == 0 ? 0.0 : side * (from_ - y) * 0.42 * (1.0 + 0.4 * sin(y * 60.0)));
		float s = abs(p.x - x);
		light += (j == 0 ? 1.0 : 0.45) * (0.0016 / (s + 0.0009) + 0.20 * exp(-s * 26.0));
	}
	light *= smoothstep(1.0, 0.72, y);
	return (b.rgb * 0.55 + vec3(0.45, 0.50, 0.75)) * light * beats * a.w;
}
vec3 clouds(vec3 d)
{
	vec4 k = beyondAt(d);
	vec2 at = seenAt(d), p = d.xy / max(d.z, 0.05);
	float dense = smoothstep(0.36, 0.60, k.x);
	vec3 c = mix(vec3(0.074, 0.092, 0.126), vec3(0.0085, 0.0115, 0.020), dense) * (0.22 + 2.3 * k.y * k.y);
	c = mix(vec3(0.050, 0.064, 0.085), c, k.w);
	for (int i = 0; i < 8; i++) { // lit from inside, where it is thin more than where it is thick
		vec4 a = happening[2 * i], b = happening[2 * i + 1];
		if (a.w <= 0.001) continue;
		float age = b.w, beats = exp(-age * 4.5) + 0.8 * exp(-sq((age - 0.17) / 0.05)) + 0.5 * exp(-sq((age - 0.32) / 0.06)) + 0.10 * exp(-age * 1.2), r = length((at - a.xy) * vec2(0.8, 1.25));
		c += mix(vec3(0.60, 0.66, 0.95), b.rgb, 0.38) * a.w * beats * (exp(-r * 5.0) * (1.35 - dense) * (0.20 + 1.1 * k.y * k.y) * 0.62 + 0.030 * exp(-r * 1.6) * (0.2 + k.y));
	}
	c = 0.62 * (1.0 - exp(-c / 0.62)); // (several at once do not make a white wall)
	float idle = noise(vec3(floor(time() * 7.0) * 0.137, 0.3, 0.7)).b, where_ = noise(vec3(floor(time() * 0.7) * 0.31, 0.6, 0.2)).r * 3.0 - 1.5; // far away it never stops
	c += vec3(0.32, 0.36, 0.62) * smoothstep(0.62, 0.85, idle) * exp(-length((at - vec2(where_, 0.42)) * vec2(1.0, 2.0)) * 5.0) * (0.3 + k.y) * 0.55;
	return c;
}
vec3 place()
{
	vec3 d = way, sky = clouds(d), c = sky;
	float t = 5.0, past = t, met = -1.0;
	for (int i = 0; i < 8; i++) if (happening[2 * i].w > 0.001) c += stroke(q, happening[2 * i], happening[2 * i + 1]);
	vec3 flash_ = flash.rgb;
	// the lighthouse on its rock
	const vec3 kLight = vec3(-118.0, 0.0, 300.0);
	vec2 k = passes(from, d, kLight.xz);
	{
		float y = from.y + d.y * k.y, w = 3.4 - 0.050 * y, turn_ = time() * 0.85, face = cos(turn_), side = sin(turn_), stone = 15.0 * exp(-sq(k.x / 24.0)) + 7.0 * exp(-sq((k.x - 26.0) / 11.0)) + 5.0 * (noise(vec3(k.x * 0.018, y * 0.02, 0.4)).g - 0.5);
		vec3 lit = vec3(0.012, 0.014, 0.020) + flash_ * 0.05;
		if (y < stone) c = lit * (0.6 + noise(vec3(k.x * 0.05, y * 0.05, 0.2)).g);
		else if (abs(k.x) < w && y < 44.0) c = (lit * 2.6 + vec3(0.020, 0.016, 0.014)) * (abs(fract(y * 0.075) - 0.5) < 0.25 ? 1.0 : 0.45) * (0.5 + 0.5 * k.x / w + 0.4);
		else if (abs(k.x) < 2.4 && y >= 44.0 && y < 48.5) c = vec3(1.0, 0.78, 0.42) * 1.3;
		else if (abs(k.x) < 2.8 - 0.9 * (y - 48.5) && y >= 48.5 && y < 51.5) c = lit;
		vec2 l = vec2(k.x, y - 46.0);
		c += vec3(1.0, 0.82, 0.55) * (0.9 * exp(-length(l) * 0.30) * (0.4 + 3.0 * pow(max(face, 0.0), 30.0)) + 0.42 * step(0.0, l.x * side) * exp(-abs(l.y + 0.02 * abs(l.x)) / (1.0 + 0.085 * abs(l.x))) * exp(-abs(l.x) * 0.0042) * pow(abs(side), 0.6));
	}
	if (d.y < 0.03)
		for (int i = 0; i < 46; i++) {
			vec3 p = from + d * t;
			float over_ = p.y - swell(p.xz, false);
			if (over_ < 0.0) {
				for (int j = 0; j < 4; j++) { float m = 0.5 * (past + t); vec3 e = from + d * m; if (e.y < swell(e.xz, false)) t = m; else past = m; }
				met = t;
				break;
			}
			past = t;
			t += max(over_ * 0.70, 0.6 + 0.030 * t);
			if (t > 1300.0) break;
		}
	// the ship: it goes up and down with the sea under it
	{
		vec4 a = happening[14];
		vec2 at = vec2(a.x, a.z);
		float y0 = swell(at, false) + 0.6, slope = (swell(at + vec2(7.0, 0.0), false) - swell(at - vec2(7.0, 0.0), false)) / 14.0;
		vec2 m = passes(from, d, at), p = turn(-atan(slope) * 0.8) * vec2(m.x * a.w, from.y + d.y * m.y - y0);
		if (m.y > 0.0 && (met < 0.0 || m.y < met + 4.0) && abs(p.x) < 14.0 && p.y > -2.0 && p.y < 17.0) {
			float hull = max(abs(p.x + 0.4 * p.y) - 10.5 - 0.9 * p.y, max(p.y - 2.3 - 0.018 * p.x * p.x, -p.y - 2.0)), cabin = max(abs(p.x + 3.6) - 3.0, abs(p.y - 4.4) - 2.3), bridge = max(abs(p.x + 3.0) - 1.9, abs(p.y - 7.6) - 1.1), mast = min(max(abs(p.x - 2.5) - 0.14, abs(p.y - 8.0) - 6.5), max(abs(p.x + 3.0) - 0.12, abs(p.y - 10.5) - 3.0)), rope = abs(p.y - 13.8 + 0.92 * abs(p.x - 2.5)) - 0.045;
			float solid = min(min(hull, cabin), min(bridge, mast));
			if (min(solid, p.y > 2.0 && abs(p.x) < 11.0 ? rope : 1.0) < 0.02 + thin * m.y * 0.5) {
				c = vec3(0.016, 0.017, 0.022) + flash_ * 0.06 + (hull < 0.02 && p.y > 1.2 ? vec3(0.060, 0.016, 0.012) : vec3(0.0));
				if (cabin < 0.0 && abs(fract(p.x * 0.8) - 0.5) < 0.30 && abs(p.y - 4.7) < 0.55) c = vec3(1.0, 0.62, 0.24) * 0.9;
				if (bridge < 0.0 && abs(p.y - 7.8) < 0.5) c = vec3(1.0, 0.70, 0.32) * 1.1;
				met = met > 0.0 ? max(met, m.y + 0.1) : met;
				t = m.y;
				if (met > 0.0 && m.y < met) met = -1.0;
			}
			c += vec3(1.0, 0.72, 0.36) * 0.7 * exp(-length(p - vec2(2.5, 14.6)) * 1.1) + vec3(1.0, 0.10, 0.05) * 0.5 * exp(-length(p - vec2(-10.0, 3.4)) * 1.6) + vec3(1.0, 0.6, 0.25) * 0.06 * exp(-length(p - vec2(-3.0, 6.0)) * 0.20);
		}
	}
	if (met > 0.0) {
		vec3 p = from + d * met, g = ground(q.y, facing.z, 9.0);
		float e = 0.25 + 0.006 * met, h = swell(p.xz, true);
		vec2 lean = rippled(g);
		vec3 n = normalize(vec3(h - swell(p.xz + vec2(e, 0.0), true) + lean.x * 0.25, e, h - swell(p.xz + vec2(0.0, e), true) + lean.y * 0.25));
		vec3 r = reflect(d, n);
		r.y = abs(r.y) + 0.02;
		r.z = max(r.z, 0.15);
		float f = 0.03 + 0.97 * pow(1.0 - max(dot(-d, n), 0.0), 5.0), crest = smoothstep(1.0, 5.5, h), foam = noise(vec3(p.xz * vec2(0.055, 0.085) + vec2(0.0, time() * 0.045), time() * 0.03)).g, lace = noise(vec3(p.xz * vec2(0.21, 0.30) + vec2(0.0, time() * 0.10), time() * 0.05)).a;
		c = vec3(0.0030, 0.0095, 0.0140) + vec3(0.004, 0.040, 0.044) * crest * (0.6 + 6.0 * dot(flash_, vec3(0.2))) + clouds(r) * f * 1.25;
		c += (vec3(0.115, 0.140, 0.155) + flash_ * 0.35) * (smoothstep(0.53, 0.66, foam * 0.62 + lace * 0.25 + 0.17 * crest) * (0.35 + 0.65 * crest) + 0.35 * smoothstep(0.62, 0.72, lace) * crest);
		c += flash_ * 0.10 * pow(max(n.y, 0.0), 2.0) * f * 3.0 + airAt(airLit, g.xy).rgb * 0.10 * g.z * (0.3 + abs(lean.y));
		vec2 l = p.xz - kLight.xz;
		c += vec3(1.0, 0.80, 0.52) * 0.05 * pow(max(cos(atan(l.x, -l.y) - time() * 0.85), 0.0), 60.0) * exp(-length(l) * 0.004) * 3.0;
		c = mix(c, clouds(vec3(d.x, 0.03, d.z)) * 1.1, 1.0 - exp(-met * 0.0021));
	}
	// rain in the distance, in sheets
	vec2 u = d.xy / max(d.z, 0.1);
	float sheets = smoothstep(0.42, 0.68, noise(vec3((u.x + 0.16 * u.y) * 0.42 + 0.03 * time(), 0.2, 0.01 * time())).g), drops = noise(vec3((u.x + 0.16 * u.y) * 7.0, u.y * 0.42 + time() * 0.62, 0.3)).a;
	c += (vec3(0.012, 0.015, 0.020) + flash_ * 0.012) * sheets * smoothstep(0.42, 0.75, drops) * smoothstep(-0.12, 0.10, u.y);
	return c * 1.05;
}
#endif
