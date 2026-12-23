// SPDX-License-Identifier: AGPL-3.0-or-later
// A land on fire: a lake of lava whose crust breaks and mends, black rock around it, rivers that come down from a volcano;
// it throws up what it has the harder one plays (place.cpp), and lights the smoke that it sits under.
const float kWide = 1500.0;
const vec2 kCorner = vec2(-750.0, 0.0);
const vec2 kPeak = vec2(150.0, 1010.0);
vec4 landAt(vec2 p) { return textureLod(map, (p - kCorner) / kWide, 0.0); } // how high, where lava runs, how lit by the lake, how flat

#ifdef GROUND
float raised(vec2 p)
{
	vec2 u = p - kPeak;
	float r = length(u) * (1.0 + 0.14 * (noise(vec3(normalize(u) * 0.30, 0.4)).r - 0.5)), cone = 345.0 * exp(-r / 210.0) * smoothstep(0.0, 1.0, r / 34.0 + 0.45), a = atan(u.y, u.x);
	float shore = smoothstep(0.0, 1.0, (abs(p.x + 24.0 * sin(p.y * 0.017)) - 30.0 - 62.0 * smoothstep(20.0, 150.0, p.y) * smoothstep(420.0, 220.0, p.y)) / 85.0) + smoothstep(260.0, 420.0, p.y);
	float rock = crestsAt(p + 300.0, 0.0011) * 70.0 + 12.0 * noise(vec3(p * 0.012, 0.3)).b + 3.5 * noise(vec3(p * 0.045, 0.7)).b;
	return -5.0 + clamp(shore, 0.0, 1.0) * (6.0 + rock * (0.35 + 0.65 * clamp(shore, 0.0, 1.0))) + cone * (1.0 - 0.10 * abs(noise(vec3(a * 1.1, r * 0.0016, 0.5)).r - 0.5) * 4.0) + 5.0 * smoothstep(0.52, 0.62, noise(vec3(p * 0.013, 0.9)).g) * (1.0 - clamp(shore, 0.0, 1.0));
}
vec4 mapped(vec2 at)
{
	vec2 p = kCorner + at * kWide, u = p - kPeak;
	float h = raised(p), e = 1.8, a = atan(u.y, u.x), r = length(u);
	vec3 n = normalize(vec3(h - raised(p + vec2(e, 0.0)), e, h - raised(p + vec2(0.0, e))));
	float run = abs(noise(vec3(a * 0.62 + 0.10 * noise(vec3(p * 0.004, 0.2)).r, r * 0.00055, 0.2)).r - 0.5), river = smoothstep(0.030, 0.008, run) * smoothstep(620.0, 90.0, r);
	river = max(river, smoothstep(0.020, 0.004, abs(noise(vec3(p * 0.0065, 0.6)).r - 0.5)) * smoothstep(16.0, 5.0, h) * 0.8);
	return vec4(h, river, clamp(dot(n, normalize(vec3(-p.x * 0.6, 20.0, -60.0))) * 1.1, 0.0, 1.0), n.y);
}
#endif

vec3 hot(float k) { return vec3(1.0, 0.28, 0.045) * smoothstep(0.0, 0.55, k) + vec3(0.9, 0.62, 0.16) * smoothstep(0.45, 1.0, k) + vec3(0.6, 0.5, 0.35) * smoothstep(0.9, 1.5, k); }

#ifdef FAR
vec4 beyond(vec3 d)
{
	float low = d.y / max(d.z, 0.05), x = d.x / max(d.z, 0.05);
	vec2 mouth = vec2(kPeak.x / kPeak.y, 0.33);
	vec3 c = mix(vec3(0.115, 0.024, 0.012), vec3(0.010, 0.005, 0.009), smoothstep(0.0, 0.50, low));
	// the smoke: it leaves the mouth, leans with the wind, spreads under itself
	vec2 p = vec2(x, low) - mouth;
	float lean = 0.42 * p.y + 0.5 * p.y * p.y, wide = 0.050 + 0.55 * max(p.y, 0.0), s = (p.x + lean) / wide;
	vec3 u = vec3(x * 0.80 + 0.5 * low, low * 0.80 - time() * 0.0065, time() * 0.0030);
	vec4 a = noise(u), b = noise(u * 2.6 + (a.rga - 0.5) * 0.4), e = noise(u * 2.6 + (a.rga - 0.5) * 0.4 + vec3(0.0, 0.035, 0.0)), g = noise(u * 6.5 + (b.rga - 0.5) * 0.4);
	float thick = 0.62 * a.g + 0.30 * b.b + 0.16 * g.b, plume = smoothstep(1.25, 0.2, abs(s) + 0.9 * (0.5 - thick)) * smoothstep(-0.02, 0.03, p.y), roof = smoothstep(0.24, 0.70, low + 0.35 * (thick - 0.5));
	float dense = max(plume, roof * smoothstep(0.32, 0.60, thick));
	float under = clamp((b.b - e.b) * 5.0 + 0.45, 0.0, 1.0), near_ = exp(-length(p * vec2(1.0, 0.75)) * 3.6);
	vec3 smoke = vec3(0.018, 0.011, 0.014) * (0.5 + 1.2 * thick) + vec3(1.0, 0.26, 0.055) * (0.040 + 0.75 * near_) * under * under * (0.35 + 0.9 * thick);
	c = mix(c, smoke, dense * 0.95);
	c += vec3(1.0, 0.30, 0.06) * 0.30 * exp(-length(p) * 7.0);
	return vec4(c, 1.0);
}
#elif !defined(GROUND)
vec3 lava(vec2 p, float t) // its crust, in plates that drift, and what shows between them
{
	vec2 u = p + vec2(0.0, -time() * 1.1);
	vec4 a = noise(vec3(u * 0.0085, time() * 0.006)), b = noise(vec3(u * 0.026 + (a.ra - 0.5) * 0.35, time() * 0.010)), g = noise(vec3(u * 0.085 + (b.ra - 0.5) * 0.3, 0.3));
	float seam = pow(1.0 - abs(2.0 * b.r - 1.0), 7.0) + 0.55 * pow(1.0 - abs(2.0 * a.a - 1.0), 12.0) + 0.35 * pow(1.0 - abs(2.0 * g.r - 1.0), 9.0) * smoothstep(120.0, 20.0, t), fresh = smoothstep(0.56, 0.74, a.g + 0.10 * energy());
	float k = seam * (0.75 + 0.6 * energy()) + fresh * (0.55 + 0.6 * b.g);
	return vec3(0.022, 0.011, 0.012) * (0.5 + g.g) + hot(k * 0.86) * (0.42 + 0.42 * k);
}
vec3 place()
{
	vec3 d = way, c = beyondAt(d).rgb;
	float t = 5.0, past = t, met = -1.0, lake = d.y < 0.0 ? -from.y / d.y : 1e9;
	if (d.y < 0.45)
		for (int i = 0; i < 74; i++) {
			vec3 p = from + d * t;
			float over_ = p.y - landAt(p.xz).x;
			if (over_ < 0.0) {
				for (int k = 0; k < 5; k++) { float m = 0.5 * (past + t); vec3 e = from + d * m; if (e.y < landAt(e.xz).x) t = m; else past = m; }
				met = t;
				break;
			}
			if (p.y < -4.0) break;
			past = t;
			t += max(over_ * 0.50, 0.5 + 0.010 * t);
			if (t * d.z > 1460.0) break;
		}
	float glow = 0.75 + 0.5 * energy();
	vec3 haze = vec3(0.080, 0.017, 0.010) * glow;
	if (lake < 1400.0 && (met < 0.0 || lake < met)) {
		vec3 p = from + d * lake, g = ground(q.y, facing.z, 9.0);
		vec2 lean = rippled(g);
		c = lava(p.xz + lean * 6.0, lake);
		c += (hot(1.0) * 0.7 + airAt(airLit, g.xy).rgb * 0.4) * cut(0.14, -lean.y, 0.08) * g.z;
		vec3 r = reflect(d, normalize(vec3(lean.x * 0.2, 1.0, lean.y * 0.2)));
		c += beyondAt(r).rgb * pow(1.0 - max(-d.y, 0.0), 6.0) * 0.5;
		c = mix(c, haze, 1.0 - exp(-lake * 0.0014));
	} else if (met > 0.0) {
		vec3 p = from + d * met;
		vec4 l = landAt(p.xz);
		float rough = noise(vec3(p.xz * 0.030, p.y * 0.04)).g, columns = noise(vec3(p.xz * 0.11, 0.2)).b;
		vec3 stone = mix(vec3(0.018, 0.013, 0.016), vec3(0.058, 0.040, 0.038), rough * 0.8 + 0.35 * columns) * (0.7 + 0.6 * l.w);
		float low = exp(-max(p.y, 0.0) / 26.0);
		c = stone * (0.35 + 0.5 * l.w) + stone * vec3(5.2, 1.15, 0.28) * l.z * (0.03 + 1.05 * low * low) * glow;
		float flow = noise(vec3(p.xz * 0.020, p.y * 0.020 + time() * 0.035)).g;
		c += hot(l.y * (0.45 + 1.1 * flow)) * smoothstep(0.05, 0.5, l.y) * 1.25;
		vec2 u = p.xz - kPeak;
		c += hot(0.9) * smoothstep(60.0, 30.0, length(u)) * (0.5 + 0.8 * energy()) * 0.8;
		c += stone * pulse.rgb * 0.6 * low;
		c = mix(c, haze, (1.0 - exp(-met * 0.0011)) * 0.86);
	}
	// what the strikes throw light on: the whole lake flares where they fall
	for (int i = 0; i < 6; i++) {
		vec4 a = happening[2 * i], b = happening[2 * i + 1];
		if (a.z <= 0.001) continue;
		vec2 k = passes(from, d, a.xy);
		float y = from.y + d.y * k.y, high = (7.0 + 24.0 * a.z) * sin(min(a.w * 1.7, 3.14159)), s = k.x;
		if (k.y > 0.0 && (met < 0.0 || k.y < met + 3.0) && y > -1.0 && y < high * 1.3) { // a jet of it, in ropes that fall apart
			float u = y / max(high, 0.1), n = noise(vec3(s * 0.050 + a.x, y * 0.026 - time() * 0.42, a.w * 0.1)).g, wide = (0.9 + 2.2 * a.z) * (0.45 + 1.1 * u) * smoothstep(1.25, 0.7, u);
			float body = smoothstep(1.0, 0.15, abs(s) / max(wide, 0.05) + (n - 0.42) * 2.6);
			c = mix(c, hot(0.55 + 0.9 * body - 0.5 * u) * 1.5, body);
		}
		if (k.y > 0.0) c += vec3(1.0, 0.30, 0.06) * 0.22 * a.z * exp(-a.w * 1.5) * exp(-abs(s) * 0.055 - abs(y) * 0.045);
	}
	return c * 0.80;
}
#endif
