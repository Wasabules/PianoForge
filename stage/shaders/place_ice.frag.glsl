// SPDX-License-Identifier: AGPL-3.0-or-later
// A frozen lake among mountains, at night: curtains of northern light that fold and unfold over it, and that the strikes
// light where they fall; pines heavy with snow, a cabin where somebody is up. The ice shows it all again, and cracks.
const float kWide = 12000.0; // the mountains, on a map that is drawn once
const vec2 kCorner = vec2(-6000.0, 300.0);
vec4 mountain(vec2 p) { return textureLod(map, (p - kCorner) / kWide, 0.0); } // how high, how lit by the moon, its snow, its woods

#ifdef GROUND
float raised(vec2 p)
{
	float r = length(p * vec2(0.9, 1.0)), shore = smoothstep(420.0, 1700.0, p.y + 0.32 * abs(p.x));
	float big = crestsAt(p + vec2(5200.0, 900.0), 0.000105), small = crestsAt(p + vec2(300.0, 4000.0), 0.00041);
	return shore * (mix(260.0, 1500.0, smoothstep(600.0, 4300.0, r)) * big * (0.86 + 0.28 * small) + 60.0 * small + 16.0) - 6.0;
}
vec4 mapped(vec2 at)
{
	vec2 p = kCorner + at * kWide;
	float h = raised(p), e = 14.0, shade = 1.0;
	vec3 n = normalize(vec3(h - raised(p + vec2(e, 0.0)), e, h - raised(p + vec2(0.0, e)))), moon = normalize(vec3(-0.70, 0.40, -0.45));
	for (int i = 1; i < 26; i++) { vec3 s = vec3(p.x, h, p.y) + moon * 5.0 * float(i * i); shade = min(shade, smoothstep(-24.0, 14.0, s.y - raised(s.xz))); }
	float snow = smoothstep(0.42, 0.66, n.y + 0.26 * (noise(vec3(p * 0.0016, 0.3)).g - 0.5)), woods = smoothstep(190.0, 70.0, h) * smoothstep(0.42, 0.55, noise(vec3(p * 0.0050, 0.7)).g);
	return vec4(h, max(dot(n, moon), 0.0) * shade + 0.12 * n.y, snow, woods);
}
#elif defined(FAR)
vec4 beyond(vec3 d)
{
	float up = max(d.y / max(d.z, 0.05), 0.0);
	vec3 c = mix(vec3(0.020, 0.054, 0.082), vec3(0.0022, 0.0048, 0.0170), smoothstep(0.0, 0.62, up)), haze = vec3(0.022, 0.056, 0.084);
	float t = 420.0, past = t, met = -1.0;
	for (int i = 0; i < 150 && t < 11000.0; i++) {
		vec3 p = from + d * t;
		float over_ = p.y - mountain(p.xz).x;
		if (over_ < 0.0) {
			for (int k = 0; k < 6; k++) { float m = 0.5 * (past + t); vec3 e = from + d * m; if (e.y < mountain(e.xz).x) t = m; else past = m; }
			met = t;
			break;
		}
		if (p.y > 1700.0) break;
		past = t;
		t += max(over_ * 0.42, 4.0 + 0.0050 * t);
	}
	if (met < 0.0) return vec4(c, 0.0);
	vec4 l = mountain((from + d * met).xz);
	c = mix(vec3(0.024, 0.030, 0.044), vec3(0.150, 0.205, 0.300), l.z) * (0.17 + 1.30 * l.y);
	c = mix(c, vec3(0.006, 0.013, 0.018), l.w * 0.8);
	return vec4(mix(c, haze, 1.0 - exp(-met * 0.00016)), 1.0);
}
#else
// The light in the sky: each curtain a sheet that stands on a folded line, far away; brighter where one looks along a fold.
vec3 curtains(vec3 d, int many, vec4 struck)
{
	vec2 u = d.xy / max(d.z, 0.05);
	vec3 c = vec3(0.0);
	if (u.y < 0.02) return c;
	for (int i = 0; i < many; i++) {
		float f = float(i), base = 1.0 + 0.55 * f, away = base;
		for (int k = 0; k < 3; k++) away = base + 1.25 * (noise(vec3(u.x * away * 0.13 + 0.37 * f, 0.2 + 0.21 * f, time() * 0.0032)).r - 0.5);
		float next = base + 1.25 * (noise(vec3((u.x + 0.03) * away * 0.13 + 0.37 * f, 0.2 + 0.21 * f, time() * 0.0032)).r - 0.5);
		float x = u.x * away, along = 1.0 + 14.0 * abs(next - away);
		float y = u.y * away - (0.24 + 0.07 * f + 0.26 * (noise(vec3(x * 0.15, 0.7, time() * 0.0040 + 0.3 * f)).a - 0.5));
		float rays = noise(vec3(x * 0.62, 0.1 + 0.3 * f, time() * 0.014)).g, fine = noise(vec3(x * 2.7 + y * 0.10, 0.3 * f, time() * 0.026)).a;
		float tall = 0.10 + 0.34 * rays + 0.12 * fine + 0.10 * struck.a;
		float k = smoothstep(-0.035 - 0.05 * fine, 0.030, y) * exp(-max(y, 0.0) / tall) * smoothstep(0.30, 0.66, rays) * (0.45 + 1.1 * fine) * along;
		vec3 tint = mix(vec3(0.06, 0.92, 0.42), vec3(0.32, 0.20, 0.95), smoothstep(0.04, 0.48, y));
		tint = mix(tint, vec3(0.90, 0.20, 0.52), 0.55 * smoothstep(0.035, -0.03, y));
		c += mix(tint, struck.rgb / max(struck.a, 1e-3), 0.55 * clamp(struck.a, 0.0, 1.0)) * k * (0.36 + 0.34 * energy() + 0.95 * struck.a) / (1.0 + 0.45 * f);
	}
	return c * 0.62 / (1.0 + 0.55 * dot(c, vec3(0.33)));
}
vec4 struckAt(float x) // what was struck lately, as the sky over it takes it
{
	vec4 s = vec4(0.0);
	for (int i = 0; i < 8; i++) {
		vec4 a = happening[2 * i], b = happening[2 * i + 1];
		if (a.z > 0.001) { float k = a.z * exp(-a.w * 1.15) * smoothstep(0.0, 0.10, a.w) * exp(-sq((x - a.x) / (0.070 + 0.11 * a.w))); s += vec4(b.rgb * k, k); }
	}
	return s;
}
float shoreAt(vec2 p) { return abs(p.x + 6.0 * sin(p.y * 0.031)) - 11.0 - 0.40 * p.y; }
float land(vec2 p) { float s = shoreAt(p); return -0.7 + 4.6 * smoothstep(-1.0, 30.0, s) + 0.9 * smoothstep(-2.0, 4.0, s) + 1.5 * (noise(vec3(p * 0.018, 0.4)).r - 0.5) * smoothstep(0.0, 9.0, s); }

vec3 skyOver(vec3 d, vec2 at, int many, vec4 struck)
{
	vec4 far = beyondAt(d);
	vec3 lights = curtains(d, many, struck);
	vec3 c = far.rgb;
	if (many > 2) c += (stars(d, 0.55, 0.030) + distantAt(at)) * (1.0 - far.a) * exp(-dot(lights, vec3(1.2)));
	return c + lights * (1.0 - far.a) + far.rgb * vec3(0.20, 1.0, 0.72) * far.a * (0.22 + 0.55 * energy());
}

void cabin(vec3 o, vec3 d, inout float t, inout vec3 c)
{
	const vec3 kAt = vec3(-31.0, 1.9, 52.0);
	vec3 oo = o - kAt, dd = d, n;
	oo.xz *= turn(-0.55);
	dd.xz *= turn(-0.55);
	vec2 w = boxWay(oo - vec3(0.0, 1.6, 0.0), dd, vec3(3.3, 1.9, 4.3), n);
	if (w.x < w.y && w.x > 0.0 && w.x < t) {
		vec3 p = oo + dd * w.x;
		float side = abs(n.x) > 0.5 ? p.z : p.x, logs = abs(fract(p.y * 1.7) - 0.5);
		t = w.x;
		c = vec3(0.030, 0.021, 0.017) * (0.5 + logs) * (abs(n.x) > 0.5 ? 1.0 : 1.5);
		vec2 u = vec2(abs(side) - 1.75, p.y - 1.75);
		c += vec3(1.0, 0.50, 0.16) * (abs(u.x) < 0.62 && abs(u.y) < 0.62 && min(abs(u.x), abs(u.y)) > 0.05 ? 1.5 + 0.2 * sin(time() * 7.0) * sin(time() * 3.1) : 0.16 * exp(-dot(u, u) * 0.9));
	}
	float in_ = -1e9, out_ = 1e9; // its roof, and the snow on it
	for (int i = 0; i < 7; i++) {
		vec4 m = i == 0 ? vec4(0.66, 0.75, 0.0, 4.75) : i == 1 ? vec4(-0.66, 0.75, 0.0, 4.75) : i == 2 ? vec4(0.0, -1.0, 0.0, -3.1) : i < 5 ? vec4(i == 3 ? 1.0 : -1.0, 0.0, 0.0, 4.3) : vec4(0.0, 0.0, i == 5 ? 1.0 : -1.0, 5.1);
		float dn = dot(dd, m.xyz), k = (m.w - dot(oo, m.xyz)) / dn;
		if (dn < 0.0) { if (k > in_) { in_ = k; n = m.xyz; } } else out_ = min(out_, k);
	}
	if (in_ < out_ && in_ > 0.0 && in_ < t) {
		t = in_;
		c = n.y > 0.1 ? vec3(0.150, 0.205, 0.290) * (n.x < 0.0 ? 1.25 : 0.55) : vec3(0.026, 0.020, 0.020);
	}
}

vec3 lakeside(vec3 o, vec3 d, bool mirrored, vec4 struck, out float t)
{
	vec3 c = vec3(0.0), haze = vec3(0.016, 0.040, 0.060);
	t = 1e9;
	if (!mirrored && d.y < 0.05) {
		float k = 4.0, past = k;
		for (int i = 0; i < 30 && k < 420.0; i++) {
			vec3 p = o + d * k;
			if (p.y < land(p.xz)) {
				for (int j = 0; j < 4; j++) { float m = 0.5 * (past + k); vec3 e = o + d * m; if (e.y < land(e.xz)) k = m; else past = m; }
				t = k;
				break;
			}
			past = k;
			k *= 1.17;
		}
		if (t < 1e8) {
			vec3 p = o + d * t;
			float drift = noise(vec3(p.xz * 0.030, 0.3)).r, small = noise(vec3(p.xz * vec2(0.10, 0.17), 0.6)).g, slope = land(p.xz + vec2(-0.8, 0.0)) - land(p.xz);
			c = vec3(0.105, 0.150, 0.215) * (0.42 + 0.50 * drift + 0.30 * small - 0.9 * slope);
			c += vec3(1.0, 0.45, 0.13) * 0.30 * exp(-length(p.xz - vec2(-28.0, 47.0)) * 0.23);
			c += step(0.9965, hash(floor(p.xz * 14.0))) * pow(0.5 + 0.5 * sin(time() * 1.7 + p.x * 40.0), 6.0) * 0.5 * exp(-t * 0.05);
		}
	}
	if (t > 1e8) c = skyOver(d, mirrored ? vec2(9.0) : q, mirrored ? 2 : 4, struck);
	cabin(o, d, t, c);
	for (int i = 0; i < 18; i++) { // pines, their snow
		vec2 h = hash2(vec2(float(i), 3.0)), g = hash2(vec2(float(i), 8.0));
		float z = 19.0 + 6.5 * float(i) * (0.8 + 0.4 * h.x), side = i % 2 == 0 ? 1.0 : -1.0;
		vec2 at = vec2(side * (14.0 + 0.42 * z + 3.0 + 13.0 * h.y * h.y) - 6.0 * sin(z * 0.031), z), k = passes(o, d, at);
		float tall = 7.5 + 8.0 * g.x, wide = tall * (0.24 + 0.07 * g.y), foot = land(at) - 0.3, y = o.y + d.y * k.y - foot, w = thin * k.y;
		if (k.y < 0.5 || k.y > t || y < 0.0 || y > tall || abs(k.x) > wide * 1.1) continue;
		float u = y / tall, many = 5.0 + floor(3.0 * g.y), tier = fract(u * many + 0.12 * sin(k.x * 7.0 + h.x * 30.0)), half_ = wide * (1.0 - u) * (1.02 - 0.50 * tier) + 0.04 + 0.10 * (noise(vec3(k.x * 0.4, y * 0.35, h.x)).b - 0.4);
		float in_ = 1.0 - smoothstep(half_ - w, half_ + w, abs(k.x));
		if (u < 0.09) in_ = 1.0 - smoothstep(0.03 * tall - w, 0.03 * tall + w, abs(k.x));
		if (in_ < 0.02) continue;
		float s = k.x / max(half_, 0.05), white = smoothstep(0.62, 0.38, tier + 0.35 * abs(s) + 0.5 * (noise(vec3(k.x * 0.5, y * 0.4, h.y)).g - 0.5)) * step(0.09, u);
		vec3 k2 = mix(vec3(0.006, 0.014, 0.016), vec3(0.125, 0.175, 0.250) * (0.75 - 0.45 * s), white);
		k2 *= 1.0 + vec3(0.1, 0.8, 0.45) * energy();
		c = mix(c, mix(k2, haze, 1.0 - exp(-k.y * 0.0055)), in_);
		t = min(t, k.y);
	}
	return c;
}

vec3 place()
{
	vec3 d = way, c;
	float t, lake = d.y < 0.0 ? -from.y / d.y : 1e9;
	vec4 struck = struckAt(q.x);
	c = lakeside(from, d, false, struck, t);
	if (lake < t) {
		vec3 p = from + d * lake, g = ground(q.y, facing.z, 9.0);
		vec2 lean = rippled(g);
		vec4 a = noise(vec3(p.xz * 0.019, 0.2)), b = noise(vec3(p.xz * 0.075 + (a.ra - 0.5) * 0.3, 0.5)), f = noise(vec3(p.xz * 0.24, 0.8));
		vec3 r = normalize(vec3(d.x + 0.030 * (b.r - 0.5) + lean.x * 0.02, max(-d.y + 0.050 * (f.r - 0.5) + 0.02 * lean.y, 0.004), d.z));
		float k2, snow = smoothstep(0.50, 0.62, a.g + 0.20 * (b.g - 0.5)) * (0.55 + 0.45 * f.g);
		vec3 m = lakeside(p, r, true, struck, k2);
		float cracks = pow(1.0 - abs(2.0 * a.r - 1.0), 60.0) + 0.6 * pow(1.0 - abs(2.0 * b.a - 1.0), 40.0) + 0.35 * pow(1.0 - abs(2.0 * b.r - 1.0), 34.0) * exp(-lake * 0.02), fresnel = 0.28 + 0.72 * pow(1.0 - max(-d.y, 0.0), 5.0);
		c = vec3(0.004, 0.020, 0.034) * (0.6 + 0.9 * b.g) + m * fresnel * 0.92;
		c += vec3(0.060, 0.115, 0.150) * cracks * exp(-lake * 0.006);
		c = mix(c, vec3(0.085, 0.125, 0.180) + m * 0.15, snow * 0.72);
		for (int i = 0; i < 8; i++) { // the ice gives under a strike: a light runs along its cracks
			vec4 s = happening[2 * i], e = happening[2 * i + 1];
			if (s.z <= 0.001) continue;
			vec2 u = p.xz - vec2(e.w, s.y);
			float r2 = length(u * vec2(1.0, 0.8)), front = (5.0 + 17.0 * s.z) * (1.0 - exp(-s.w * 2.2));
			if (r2 > front * 1.3 + 3.0) continue;
			vec4 v = noise(vec3(u * 0.052 + s.x, 0.3)), v2 = noise(vec3(u * 0.13 + s.x, 0.6));
			float net = pow(1.0 - abs(2.0 * v.r - 1.0), 22.0) + 0.7 * pow(1.0 - abs(2.0 * v2.a - 1.0), 18.0);
			c += (e.rgb * 0.8 + 0.25) * s.z * exp(-s.w * 0.85) * (net * smoothstep(front, front * 0.55, r2) * 1.5 + 0.16 * exp(-r2 * 0.20) + 0.5 * exp(-sq((r2 - front) / 0.9)) * exp(-s.w * 2.0));
		}
		c += airAt(airLit, g.xy).rgb * 0.13 * g.z * (0.4 + abs(lean.y));
		c = mix(c, vec3(0.020, 0.050, 0.074), 1.0 - exp(-lake * 0.0022));
	} else if (t < 1e8)
		c = mix(c, vec3(0.016, 0.040, 0.060), 1.0 - exp(-t * 0.0030));
	// the smoke of the cabin
	vec2 k = passes(from, d, vec2(-31.0, 53.0));
	float y = from.y + d.y * k.y - 7.6, s = k.x - 0.10 * y - 0.5 * sin(y * 0.35 - time() * 0.4) * min(y * 0.15, 1.0);
	if (y > 0.0 && y < 30.0 && k.y > 0.0) c = mix(c, vec3(0.060, 0.085, 0.115), 0.42 * exp(-sq(s / (0.30 + 0.085 * y))) * exp(-y * 0.075) * (0.4 + 1.2 * noise(vec3(s * 0.12, y * 0.05 - time() * 0.045, 0.2)).g));
	return c * 0.95;
}
#endif
