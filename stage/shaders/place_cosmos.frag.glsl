// SPDX-License-Identifier: AGPL-3.0-or-later
// Far from everything: clouds of gas lit from inside, a galaxy, a planet and its rings that one passes slowly, stones that
// tumble; the hard strikes are stars that burst (place.cpp), and light the gas about them.
#ifdef FAR
vec4 beyond(vec3 d)
{
	vec2 p = d.xy / max(d.z, 0.05);
	vec3 c = vec3(0.0022, 0.0020, 0.0065);
	// the gas, gone through from the front: dense where two folds of it meet
	float veil = 1.0;
	vec3 sum = vec3(0.0), warm = vec3(0.95, 0.26, 0.34), cold = vec3(0.12, 0.34, 0.95), deep = vec3(0.42, 0.12, 0.72);
	for (int i = 0; i < 26; i++) {
		float z = 0.10 + 0.045 * float(i);
		vec3 u = vec3(p * (0.42 + z) * 0.62 + vec2(time() * 0.00050, 0.0), z * 0.55 + time() * 0.0004);
		vec4 a = noise(u), b = noise(u * 2.3 + (a.rga - 0.5) * 0.55), e = noise(u * 5.6 + (b.rga - 0.5) * 0.35);
		float band = exp(-sq((p.y - 0.30 - 0.42 * p.x + 0.5 * (a.r - 0.5)) / 0.42));
		float dense = clamp((a.g * 0.50 + b.g * 0.36 + e.a * 0.20 - 0.50) * 3.6 * band, 0.0, 1.0), ridge = pow(1.0 - abs(2.0 * b.r - 1.0), 5.0);
		vec3 lit = mix(mix(deep, cold, smoothstep(0.38, 0.60, a.a)), warm, smoothstep(0.50, 0.66, b.a) * band) * (0.35 + 2.2 * ridge * band);
		sum += lit * dense * veil * 0.16;
		veil *= exp(-dense * 0.34);
	}
	c += sum * sum * 0.62 / (sum + 0.24) * 1.15;
	// a galaxy, seen from the side a little
	vec2 g = turn(0.55) * (p - vec2(-0.52, 0.42));
	g.y *= 2.6;
	float r = length(g), a = atan(g.y, g.x), arm = pow(0.5 + 0.5 * cos(2.0 * a - 9.0 * log(r + 0.02) + 0.02 * time()), 1.6), dust = noise(vec3(g * 4.5, 0.4)).g;
	c += (vec3(0.45, 0.58, 1.0) * arm * exp(-r * 11.0) * (0.4 + 1.5 * dust) * 0.75 + vec3(1.0, 0.78, 0.50) * exp(-r * 38.0) * 1.3) * (0.4 + 0.6 * veil);
	return vec4(c, 1.0 - veil);
}
#elif !defined(GROUND)
vec3 place()
{
	vec3 d = way;
	vec4 far = beyondAt(d);
	vec2 at = seenAt(d);
	vec3 c = far.rgb * (1.0 + 0.5 * energy()) + (stars(d, 0.62, 0.030) + 0.6 * stars(d.zyx * vec3(1.0, 1.0, -1.0) + vec3(0.0, 0.0, 2.0), 0.35, 0.017) + distantAt(at)) * (1.0 - 0.75 * far.a);
	// stars that burst: a flash, a shell of gas that opens, thinner and thinner, its threads
	for (int i = 0; i < 8; i++) {
		vec4 a = happening[2 * i], b = happening[2 * i + 1];
		if (a.w <= 0.001) continue;
		vec2 u = (q - a.xy) / a.z;
		float age = b.w, r = length(u), ang = atan(u.y, u.x), wide = 0.95 * (1.0 - exp(-age * 0.9)) + 0.04;
		if (r > 1.6) continue;
		vec4 n = noise(vec3(cos(ang) * 0.34 + a.x, sin(ang) * 0.34 + a.y, r * 0.35 - age * 0.05)), m = noise(vec3(u * 0.95, a.x + age * 0.03));
		float edge = wide * (0.78 + 0.50 * n.r), shell = exp(-sq((r - edge) / (0.035 + 0.11 * wide))) * (0.25 + 2.4 * pow(1.0 - abs(2.0 * m.r - 1.0), 5.0) + 0.8 * m.g), inside = smoothstep(edge, edge * 0.2, r) * smoothstep(0.42, 0.72, m.g);
		c += a.w * ((mix(b.rgb, vec3(1.0, 0.85, 0.75), 0.25) * shell * 0.55 + b.brg * inside * 0.30) * exp(-age * 0.62) * smoothstep(4.8, 3.2, age) + (b.rgb * 0.5 + 0.6) * (3.0 * exp(-r * 26.0) + 0.45 * exp(-r * 5.0) + 0.9 * exp(-abs(u.x) * 60.0 - abs(u.y) * 5.0) + 0.9 * exp(-abs(u.y) * 60.0 - abs(u.x) * 5.0)) * exp(-age * 3.2));
		c += far.rgb * b.rgb * a.w * exp(-r * 1.6) * exp(-age * 1.1) * 9.0; // the gas around takes its light
	}
	// the planet: bands that turn, the night on one side, air at its edge; its rings, and the shadow each throws on the other
	vec3 heart = vec3(80.0 + standing.x * -0.6, 42.0, 165.0), sun = normalize(vec3(-0.80, 0.42, -0.30)), axis = normalize(vec3(-0.36, 0.90, -0.27)), oo = from - heart;
	const float kSize = 36.0;
	vec2 k = ballWay(oo, d, kSize);
	float t = 1e9;
	if (k.x < k.y) {
		vec3 n = normalize(oo + d * k.x), east = normalize(cross(axis, vec3(0.0, 0.0, 1.0)));
		float lat = dot(n, axis), lon = atan(dot(n, east), dot(n, cross(east, axis))) / 6.28318 + time() * 0.0018;
		vec4 a = noise(vec3(cos(lon * 6.28318) * 0.18, sin(lon * 6.28318) * 0.18, lat * 0.55)), b = noise(vec3(cos(lon * 6.28318) * 0.55 + a.r * 0.2, sin(lon * 6.28318) * 0.55, lat * 2.2 + 0.10 * a.g));
		float bands = noise(vec3(0.3, 0.2, lat * 0.95 + 0.070 * (a.g - 0.5) + 0.030 * (b.g - 0.5))).g, fine = noise(vec3(0.7, 0.5, lat * 3.1 + 0.10 * (b.g - 0.5))).a;
		vec3 k1 = mix(vec3(0.30, 0.115, 0.20), vec3(0.90, 0.56, 0.42), smoothstep(0.34, 0.62, bands * 0.75 + fine * 0.25));
		k1 = mix(k1, vec3(0.95, 0.83, 0.74), smoothstep(0.60, 0.72, bands * 0.5 + fine * 0.5));
		float eye_ = length(vec2((fract(lon) - 0.48) * 9.0, (lat + 0.30) * 5.0));
		k1 = mix(k1, vec3(0.82, 0.22, 0.17) * (0.8 + 0.5 * sin(eye_ * 9.0 - time() * 0.1)), smoothstep(1.0, 0.7, eye_) * 0.8);
		vec3 p = n * kSize;
		float up = -dot(p, axis) / dot(sun, axis), shade = 1.0, day = smoothstep(-0.08, 0.35, dot(n, sun));
		if (up > 0.0) { float r = length(p + sun * up) / kSize; shade = 1.0 - 0.75 * smoothstep(1.32, 1.40, r) * smoothstep(2.35, 2.2, r) * (0.4 + 0.6 * noise(vec3(0.2, 0.4, r * 1.7)).g * 1.6); }
		c = k1 * day * shade * 0.44 + k1 * vec3(0.010, 0.008, 0.020) + pulse.rgb * k1 * 0.05 * (1.0 - day);
		float rim = 1.0 - abs(dot(n, d));
		c += vec3(0.55, 0.42, 0.95) * pow(rim, 3.5) * (0.10 + 0.8 * day);
		t = k.x;
	} else {
		float b = max(-dot(oo, d), 0.0), off = length(oo + d * b) - kSize;
		c += vec3(0.42, 0.32, 0.85) * exp(-off * 0.40) * 0.28 * smoothstep(-0.7, 0.5, dot(normalize(oo + d * b), sun));
	}
	float ring = -dot(oo, axis) / dot(d, axis);
	if (ring > 0.0 && ring < t) {
		vec3 p = oo + d * ring;
		float r = length(p) / kSize;
		if (r > 1.28 && r < 2.45) {
			float dense = noise(vec3(0.2, 0.4, r * 1.7)).g * 0.7 + noise(vec3(0.6, 0.1, r * 7.0)).a * 0.5, gap = smoothstep(0.012, 0.030, abs(r - 1.93)) * smoothstep(1.28, 1.34, r) * smoothstep(2.45, 2.30, r);
			float back = dot(p, sun), dark = back < 0.0 ? smoothstep(kSize * 0.96, kSize * 1.03, length(p - sun * back)) : 1.0, a = clamp(dense * 1.35 - 0.22, 0.0, 1.0) * gap;
			vec3 k1 = mix(vec3(0.42, 0.30, 0.34), vec3(0.95, 0.80, 0.68), dense) * (0.03 + 0.34 * dark);
			c = mix(c, k1, a * 0.88);
			vec2 u = vec2(atan(p.z, p.x) * 260.0, r * 150.0); // ice in it that takes the light
			c += vec3(1.0, 0.95, 0.9) * step(0.985, hash(floor(u + vec2(time() * 0.6, 0.0)))) * a * dark * pow(0.5 + 0.5 * sin(time() * 2.0 + u.x), 8.0) * 0.8;
		}
	}
	// a moon
	vec3 moon = from - vec3(-46.0 + 6.0 * sin(time() * 0.013), 54.0, 150.0);
	k = ballWay(moon, d, 6.5);
	if (k.x < k.y) {
		vec3 n = normalize(moon + d * k.x);
		float pits = noise(n * 0.42).b, small = noise(n * 1.3).b;
		c = vec3(0.42, 0.44, 0.52) * (0.55 + 0.5 * pits + 0.3 * small) * smoothstep(-0.05, 0.5, dot(n, sun) + 0.5 * (pits - 0.45)) * 0.75 + vec3(0.004, 0.004, 0.010);
	}
	// stones that tumble past
	float near_ = 1e9;
	for (int i = 0; i < 15; i++) {
		vec3 h = vec3(hash2(vec2(float(i), 5.0)), hash(vec2(float(i), 19.0))), n;
		float z = 14.0 + 9.0 * float(i) * (0.7 + 0.6 * h.y), run = fract(h.z + time() * (0.0050 + 0.0060 * h.x)), size = (0.30 + 2.6 * h.x * h.x * h.x) * smoothstep(8.0, 60.0, z) * (0.6 + z * 0.010), k1;
		vec3 where_ = vec3((run * 2.7 - 1.35) * z, (h.y * 0.95 - 0.28) * z * 0.62 + 0.10 * z * (run - 0.5), z);
		if (rockMet(from, d, where_, size, h, time() * (0.10 + 0.35 * h.z) + h.x * 9.0, k1, n) && k1 < near_) {
			vec3 p = from + d * k1 - where_;
			float rough = noise(p * 0.16 + h).g + 0.6 * noise(p * 0.5 + h).b + 0.5 * noise(p * 1.3 + h.zxy).a;
			near_ = k1;
			c = vec3(0.17, 0.135, 0.135) * (0.35 + rough) * max(dot(n, sun), 0.0) * 1.3 + vec3(0.010, 0.008, 0.020) + pulse.rgb * 0.06 * max(-n.z, 0.0) + vec3(0.10, 0.05, 0.20) * pow(1.0 - abs(dot(n, d)), 3.0) * 0.5;
		}
	}
	return c * 0.90;
}
#endif
