// SPDX-License-Identifier: AGPL-3.0-or-later
// Where great fights are fought: a plain of rock between cliffs, under a sky that turns about what is being gathered there.
// Rocks leave the ground and hang; each strike lifts a pillar of force from the plain (place.cpp), that lights all around it.
const float kWide = 1400.0;
const vec2 kCorner = vec2(-700.0, 0.0);
vec4 landAt(vec2 p) { return textureLod(map, (p - kCorner) / kWide, 0.0); }
const vec3 kLamp = vec3(0.45, 0.42, -0.35);

#ifdef GROUND
float raised(vec2 p)
{
	float n = noise(vec3(p * 0.0011, 0.3)).g, a = noise(vec3(p * 0.0027, 0.6)).r, open = smoothstep(60.0, 190.0, abs(p.x + 30.0 * sin(p.y * 0.008)) - 0.10 * p.y) + smoothstep(620.0, 760.0, p.y);
	float mesa = smoothstep(0.42, 0.50, n * 0.7 + a * 0.3 + 0.10 * open) * open; // cliffs in steps
	float high = 26.0 + 95.0 * smoothstep(0.42, 0.72, n) + 0.06 * p.y, stepped = high * mesa;
	stepped = 13.0 * (floor(stepped / 13.0) + smoothstep(0.60, 1.0, fract(stepped / 13.0)));
	float cracks = abs(noise(vec3(p * 0.0105, 0.2)).r - 0.5);
	return stepped + 3.0 * (noise(vec3(p * 0.012, 0.8)).g - 0.5) - 2.4 * smoothstep(0.045, 0.0, cracks) * (1.0 - mesa) + 1.4 * noise(vec3(p * 0.035, 0.4)).b;
}
vec4 mapped(vec2 at)
{
	vec2 p = kCorner + at * kWide;
	float h = raised(p), e = 1.6, open = 1.0;
	vec3 n = normalize(vec3(h - raised(p + vec2(e, 0.0)), e, h - raised(p + vec2(0.0, e)))), sun = normalize(kLamp);
	for (int i = 0; i < 16; i++) {
		float s = 2.0 * pow(1.36, float(i));
		open = min(open, 0.5 + (h + sun.y / length(sun.xz) * s - raised(p + normalize(sun.xz) * s)) / (0.10 * s + 0.8));
	}
	return vec4(h, smoothstep(0.045, 0.0, abs(noise(vec3(p * 0.0105, 0.2)).r - 0.5)), clamp(dot(n, sun) * 1.15, 0.0, 1.0) * clamp(open, 0.0, 1.0) + 0.18 * max(dot(n, normalize(vec3(-0.8, 0.2, -0.5))), 0.0), n.y);
}
#endif

#ifdef FAR
vec4 beyond(vec3 d)
{
	float low = d.y / max(d.z, 0.05), x = d.x / max(d.z, 0.05);
	vec3 c = mix(vec3(0.34, 0.090, 0.180), vec3(0.050, 0.018, 0.100), smoothstep(0.0, 0.70, low));
	// a sky that turns about a point over the plain: its clouds are drawn out round it
	vec2 p = vec2(x, max(low, 0.0) - 0.42) * vec2(1.0, 1.9);
	float r = length(p), a = atan(p.y, p.x) + 1.7 / (r + 0.25) - time() * 0.020;
	vec3 u = vec3(cos(a) * 0.30, sin(a) * 0.30, r * 0.85);
	float n = noise(u * 1.1).g * 0.6 + noise(u * 2.7 + 0.3).a * 0.4, edge = noise(u * 1.1 + vec3(0.0, 0.05, 0.05)).g * 0.6 + noise(u * 2.7 + vec3(0.3, 0.38, 0.35)).a * 0.4;
	vec3 k = mix(vec3(0.060, 0.022, 0.110), vec3(0.120, 0.040, 0.150), cut(0.46, n, 0.012));
	k = mix(k, vec3(0.240, 0.070, 0.200), cut(0.57, n, 0.012));
	k = mix(k, vec3(0.62, 0.22, 0.30), cut(0.030, n - edge, 0.010) * smoothstep(1.6, 0.2, r));
	c = mix(c, k, smoothstep(0.02, 0.16, low) * 0.94);
	c += vec3(1.0, 0.55, 0.62) * (0.65 * exp(-r * 7.0) + 0.16 * exp(-r * 2.0));
	for (int i = 0; i < 2; i++) { // cliffs, far
		float f = float(i), t = x * (1.1 + 0.7 * f) + 0.37 * f, h = noise(vec3(t * 0.42, 0.3, 0.2 + 0.4 * f)).r, ridge = (0.145 - 0.050 * f) * smoothstep(0.42, 0.50, h) * (0.6 + 0.8 * noise(vec3(t * 0.21, 0.7, 0.5)).r) + 0.035 - 0.012 * f + 0.006 * noise(vec3(t * 3.0, 0.1, 0.2)).g;
		c = mix(c, mix(vec3(0.200, 0.060, 0.140), vec3(0.110, 0.036, 0.110), f) * (0.90 + 0.25 * step(0.5, noise(vec3(t * 2.6, low * 1.3, 0.3)).g)), 1.0 - smoothstep(-0.001, 0.001, low - ridge));
	}
	return vec4(c, 1.0);
}
#else
#ifndef GROUND
vec3 place()
{
	vec3 d = way, c;
	float t = 4.0, past = t, met = -1.0;
	if (d.y < 0.30)
		for (int i = 0; i < 80; i++) {
			vec3 p = from + d * t;
			float over_ = p.y - landAt(p.xz).x;
			if (over_ < 0.0) {
				for (int k = 0; k < 6; k++) { float m = 0.5 * (past + t); vec3 e = from + d * m; if (e.y < landAt(e.xz).x) t = m; else past = m; }
				met = t;
				break;
			}
			past = t;
			t += max(over_ * 0.38, 0.35 + 0.010 * t);
			if (t * d.z > 1350.0) break;
		}
	vec3 n = vec3(0.0, 1.0, 0.0), p = vec3(0.0);
	float lit = 0.0, crack = 0.0;
	bool solid = met > 0.0;
	if (solid) {
		vec4 l = landAt((from + d * met).xz);
		p = from + d * met;
		n.y = l.w;
		float rough = noise(vec3(p.xz * 0.016, p.y * 0.028)).g;
		lit = l.z + 0.5 * (rough - 0.5);
		crack = l.y * smoothstep(0.7, 0.9, l.w);
		t = met;
	} else { t = 1e9; c = beyondAt(d).rgb; }
	// rocks that hang over the plain, and rise the higher the more is played
	for (int i = 0; i < 16; i++) {
		vec3 h = vec3(hash2(vec2(float(i), 5.0)), hash(vec2(float(i), 19.0)));
		float z = 26.0 + 15.0 * float(i) * (0.8 + 0.4 * h.y), rises = fract(h.z + time() * (0.010 + 0.014 * h.x)), size = (0.9 + 3.4 * h.x * h.x) * (1.0 + z * 0.006) * smoothstep(0.0, 0.08, rises) * smoothstep(1.0, 0.9, rises), k;
		vec3 at = vec3((h.y * 2.0 - 1.0) * (8.0 + 0.80 * z), -2.0 + (0.10 + 0.75 * rises) * (14.0 + 0.62 * z) + 2.5 * energy() * sin(time() * 1.7 + h.x * 20.0), z), m;
		if (rockMet(from, d, at, size, h, time() * (0.12 + 0.3 * h.z) + h.x * 9.0, k, m) && k < t) {
			t = k; solid = true; n = m; p = from + d * k; crack = 0.0;
			lit = max(dot(m, normalize(kLamp)), 0.0) * 1.1 + 0.18 * max(dot(m, normalize(vec3(-0.8, 0.2, -0.5))), 0.0) + 0.25 * (noise(p * 0.05).g - 0.5);
		}
	}
	vec3 shone = vec3(0.0), before_ = vec3(0.0);
	for (int i = 0; i < 8; i++) { // the pillars, what they light
		vec4 a = happening[2 * i], b = happening[2 * i + 1];
		if (a.z <= 0.001) continue;
		float age = a.w, force = a.z, grows = 1.0 - exp(-age * 9.0), dies = exp(-age * 1.0) * smoothstep(4.0, 2.0, age), seed = fract(a.x * 3.7 + a.y);
		vec3 foot = vec3(a.x, landAt(a.xy).w > -1.0 ? landAt(a.xy).x : 0.0, a.y);
		if (solid) {
			vec3 to = foot + vec3(0.0, 7.0, 0.0) - p;
			float far = length(to), ring = length(p.xz - a.xy) - 62.0 * (1.0 - exp(-age * 1.5)) * (0.6 + 0.4 * force);
			shone += b.rgb * force * dies * (0.35 + 0.65 * max(dot(n, to / far), 0.0)) * 26.0 / (30.0 + far * far * 0.045);
			shone += b.rgb * force * exp(-sq(ring / (1.4 + 2.0 * age))) * exp(-age * 1.8) * 2.2 * step(0.6, n.y); // a wave of dust and light over the ground
			crack += 2.6 * force * dies * exp(-length(p.xz - a.xy) / 34.0) * crack;
		}
		vec2 k = passes(from, d, a.xy);
		if (k.y > 0.0 && k.y < t + 2.0) {
			float y = from.y + d.y * k.y - foot.y, high = (30.0 + 95.0 * force) * grows, u = y / high, s = k.x;
			if (y > -1.0 && u < 1.15) {
				float jag = noise(vec3(seed, y * 0.020 - floor(time() * 12.0) * 0.17, 0.3)).r - 0.5, saw = abs(fract(y * 0.11 - time() * 2.2 + step(0.0, s) * 0.4) - 0.5);
				float wide = (2.4 + 5.0 * force) * (0.75 + 0.9 * exp(-y * 0.10) + 0.55 * saw + 0.7 * jag) * dies * smoothstep(1.12, 0.75, u) + 0.02, w = abs(s) / wide, e = thin * k.y / wide + 0.02;
				before_ = mix(before_, b.rgb * 0.75, 1.0 - cut(1.0, w, e));
				before_ = mix(before_, b.rgb * 1.2 + 0.25, 1.0 - cut(0.66, w, e));
				before_ = mix(before_, b.rgb * 0.4 + 1.5, 1.0 - cut(0.34, w, e));
				before_ += b.rgb * 0.40 * dies * exp(-max(abs(s) - wide, 0.0) * 0.16) * smoothstep(1.15, 0.6, u) * force;
			}
		}
	}
	if (solid) {
		c = mix(vec3(0.030, 0.012, 0.058), vec3(0.066, 0.025, 0.085), cut(0.15, lit, 0.03));
		c = mix(c, vec3(0.150, 0.052, 0.105), cut(0.50, lit, 0.04));
		c = mix(c, vec3(0.46, 0.180, 0.170), cut(0.86, lit, 0.05));
		c += (vec3(1.0, 0.30, 0.42) * 0.55 + pulse.rgb * 0.5) * crack * (0.35 + 0.65 * energy());
		c += shone * (0.10 + 1.1 * c);
		c = mix(c, vec3(0.22, 0.062, 0.150), 1.0 - exp(-t * 0.0013));
	}
	c = c * (1.0 - 0.75 * clamp(dot(before_, vec3(0.33)), 0.0, 1.0)) + before_;
	// lines of speed: only as a blow lands, from what it is aimed at
	vec2 s = q - vec2(0.0, facing.z + 0.05);
	float a = atan(s.y, s.x), hit = clamp(pulse.w * 1.5 - 0.15, 0.0, 1.0), id = floor(a * 38.0), h = hash(vec2(id, floor(time() * 12.0)));
	c += vec3(1.0, 0.85, 0.92) * step(0.80, h) * step(0.42 + 0.4 * fract(h * 17.0), length(s)) * smoothstep(0.20 + 0.2 * fract(h * 5.0), 0.0, abs(fract(a * 38.0) - 0.5) / (length(s) + 0.2)) * hit * 0.38;
	return c * 0.70;
}
#endif
#endif
