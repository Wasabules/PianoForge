// SPDX-License-Identifier: AGPL-3.0-or-later
// A palace that molten gold has flooded: two rows of columns of black marble, a vault, a rose window at the end; the metal
// heaves slowly, threads of it pour from above, and each hard strike throws up a drop that draws the rest after it.
const float kHigh = 44.0, kEnd = 170.0;
float swell(vec2 p) { return 5.2 * (noise(vec3(p * 0.0120 + vec2(0.0, time() * 0.0045), time() * 0.0060)).r - 0.5) + 1.7 * (noise(vec3(p * 0.034 - vec2(time() * 0.0050, 0.0), 0.4 + time() * 0.010)).r - 0.5); }
float melt(float a, float b, float k) { float h = max(k - abs(a - b), 0.0) / k; return min(a, b) - h * h * k * 0.25; }

const vec3 kPours[3] = vec3[3](vec3(-13.0, 0.42, 58.0), vec3(9.5, 0.30, 37.0), vec3(14.0, 0.55, 88.0)); // where, how thick (y)
float metal(vec3 p, int near_, bool fine)
{
	float h = swell(p.xz);
	if (fine) {
		h += 0.10 * (noise(vec3(p.xz * 0.11, time() * 0.02)).r - 0.5);
		for (int i = 0; i < 8; i++) { // the rings that a drop leaves
			vec4 a = happening[2 * i], b = happening[2 * i + 1];
			if (a.w <= 0.01) continue;
			float r = length(p.xz - a.xz), go = 7.5 * b.w;
			h += 0.42 * a.w * sin((r - go) * 1.9) * exp(-sq((r - go * 0.7) / (1.2 + 2.2 * b.w))) * exp(-b.w * 0.9);
		}
	}
	float d = p.y - h;
	for (int i = 0; i < 8; i++)
		if ((near_ & (1 << i)) != 0) d = melt(d, length((p - happening[2 * i].xyz) * vec3(1.0, 0.86, 1.0)) - happening[2 * i].w, 2.6);
	for (int i = 0; i < 3; i++)
		if ((near_ & (256 << i)) != 0) {
			vec2 u = p.xz - kPours[i].xz - 0.22 * vec2(sin(p.y * 0.35 + time() * 1.1), cos(p.y * 0.27 + time() * 0.8));
			d = melt(d, length(u) - kPours[i].y * (1.0 + 0.30 * sin(p.y * 0.9 + time() * 5.0) * 0.5 + 0.9 * exp(-max(p.y, 0.0) * 0.5)), 2.2);
		}
	return d;
}

vec3 rose(vec2 p) // the window at the end
{
	float r = length(p), a = atan(p.y, p.x) + 0.02 * time();
	if (r > 25.0) return vec3(0.0);
	float petals = abs(sin(a * 6.0)), ring = min(min(abs(r - 24.2), abs(r - 15.0)), abs(r - 6.0)), lead = min(ring - 0.35, max(petals * r * 0.16 - 0.32, 6.0 - r));
	float leaf = abs(r - (15.0 + 7.5 * sqrt(abs(sin(a * 6.0))))) - 0.28;
	float open = smoothstep(0.0, 0.35, min(lead, r > 15.0 ? leaf : 1.0));
	vec3 glass = mix(vec3(1.0, 0.58, 0.18), vec3(1.0, 0.30, 0.10), 0.5 + 0.5 * sin(a * 12.0 + r * 0.45));
	return glass * open * (0.55 + 0.9 * energy()) * (0.7 + 0.5 * noise(vec3(p * 0.03, time() * 0.02)).g);
}

vec3 hall(vec3 o, vec3 d, bool mirrored, out float t) // all but the metal
{
	t = (kEnd - o.z) / max(d.z, 1e-3);
	vec3 p = o + d * t, c;
	vec3 warm = vec3(1.0, 0.62, 0.27), light = warm * (0.55 + 0.9 * energy()) + flash.rgb * 0.15;
	c = vec3(0.012, 0.009, 0.009) + rose(p.xy - vec2(0.0, 29.0));
	float up = (kHigh + 9.0 * cos(clamp((o.x + d.x * t) / 34.0, -1.4, 1.4)) - o.y) / max(d.y, 1e-4), side = ((d.x > 0.0 ? 33.0 : -33.0) - o.x) / d.x;
	if (up > 0.0 && up < t) { // the vault: ribs of gold, night painted between them
		t = up;
		p = o + d * t;
		vec2 u = vec2(p.x / 8.5, p.z / 17.0), f = abs(fract(u) - 0.5);
		float rib = min(min(f.x * 8.5, f.y * 17.0), abs(f.x - f.y) * 7.0);
		c = vec3(0.012, 0.012, 0.028) + warm * step(0.975, hash(floor(p.xz * 1.6))) * 0.35;
		c = mix(c, warm * 0.22, smoothstep(0.42, 0.25, rib));
	}
	if (side > 0.0 && side < t) { // the side walls: tall windows, the day through them on one side
		t = side;
		p = o + d * t;
		float z = (fract(p.z / 17.0 + 0.5) - 0.5) * 17.0, arch = p.y < 24.0 ? abs(z) - 4.0 : length(vec2(z, p.y - 24.0)) - 4.0;
		c = vec3(0.016, 0.012, 0.011) * (0.7 + 0.6 * noise(p * 0.04).g);
		c = mix(c, warm * 0.20, smoothstep(0.45, 0.15, abs(arch - 0.7)));
		float bars = min(abs(z), abs(fract(p.y / 4.0) - 0.5) * 4.0);
		if (arch < 0.0) c = (d.x < 0.0 ? vec3(1.0, 0.66, 0.34) * 0.75 : vec3(0.10, 0.08, 0.13)) * smoothstep(0.06, 0.20, bars) * smoothstep(4.0, 16.0, p.y);
	}
	for (int i = 0; i < 9; i++)
		for (int s = -1; s <= 1; s += 2) {
			vec2 at = vec2(20.5 * float(s), 21.5 + 17.0 * float(i)), k = passes(o, d, at);
			float y = o.y + d.y * k.y, r = 1.75 + 0.8 * smoothstep(5.0, 0.5, y) + 2.0 * smoothstep(27.0, 33.0, y), w = thin * k.y;
			if (k.y < 0.2 || k.y > t || abs(k.x) > r + w || y > kHigh) continue;
			float x = clamp(k.x / r, -1.0, 1.0), vein = pow(1.0 - abs(2.0 * noise(vec3(asin(x) * 0.13 + 0.2 * float(i), y * 0.022, 0.35 + 0.2 * float(s))).r - 1.0), 16.0), gild = step(4.2, y) * step(y, 5.0) + step(27.5, y) * step(y, 33.0) * (0.35 + 0.65 * step(0.4, fract(y * 0.8)));
			vec3 m = vec3(0.010, 0.008, 0.009) + warm * vein * 0.10;
			m = mix(m, warm * 0.16 + warm * 0.8 * pow(max(1.0 - abs(x + 0.45), 0.0), 6.0), gild);
			m += light * (0.20 * exp(-sq((x * float(s) + 0.62) / 0.09)) + 0.012 * (1.0 - x * x));
			m += warm * 0.13 * exp(-max(y, 0.0) * 0.20) * (1.0 - 0.6 * abs(x)); // what the metal sends up on it
			c = mix(c, m, 1.0 - smoothstep(r - w, r + w, abs(k.x)));
			t = k.y;
		}
	return mix(c, vec3(0.044, 0.019, 0.008) * (0.6 + 0.8 * energy()), 1.0 - exp(-t * 0.0068));
}

vec3 place()
{
	vec3 d = way;
	float t, far;
	vec3 c = hall(from, d, false, far);
	int near_ = 0;
	for (int i = 0; i < 8; i++) {
		vec4 a = happening[2 * i];
		vec3 to = a.xyz - from;
		if (a.w > 0.01 && length(to - d * max(dot(to, d), 0.0)) < a.w + 3.2) near_ |= 1 << i;
	}
	for (int i = 0; i < 3; i++) if (abs(passes(from, d, kPours[i].xz).x) < kPours[i].y + 2.0) near_ |= 256 << i;
	t = 2.0;
	bool met = false;
	if (near_ == 0) t = d.y < -1e-4 ? max(t, (from.y - 3.4) / -d.y) : 1e9;
	for (int i = 0; i < 60 && t < far; i++) {
		float over_ = metal(from + d * t, near_, false);
		if (over_ < 0.004 + 0.0012 * t) { met = true; break; }
		t += max(over_ * 0.80, 0.02 + 0.002 * t);
	}
	if (met) {
		vec3 p = from + d * t, g = ground(q.y, facing.z, 9.0), n;
		vec2 lean = rippled(g);
		float e = 0.04 + 0.0022 * t, h = metal(p, near_, true);
		n = normalize(vec3(metal(p + vec3(e, 0.0, 0.0), near_, true) - h - lean.x * 0.12 * e, metal(p + vec3(0.0, e, 0.0), near_, true) - h, metal(p + vec3(0.0, 0.0, e), near_, true) - h - lean.y * 0.12 * e));
		vec3 r = reflect(d, n);
		float k2, face = max(dot(-d, n), 0.0);
		r.y = abs(r.y) + 0.01;
		vec3 back = r.z > 0.05 ? hall(p + n * 0.05, r, true, k2) : vec3(0.030, 0.018, 0.012) + vec3(1.0, 0.66, 0.34) * (0.55 * exp(-sq((r.y - 0.55) / 0.10)) * smoothstep(0.7, 0.2, abs(r.x)) + 0.30 * exp(-sq((r.x + 0.75) / 0.12)));
		vec3 gold = mix(vec3(1.0, 0.56, 0.17), vec3(1.0, 0.86, 0.62), pow(1.0 - face, 5.0));
		c = gold * (back * 1.55 + vec3(0.050, 0.028, 0.012)) + airAt(airLit, g.xy).rgb * 0.16 * g.z * (0.3 + abs(lean.y));
		for (int i = 0; i < 8; i++) { // each strike's own light on it
			vec4 a = happening[2 * i], b = happening[2 * i + 1];
			if (a.w > 0.01) c += gold * b.rgb * a.w * exp(-b.w * 1.3) * (0.75 * exp(-length(p.xz - a.xz) * 0.30) * (0.25 + pow(max(dot(r, normalize(a.xyz + vec3(0.0, 5.0, 0.0) - p)), 0.0), 6.0)));
		}
		c = mix(c, vec3(0.044, 0.019, 0.008) * (0.6 + 0.8 * energy()), 1.0 - exp(-t * 0.0068));
		far = t;
	}
	// the day that comes in by the windows on the left, in the dust
	float beams = 0.0, grain = fract(52.9829 * fract(dot(gl_FragCoord.xy, vec2(0.06711, 0.00584))));
	for (int i = 0; i < 11; i++) {
		vec3 p = from + d * min(far, 130.0) * (float(i) + grain) / 11.0;
		float y = p.y + 0.62 * (p.x + 33.0), z = (fract((p.z - 0.18 * (p.x + 33.0)) / 17.0 + 0.5) - 0.5) * 17.0;
		beams += 0.55 * smoothstep(5.6, 2.6, abs(z)) * smoothstep(4.0, 10.0, y) * smoothstep(30.0, 23.0, y) * (0.5 + noise(p * 0.02 + vec3(time() * 0.003)).g);
	}
	c += vec3(1.0, 0.62, 0.28) * beams * min(far, 130.0) / 130.0 * 0.034 * (0.8 + 1.2 * energy());
	return c * 0.86;
}
