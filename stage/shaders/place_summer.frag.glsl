// SPDX-License-Identifier: AGPL-3.0-or-later
// High summer: meadows that the wind goes through in waves, woods, a village, windmills, a lane; the shadows of the clouds
// go over all of it, and the clouds themselves, great towers, stand behind (place.cpp: balloons, swallows).
const vec3 kSun = vec3(-0.62, 0.62, 0.28);
const float kWide = 2000.0;
const vec2 kCorner = vec2(-1000.0, 0.0);
vec4 landAt(vec2 p) { return textureLod(map, (p - kCorner) / kWide, 0.0); } // how high (with its trees), how wooded, how lit, how high without
float lane(vec2 p) { return p.x - 34.0 * sin(p.y * 0.0105 + 0.4) - 16.0 * sin(p.y * 0.027) + 0.10 * p.y - 8.0; }

#ifdef GROUND
float grass(vec2 p)
{
	float big = noise(vec3(p * 0.00042, 0.35)).r, small = noise(vec3(p * 0.0013, 0.8)).r;
	return (105.0 * (big - 0.45) + 34.0 * (small - 0.5)) * smoothstep(20.0, 420.0, p.y) + 95.0 * smoothstep(850.0, 1900.0, p.y) + 24.0 * smoothstep(230.0, 0.0, p.y);
}
float wooded(vec2 p)
{
	float w = noise(vec3(p * 0.0017, 0.55)).g + 0.10 * smoothstep(500.0, 1500.0, p.y);
	return smoothstep(0.585, 0.63, w) * smoothstep(9.0, 22.0, abs(lane(p))) * smoothstep(120.0, 240.0, p.y) * smoothstep(105.0, 165.0, length((p - vec2(-150.0, 520.0)) * vec2(0.8, 1.0)));
}
float raised(vec2 p)
{
	float w = wooded(p);
	return grass(p) + w * (5.0 + 13.0 * noise(vec3(p * 0.0125, 0.3)).b + 5.0 * noise(vec3(p * 0.031, 0.7)).b);
}
vec4 mapped(vec2 at)
{
	vec2 p = kCorner + at * kWide;
	float h = raised(p), e = 2.2, open = 1.0;
	vec3 n = normalize(vec3(h - raised(p + vec2(e, 0.0)), e, h - raised(p + vec2(0.0, e)))), sun = normalize(kSun);
	for (int i = 0; i < 16; i++) {
		float s = 3.0 * pow(1.32, float(i));
		open = min(open, 0.5 + (h + sun.y / length(sun.xz) * s - raised(p + normalize(sun.xz) * s)) / (0.10 * s + 1.0));
	}
	return vec4(h, wooded(p), clamp(dot(n, sun) * 1.1, 0.0, 1.0) * clamp(open, 0.0, 1.0), grass(p));
}
#endif

#ifdef FAR
vec4 beyond(vec3 d)
{
	float up = max(d.y, 0.0) / max(d.z, 0.05), x = d.x / max(d.z, 0.05), hides = 0.0;
	vec3 c = mix(vec3(0.34, 0.62, 0.80), vec3(0.040, 0.190, 0.560), smoothstep(-0.02, 0.55, up));
	c = mix(c, vec3(0.012, 0.090, 0.390), smoothstep(0.35, 0.95, up));
	float wisp = noise(vec3(x * 0.33 + up * 0.22 + time() * 0.0010, up * 1.6 - x * 0.12, 0.25)).g, thick = smoothstep(0.52, 0.74, wisp) * smoothstep(0.15, 0.45, up) * 0.55;
	c = mix(c, vec3(0.80, 0.90, 0.98), thick);
	hides = thick;
	Heap h = Heap(900.0, 7.0, 0.74, 620.0, 0.18, time() * 0.0050);
	float t = heapMet(from, d, 9500.0, 46000.0, h, 46);
	if (t > 0.0) {
		vec3 p = from + d * t;
		float lit = heapLit(p, normalize(kSun), h), high = clamp((p.y - 700.0) / 4200.0, 0.0, 1.0);
		float under = heapLit(p, vec3(0.30, 0.95, -0.25), h); // (in their shade, the light of the sky)
		vec3 k = mix(vec3(0.24, 0.40, 0.62), vec3(0.34, 0.51, 0.71), cut(0.42, under, 0.04));
		k = mix(k, vec3(0.46, 0.62, 0.78), max(cut(0.36, lit, 0.04), 0.8 * cut(0.62, under, 0.04)));
		k = mix(k, vec3(0.86, 0.91, 0.93), cut(0.55, lit, 0.04));
		k = mix(k, vec3(1.10, 1.08, 1.02), cut(0.76, lit, 0.05));
		c = mix(c, mix(k, vec3(0.42, 0.66, 0.82), 0.10 + 0.62 * smoothstep(13000.0, 46000.0, t) + 0.25 * (1.0 - smoothstep(0.0, 0.12, high))), 0.98);
		hides = 1.0;
	}
	for (int i = 0; i < 3; i++) { // blue hills, one behind the other
		float f = float(i), u = x + from.x * (0.00006 + 0.0001 * f), ridge = 0.100 - 0.030 * f + (0.095 - 0.020 * f) * (noise(vec3(u * (0.30 + 0.16 * f) + 0.31 * f, 0.2 + 0.3 * f, 0.6)).r - 0.45) + 0.010 * (noise(vec3(u * (2.0 + f), 0.4, 0.3 * f)).g - 0.5);
		float in_ = 1.0 - smoothstep(-0.0008, 0.0008, d.y / max(d.z, 0.05) - ridge), woods = noise(vec3(u * 3.4, d.y * 9.0, 0.2 + 0.2 * f)).b;
		c = mix(c, mix(vec3(0.150, 0.36, 0.52), vec3(0.050, 0.190, 0.215), f * 0.5) * (0.92 + 0.16 * step(0.45, woods)), in_);
		hides = max(hides, in_);
	}
	return vec4(c, hides);
}
#else
#ifndef GROUND
// The village: white walls, warm roofs.
vec4 village(vec3 o, vec3 d, float t)
{
	const float plot = 21.0;
	float back = min(13.0 / max(-d.y, 0.06), 150.0), left = back + 3.0;
	vec3 p = o + d * (t - back);
	for (int i = 0; i < 9 && left > 0.0; i++) {
		vec2 id = floor(p.xz / plot), mid = (id + 0.5) * plot, h = hash2(id);
		if (h.x < 0.66 * smoothstep(130.0, 70.0, length((mid - vec2(-150.0, 520.0)) * vec2(0.8, 1.0))) && abs(lane(mid)) > 9.0) {
			bool across = h.y < 0.5;
			vec3 half_ = across ? vec3(6.0, 2.7, 4.0) : vec3(4.0, 2.7, 6.0), n, m = vec3(mid.x + 4.0 * (fract(h.x * 9.0) - 0.5), landAt(mid).w + 2.0, mid.y);
			vec3 oo = p - m;
			float best = 1e9;
			vec3 c = vec3(0.0), roof = mix(vec3(0.62, 0.150, 0.075), vec3(0.24, 0.17, 0.20), step(0.72, fract(h.y * 7.0)));
			vec2 k = boxWay(oo - vec3(0.0, half_.y + 1.4, 0.0), d, vec3(half_.x + 0.6, 1.6, half_.z + 0.6), n);
			if (k.x < k.y && k.y > 0.0) {
				float wide = across ? half_.z + 0.6 : half_.x + 0.6;
				vec3 s = normalize(across ? vec3(0.0, wide, 3.0) : vec3(3.0, wide, 0.0));
				for (int j = 0; j < 2; j++) {
					vec3 m2 = s * vec3(j == 0 ? 1.0 : -1.0, 1.0, j == 0 ? 1.0 : -1.0);
					float u = (dot(vec3(0.0, half_.y + 3.0, 0.0), m2) - dot(oo, m2)) / dot(d, m2);
					if (u > k.x - 0.02 && u < k.y + 0.02 && u < best) { best = u; c = roof * (0.45 + 0.75 * step(0.42, dot(m2, normalize(kSun)))); }
				}
				vec3 w = oo + d * k.x;
				if (k.x < best && (across ? abs(n.x) : abs(n.z)) > 0.5 && w.y - half_.y < 3.0 * (1.0 - abs(across ? w.z : w.x) / wide)) { best = k.x; c = vec3(0.70, 0.67, 0.60) * (0.62 + 0.45 * step(0.1, dot(n, kSun))); }
			}
			k = boxWay(oo, d, half_, n);
			if (k.x < k.y && k.x > -1.0 && k.x < best) {
				vec3 w = oo + d * k.x;
				float s = abs(n.x) > 0.5 ? w.z : w.x;
				vec2 g = fract(vec2(s / 2.4 + 0.5, (w.y + half_.y) / 2.7));
				best = k.x;
				c = vec3(0.78, 0.75, 0.68) * (n.y > 0.5 ? 0.8 : 0.60 + 0.48 * step(0.1, dot(n, kSun)));
				if (n.y < 0.5 && g.x > 0.28 && g.x < 0.72 && g.y > 0.30 && g.y < 0.80) c = vec3(0.10, 0.17, 0.24);
			}
			if (best < 1e8) return vec4(c, t - back + best + (back + 3.0 - left));
		}
		vec2 to = ((id + step(vec2(0.0), d.xz)) * plot - p.xz) / d.xz;
		float go = min(to.x, to.y) + 0.05;
		p += d * go;
		left -= go;
	}
	return vec4(0.0);
}

// A windmill: a white tower, a cap, four sails that turn with the wind.
void windmill(inout float t, inout vec3 c, vec3 o, vec3 d, vec2 at, float size, float phase)
{
	vec2 k = passes(o, d, at);
	if (k.y < 0.0 || k.y > t + 6.0) return;
	float y = (o.y + d.y * k.y - landAt(at).w) / size, x = k.x / size, w = thin * k.y / size;
	if (abs(x) > 13.0 || y > 25.0 || y < -2.0) return;
	float wide = 2.7 - 0.10 * y;
	if (y < 11.0) { float in_ = 1.0 - smoothstep(-w, w, abs(x) - wide); c = mix(c, vec3(0.86, 0.84, 0.78) * (x < wide * 0.15 ? 1.0 : 0.60) * (1.0 - 0.75 * step(abs(x - 0.2), 0.42) * step(abs(y - 6.0), 0.7)), in_); if (in_ > 0.5) t = k.y; }
	else if (y < 13.6) c = mix(c, vec3(0.50, 0.13, 0.08) * (x < 0.0 ? 1.0 : 0.6), 1.0 - smoothstep(-w, w, abs(x) - 1.7 * sqrt(max(1.0 - sq((y - 11.0) / 2.6), 0.0))));
	vec2 p = turn(time() * (0.42 + 0.9 * energy() * 0.0) + phase) * vec2(x * 1.15, y - 11.6);
	p = abs(p.x) > abs(p.y) ? vec2(p.y * sign(p.x), abs(p.x)) : vec2(-p.x * sign(p.y), abs(p.y));
	float sail = max(max(-p.x - 0.05, p.x - 1.7), max(p.y - 10.6, 1.6 - p.y)), arm = max(abs(p.x) - 0.13, p.y - 10.8), slats = max(step(0.80, fract(p.y * 0.9)), step(1.45, p.x));
	c = mix(c, mix(vec3(0.92, 0.90, 0.84), vec3(0.40, 0.30, 0.22), slats * 0.6), (1.0 - smoothstep(-w, w, sail)) * 0.94);
	c = mix(c, vec3(0.25, 0.16, 0.11), 1.0 - smoothstep(-w, w, arm));
}

vec3 place()
{
	vec3 d = way, c;
	float t = 6.0, past = t, met = -1.0;
	if (d.y < 0.12)
		for (int i = 0; i < 74; i++) {
			vec3 p = from + d * t;
			float over_ = p.y - landAt(p.xz).x;
			if (over_ < 0.0) {
				for (int k = 0; k < 5; k++) { float m = 0.5 * (past + t); vec3 e = from + d * m; if (e.y < landAt(e.xz).x) t = m; else past = m; }
				met = t;
				break;
			}
			past = t;
			t += max(over_ * 0.55, 0.5 + 0.012 * t);
			if (t * d.z > 1960.0) break;
		}
	if (met > 0.0) {
		vec3 p = from + d * met;
		vec4 l = landAt(p.xz);
		// the shadows of the clouds, the wind that lays the grass in waves
		float shade = cut(0.555, noise(vec3((p.xz + vec2(time() * 9.0, 0.0)) * 0.00062, 0.4)).g, 0.012), near_ = smoothstep(420.0, 60.0, met);
		float gust = noise(vec3(p.x * 0.0052 - time() * 0.030, p.z * 0.0030, time() * 0.010)).g, blow = noise(vec3(p.x * 0.021 - time() * 0.085, p.z * 0.0078, 0.4)).g;
		float day = l.z * (1.0 - 0.62 * shade), field = noise(vec3(p.xz * 0.0021, 0.15)).r;
		vec3 meadow = mix(vec3(0.150, 0.40, 0.045), vec3(0.36, 0.52, 0.060), cut(0.53, field, 0.01));
		meadow = mix(meadow, vec3(0.62, 0.55, 0.13), cut(0.62, field, 0.01) * 0.85);
		c = meadow * mix(vec3(0.34, 0.52, 0.72), vec3(1.0, 0.98, 0.88), cut(0.30, day, 0.05));
		c *= 1.0 + 0.30 * cut(0.56, gust * 0.6 + blow * 0.4, 0.015) * (0.4 + 0.6 * near_) + 0.35 * cut(0.63, gust * 0.6 + blow * 0.4, 0.015);
		float tufts = noise(vec3(p.x * 0.12, p.z * 0.045, 0.2)).a;
		c *= 1.0 - 0.16 * cut(0.52, tufts, 0.03) * near_;
		vec2 f = p.xz * 0.55, id = floor(f), h = hash2(id); // flowers
		float flower = step(0.88, h.x) * (1.0 - smoothstep(0.10, 0.20 + thin * met * 0.4, length(fract(f) - 0.3 - 0.4 * h))) * smoothstep(190.0, 40.0, met) * cut(0.50, noise(vec3(p.xz * 0.004, 0.9)).g, 0.03);
		c = mix(c, h.y < 0.4 ? vec3(0.95, 0.92, 0.85) : h.y < 0.7 ? vec3(1.0, 0.75, 0.10) : vec3(0.85, 0.20, 0.25), flower);
		float road = abs(lane(p.xz));
		c = mix(c, vec3(0.72, 0.62, 0.42) * mix(vec3(0.42, 0.52, 0.68), vec3(1.0), cut(0.30, day, 0.05)), smoothstep(2.6 + thin * met, 2.0, road) * (1.0 - 0.5 * smoothstep(0.7, 0.4, road)));
		if (l.y > 0.4) { // woods
			float lit = day + 0.35 * (noise(vec3(p.xz * 0.055, p.y * 0.05)).b - 0.45);
			c = mix(vec3(0.014, 0.085, 0.060), vec3(0.045, 0.190, 0.055), cut(0.24, lit, 0.04));
			c = mix(c, vec3(0.140, 0.35, 0.065), cut(0.50, lit, 0.05));
		}
		// what the strikes send over the grass
		vec3 g = ground(q.y, facing.z, 9.0);
		float lean = -rippled(g).y;
		c *= 1.0 + 0.9 * cut(0.10, lean, 0.05) * g.z - 0.35 * cut(0.10, -lean, 0.05) * g.z;
		c += airAt(airLit, g.xy).rgb * 0.05 * g.z;
		if (abs(p.x + 150.0) < 230.0 && abs(p.z - 560.0) < 260.0) {
			vec4 house = village(from, d, met);
			if (house.a > 0.0) c = house.rgb;
		}
		c = mix(c, vec3(0.30, 0.56, 0.70), 1.0 - exp(-met * 0.00042));
		t = met;
	} else {
		vec4 far = beyondAt(d);
		c = far.rgb + distantAt(seenAt(d)) * (1.0 - far.a);
		t = 1e5;
	}
	windmill(t, c, from, d, vec2(205.0, 520.0), 1.25, 0.3);
	windmill(t, c, from, d, vec2(120.0, 760.0), 1.25, 1.1);
	windmill(t, c, from, d, vec2(-330.0, 900.0), 1.3, 0.7);
	// the grass at one's feet, blown the same way
	float x = way.x / way.z + standing.x * 0.02;
	for (int i = 0; i < 2; i++) {
		float f = float(i), n = 38.0 + 20.0 * f, lean = 0.012 * (0.6 + sin(time() * (1.7 - 0.3 * f) + x * 5.0) + 0.5 * sin(time() * 3.1 + x * 13.0)) * (1.0 + 2.0 * pulse.w), low = q.y - 0.012 + 0.016 * f, id = floor((x - lean * low * 12.0) * n + f * 0.4), h = hash(vec2(id, 7.0 + f)), blade = abs(fract((x - lean * low * 12.0) * n + f * 0.4) - 0.5);
		float in_ = step(low, 0.075 * h * (1.0 - blade * 2.0));
		c = mix(c, mix(vec3(0.045, 0.200, 0.035), vec3(0.20, 0.46, 0.055), step(0.5, fract(h * 9.0)) * (1.0 - 0.6 * f)), in_);
	}
	return c * mix(vec3(0.36, 0.40, 0.44), vec3(0.50), smoothstep(0.15, 0.8, dot(c, vec3(0.33))));
}
#endif
#endif
