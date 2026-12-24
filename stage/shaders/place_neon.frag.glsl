// SPDX-License-Identifier: AGPL-3.0-or-later
// A drive by night that never ends: a grid that runs under one, hills of lines, towers and their signs on both sides, gates
// of light that one goes through, a sun that sets behind a city. The strikes run away down the road and light all they pass.
const float kCell = 10.0, kTile = 640.0;
float driven() { return mod(time() * 19.0, kTile * 26.0); }
vec2 landAt(vec2 p) { return textureLod(map, vec2(p.x / kTile + 0.5, fract(p.y / kTile)), 0.0).xy; }

#ifdef GROUND
float corner(vec2 id)
{
	float x = abs(id.x + 0.0) * kCell, n = noise(vec3(id.x / 64.0 * 3.0, id.y / 64.0 * 2.0, 0.3)).r * 0.65 + noise(vec3(id.x / 64.0 * 7.0, id.y / 64.0 * 7.0, 0.7)).r * 0.35;
	return smoothstep(38.0, 190.0, x) * 150.0 * max(n - 0.24, 0.0) + smoothstep(38.0, 60.0, x) * 4.0 * n;
}
vec4 mapped(vec2 at)
{
	vec2 p = vec2((at.x - 0.5) * kTile, at.y * kTile) / kCell, id = floor(p), f = p - id;
	float a = corner(id), b = corner(id + vec2(1.0, 0.0)), c = corner(id + vec2(0.0, 1.0)), d = corner(id + vec2(1.0, 1.0));
	bool low = f.x + f.y < 1.0; // two faces to a square
	float h = low ? a + (b - a) * f.x + (c - a) * f.y : d + (c - d) * (1.0 - f.x) + (b - d) * (1.0 - f.y);
	vec3 n = normalize(low ? vec3(a - b, kCell, a - c) : vec3(c - d, kCell, b - d));
	return vec4(h, 0.5 + 0.5 * dot(n, normalize(vec3(-0.5, 0.4, -0.7))), 0.0, 1.0);
}
#elif defined(FAR)
vec4 beyond(vec3 d)
{
	vec2 p = d.xy / max(d.z, 0.05);
	float up = max(p.y, 0.0), away = smoothstep(0.62, 0.0, up);
	vec3 c = mix(vec3(0.0050, 0.0035, 0.0240), vec3(0.155, 0.014, 0.130), away * away * away);
	c += vec3(0.075, 0.020, 0.110) * smoothstep(0.52, 0.72, noise(vec3(p.x * 0.28, p.y * 1.5, 0.3)).g) * smoothstep(0.55, 0.12, up);
	vec2 u = (p - vec2(0.02, 0.225)) / 0.205;
	float r = length(u), slit = smoothstep(0.06, 0.0, (0.34 - 0.52 * u.y) * 0.5 - abs(fract(u.y * 5.2 + 0.25) - 0.5) - 0.0), disc = smoothstep(1.01, 0.99, r) * (u.y > 0.42 ? 1.0 : slit);
	float a = disc;
	c = mix(c, mix(vec3(0.95, 0.055, 0.36), vec3(1.0, 0.52, 0.10), smoothstep(-0.7, 0.9, u.y)) * 0.80, disc);
	c += vec3(0.80, 0.08, 0.38) * 0.22 * exp(-max(r - 1.0, 0.0) * 3.0);
	for (int i = 0; i < 3; i++) { // the city, three rows of it
		float f = float(i), wide = 0.030 - 0.007 * (2.0 - f), id = floor(p.x / wide + 0.37 * f), h = hash(vec2(id, f + 2.0)), x = fract(p.x / wide + 0.37 * f) - 0.5;
		float high = (0.035 + 0.115 * h * h + 0.075 * exp(-sq(p.x / 0.30))) * (1.15 - 0.25 * f), gap = 0.46 - 0.10 * fract(h * 13.0);
		if (h > 0.8 && abs(x) < 0.04 && p.y < high + 0.022) { c = vec3(0.02, 0.01, 0.04); a = 1.0; }
		if (abs(x) < gap && p.y < high) {
			vec2 w = vec2(x / gap * 4.0, p.y * 260.0), cell = floor(w);
			float lit = step(0.66, hash(cell + id * 7.0 + f * 31.0)) * step(0.22, fract(w.x)) * step(0.35, fract(w.y));
			c = vec3(0.012, 0.007, 0.030) * (0.7 + 0.4 * f) + mix(vec3(0.10, 0.75, 0.95), vec3(1.0, 0.18, 0.62), step(0.5, fract(h * 31.0))) * (lit * 0.50 + 0.55 * smoothstep(0.0035, 0.0010, abs(p.y - high)) * step(0.45, fract(h * 7.0)));
			c = mix(c, vec3(0.155, 0.014, 0.130), 0.42 - 0.17 * f);
			a = 1.0;
		}
	}
	return vec4(c, a);
}
#else
vec4 struckAt(vec2 p) // the light of the strikes, as it passes there
{
	vec4 s = vec4(0.0);
	for (int i = 0; i < 8; i++) {
		vec4 a = happening[2 * i], b = happening[2 * i + 1];
		if (a.z <= 0.001) continue;
		float r = length((p - vec2(a.x, 4.0)) * vec2(1.35, 1.0)), go = 6.0 + 74.0 * a.w, k = a.z * exp(-a.w * 0.8) * (exp(-sq((r - go) / (2.2 + 4.5 * a.w))) + 0.22 * smoothstep(go, go * 0.5, r) * exp(-a.w * 2.0));
		s += vec4(b.rgb * k, k);
	}
	return s;
}
vec3 skyOver(vec3 d, vec2 at)
{
	vec4 far = beyondAt(d);
	return far.rgb * (1.0 + 0.45 * energy() * far.a) + (0.7 * stars(d, 0.40, 0.030) + distantAt(at)) * (1.0 - far.a) * smoothstep(0.02, 0.35, d.y);
}

vec3 tube(float u) // what the signs of a city are blown in
{
	u = fract(u) * 5.0;
	return u < 1.0 ? vec3(0.05, 0.80, 1.00) : u < 2.0 ? vec3(1.00, 0.08, 0.55) : u < 3.0 ? vec3(0.52, 0.16, 1.00) : u < 4.0 ? vec3(1.00, 0.40, 0.08) : vec3(0.08, 0.95, 0.68);
}
void towers(vec3 o, vec3 d, inout float t, inout vec3 c, bool mirrored)
{
	const float kLot = 31.0;
	float first = floor((o.z + driven()) / kLot);
	for (int i = 0; i < (mirrored ? 8 : 13); i++)
		for (int s = -1; s <= 1; s += 2) {
			vec2 id = vec2(mod(first + float(i), 512.0), float(s)), h = hash2(id + 3.0), g = hash2(id + 17.0);
			if (g.x < 0.24) continue;
			vec3 half_ = vec3(5.0 + 3.0 * h.x, 7.0 + 27.0 * h.y * h.y + 6.0 * g.y, 6.0 + 6.0 * g.y), at = vec3(float(s) * (17.5 + half_.x + 6.0 * h.y), half_.y - 1.0, (first + float(i) + 0.5) * kLot - driven()), n;
			vec2 k = boxWay(o - at, d, half_, n);
			if (k.x > k.y || k.x < 0.1 || k.x > t) continue;
			vec3 p = o + d * k.x - at;
			float side = abs(n.x) > 0.5 ? p.z : p.x, across = abs(n.x) > 0.5 ? half_.z : half_.x, w = thin * k.x;
			vec4 lit = struckAt(at.xz);
			vec3 tint = tube(g.x * 7.0), tint2 = tube(h.x * 7.0 + 1.3);
			vec2 u = vec2(side / 1.55, (p.y + half_.y) / 2.1), cell = floor(u), f = abs(fract(u) - 0.5);
			float on = hash(cell + id * 5.0 + n.xz * 3.0 + floor(time() * 0.11 + 9.0 * hash(cell + 2.0)) * 0.37);
			float many = 0.22 + 0.13 * energy() + 0.34 * clamp(lit.a, 0.0, 1.0), blur = smoothstep(0.22, 0.60, w / 1.55);
			float shows = mix(step(on, many) * (1.0 - smoothstep(0.33 - w * 0.4, 0.33 + w * 0.4, f.x)) * (1.0 - smoothstep(0.30 - w * 0.3, 0.30 + w * 0.3, f.y)), many * 0.40, blur); // (too far to be told apart: as many as there are)
			vec3 k2 = vec3(0.010, 0.007, 0.022) * (abs(n.x) > 0.5 ? 1.0 : 1.7) + mix(vec3(1.0, 0.62, 0.30), tint, step(0.35, fract(on * 71.0))) * shows * (0.14 + 0.36 * fract(on * 37.0)) * (0.8 + 0.5 * energy());
			k2 += lit.rgb * (0.06 + 0.45 * shows);
			float edge = min(across - abs(side), half_.y - p.y); // tubes along its edges
			if (g.y > 0.40) k2 += tint2 * (0.95 * smoothstep(0.16 + w, 0.05, edge) + 0.13 * exp(-edge * 0.9)) * (0.75 + 1.3 * energy() + lit.a);
			if (abs(n.x) > 0.5 && h.x > 0.35) { // a sign, that stands out of its side: strokes that mean nothing
				vec2 v = vec2((p.z + half_.z * 0.45) / 1.7, (p.y - half_.y * 0.15) / 1.9);
				if (abs(v.x) < 1.15 && abs(v.y) < 4.0) {
					vec2 m = floor(v * 2.0 + 0.01), e = abs(fract(v * 2.0) - 0.5);
					float stroke = max(step(0.42, hash(m + id)) * smoothstep(0.34, 0.20, e.x), step(0.36, hash(m + id + 9.0)) * smoothstep(0.34, 0.20, e.y));
					k2 = mix(k2, vec3(0.012, 0.004, 0.020), 0.85) + tint * (stroke * 0.95 + 0.9 * smoothstep(0.10, 0.03, min(1.15 - abs(v.x), 4.0 - abs(v.y)))) * (0.85 + 0.15 * sin(time() * 9.0 + g.x * 40.0) * step(0.8, g.x));
				}
			}
			c = mix(vec3(0.115, 0.012, 0.105), k2, exp(-k.x * 0.0042));
			t = k.x;
		}
}

vec3 place()
{
	vec3 d = way, c = skyOver(d, q), haze = vec3(0.120, 0.013, 0.105);
	float t = 3.0, past = t, met = -1.0, z0 = driven();
	if (d.y < 0.42)
		for (int i = 0; i < 48 && t < 620.0; i++) {
			vec3 p = from + d * t;
			float over_ = p.y - landAt(vec2(p.x, p.z + z0)).x;
			if (over_ < 0.0) {
				for (int k = 0; k < 5; k++) { float m = 0.5 * (past + t); vec3 e = from + d * m; if (e.y < landAt(vec2(e.x, e.z + z0)).x) t = m; else past = m; }
				met = t;
				break;
			}
			past = t;
			t += max(over_ * 0.55, 0.4 + 0.016 * t);
		}
	float far = met > 0.0 ? met : 1e9;
	if (met > 0.0) {
		vec3 p = from + d * met, g = ground(q.y, facing.z, 9.0);
		vec2 u = vec2(p.x, p.z + z0), l = landAt(u), lean = rippled(g), f = abs(fract(u / kCell + 0.5) - 0.5) * kCell;
		vec4 lit = struckAt(p.xz);
		float slant = abs(d.y) + 0.05, wx = 0.045 + thin * met * 0.8, wz = 0.045 + thin * met * 0.8 / slant;
		float lines = max(smoothstep(wx * 2.0, wx * 0.5, f.x), smoothstep(wz * 2.0, wz * 0.5, f.y)), halo = exp(-min(f.x, f.y / (1.0 + 0.02 * met)) * 1.4);
		vec3 tint = mix(vec3(0.95, 0.10, 0.62), vec3(0.10, 0.75, 1.0), smoothstep(2.0, 55.0, l.x));
		c = vec3(0.007, 0.004, 0.018) * (0.5 + l.y);
		if (abs(p.x) < 15.0) { // the road, wet: what is over it, drawn out
			float wet = noise(vec3(u.x * 0.05, mod(u.y, 1000.0) * 0.02, 0.4)).g;
			vec3 r = normalize(vec3(d.x + 0.05 * (noise(vec3(u.x * 0.21, mod(u.y, 1000.0) * 0.040, 0.2)).r - 0.5) + lean.x * 0.03, -d.y + lean.y * 0.02, d.z));
			vec3 m = beyondAt(r).rgb;
			float k = 1e9;
			towers(p, r, k, m, true);
			c = vec3(0.006, 0.004, 0.012) + m * (0.10 + 0.55 * wet * wet) * (0.35 + 0.65 * pow(1.0 - slant, 3.0));
			float dash = step(fract(u.y / 14.0), 0.5) * smoothstep(0.16 + wx, 0.10, abs(p.x)), rim = smoothstep(0.16 + wx, 0.08, abs(abs(p.x) - 13.6));
			c += vec3(1.0, 0.85, 0.55) * dash * 0.55 + vec3(0.10, 0.80, 1.0) * (rim * 1.1 + 0.10 * exp(-abs(abs(p.x) - 13.6) * 0.8)) * (0.8 + energy());
			lines *= 0.30;
			halo *= 0.2;
		}
		c += tint * (lines * 0.62 + halo * 0.030) * (0.55 + 0.7 * energy()) + lit.rgb * (lines * 2.6 + halo * 0.22 + 0.05);
		c += airAt(airLit, g.xy).rgb * 0.10 * g.z;
		c = mix(c, haze, 1.0 - exp(-met * 0.0040));
	}
	towers(from, d, far, c, false);
	for (int i = 0; i < 6; i++) { // the gates
		float id = floor((from.z + z0) / 93.0) + float(i) + 1.0, z = id * 93.0 - z0, k = (z - from.z) / d.z;
		if (k < 0.3 || k > far + 2.0) continue;
		vec2 p = (from + d * k).xy, u = vec2(abs(p.x), p.y);
		int kind = int(mod(id, 3.0));
		float e = kind == 0 ? abs(length(vec2(p.x, max(p.y, 0.0) * 1.05)) - 15.2) : kind == 1 ? abs(max(u.x - 14.6, u.y - 12.5)) : abs(max(u.x * 0.82 + u.y * 0.57 - 14.8, u.y - 14.0 + 0.0 * u.x));
		if (p.y < -0.3) continue;
		vec4 lit = struckAt(vec2(0.0, z));
		float w = thin * k;
		c += (tube(mod(id * 0.2 + 0.1, 1.0)) * (0.55 + 0.7 * energy()) + lit.rgb * 2.4) * (smoothstep(0.17 + w, 0.05, e) + 0.16 * exp(-e * 0.9) + 0.35 * smoothstep(0.10 + w, 0.03, abs(e - 0.75))) * exp(-k * 0.0048) * smoothstep(0.3, 6.0, k);
	}
	return c * 0.92;
}
#endif
