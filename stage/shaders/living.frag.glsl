// SPDX-License-Identifier: AGPL-3.0-or-later
// A note of a living mood: a box of air a little larger than the bar, walked through from its face, in which something
// moves: water, a flame, a plant, a nebula, a storm, ice, gold, neon, a branch in blossom. What moves keeps to the note (its own height, from its lower end) or to the
// air (flames rise, whatever the note does).
in vec3 world;
in vec3 n;
flat in vec4 boxCentre, boxHalf, boxColour, boxExtra; // centre.w: its length in all (falling), -1 (rising); extra: since the strike (-1: to come), its phase, how hard, on the line (or minus how long ago it left it)
uniform sampler2D behind;
uniform sampler3D cloud;
uniform sampler2D air;    // the waves of the strikes, that shake it and light it as they pass
uniform sampler2D airLit;
out vec4 colour;

float time() { return misc.x; }
vec4 noise(vec3 p) { return textureLod(cloud, p, 0.0); } // a tile is 1: smooth, clouds, cells, other clouds
mat2 turn(float a) { float c = cos(a), s = sin(a); return mat2(c, -s, s, c); }
// A glow around something dies before the walls of its box, or the box would be seen.
float walls(vec3 p) { return smoothstep(boxHalf.x + kSwell.x, boxHalf.x + 0.05, abs(p.x - boxCentre.x)) * smoothstep(boxHalf.y + kSwell.y, boxHalf.y + 0.2, abs(p.y - boxCentre.y)); }
float strikeNow() { return boxExtra.x < 0.0 ? 0.0 : exp(-boxExtra.x / 0.30); }
// What is left of something loose at the end of a note that is behind (above as it falls, below once it rises free): it does
// not fade, it is torn, and each note comes undone in its own way. Asked once a pixel, in the middle of its depth: at each
// step through it, it cost 2.3 ms and looked the same.
float shreds(vec3 p)
{
	bool rises = boxCentre.w < 0.0;
	float phase = boxExtra.y, whole = 2.0 * boxHalf.y, loose = !rises ? 1.0 : boxExtra.w > 0.5 ? 0.0 : smoothstep(0.0, 0.5, -boxExtra.w);
	float left = (rises ? p.y - boxCentre.y + boxHalf.y : boxCentre.y + boxHalf.y - p.y) + 0.25, reach = min(0.9 + 2.4 * fract(phase * 13.7), whole * 0.8);
	if (loose <= 0.0 || left > reach * 1.6) return 1.0;
	float n = noise(vec3(p.x * 0.42 + phase * 5.0, p.y * 0.17 + time() * (rises ? 0.10 : -0.10), p.z * 0.42 + phase)).g * 0.6 + noise(vec3(p.x * 1.1 + phase, p.y * 0.42, p.z * 1.1 + time() * 0.05)).a * 0.4;
	return mix(1.0, smoothstep(-0.18, 0.25, left / reach - (n - 0.18) * 1.7 * smoothstep(1.6, 0.4, left / reach)), loose);
}

// --- Fire: gas that glows the brighter the denser, its cloud carried upward and torn on the way.
vec4 fire(vec3 o, vec3 d, float far, float step_, float t0)
{
	float torn = shreds(o + d * 0.5 * (t0 + far));
	float low = boxCentre.y - boxHalf.y, high = boxCentre.y + boxHalf.y, w = boxHalf.x, phase = boxExtra.y;
	vec3 sum = vec3(0.0);
	float veil = 1.0, strike = strikeNow();
	vec3 tint = boxColour.rgb;
	for (float t = t0; t < far; t += step_) {
		vec3 p = o + d * t;
		float x = p.x - boxCentre.x, z = p.z - boxCentre.z, u = p.y - low, over = max(p.y - high, 0.0);
		vec3 s = vec3(p.x * 0.23 + phase * 7.0, p.y * 0.135 - time() * 0.34, z * 0.23 + time() * 0.03);
		vec4 a = noise(s * 0.8);
		float loose = 0.10 + 0.42 * smoothstep(0.0, 1.6, u) + 0.5 * over; // held at its foot, loose at its tongues
		x += (a.r - 0.5) * 1.7 * loose;
		z += (a.a - 0.5) * 1.2 * loose;
		float b = noise(s * vec3(2.1, 1.7, 2.1) + vec3(0.0, -time() * 0.21, 0.3)).g;
		float wide = w * (1.38 + 0.30 * strike) * smoothstep(-0.22, 0.10, u) * max(1.0 - over / (1.25 + 0.5 * a.g), 0.0);
		if (wide < 0.05) continue;
		float r = length(vec2(x, z * 1.25));
		float dense = (1.0 - r / max(wide, 0.02)) + (b - 0.52) * 2.3 - 0.9 * (1.0 - torn);
		dense = clamp(dense * 1.25, 0.0, 1.0);
		if (dense <= 0.0) continue;
		float hot = dense * dense * (0.55 + 0.75 * a.g) * (1.0 - 0.35 * clamp(over, 0.0, 1.0));
		vec3 edge = pow(tint, vec3(1.7)) * 0.9 + tint * 0.12, mid = tint * 1.4 + tint.rbg * 0.10;
		vec3 c = mix(edge, mid, smoothstep(0.10, 0.45, hot));
		c = mix(c, tint * 1.6 + vec3(0.55, 0.42, 0.30) + tint.gbr * 0.15, smoothstep(0.42, 0.95, hot));
		sum += c * hot * veil * step_ * boxColour.w * (6.5 + 7.0 * strike);
		veil *= exp(-dense * step_ * 1.6);
	}
	return vec4(sum, (1.0 - veil) * 0.55);
}

// --- Cosmos: a nebula wound on itself, a thread of lightning in it, stars that come and go.
vec4 cosmos(vec3 o, vec3 d, float far, float step_, float t0)
{
	float torn = shreds(o + d * 0.5 * (t0 + far));
	float low = boxCentre.y - boxHalf.y, high = boxCentre.y + boxHalf.y, w = boxHalf.x, phase = boxExtra.y, strike = strikeNow();
	vec3 tint = boxColour.rgb, other = mix(tint, vec3(tint.b * 0.8 + 0.12, tint.r * 0.25 + 0.05, tint.g * 0.6 + 0.65), 0.55);
	vec3 sum = vec3(0.0);
	float veil = 1.0;
	for (float t = t0; t < far; t += step_) {
		vec3 p = o + d * t;
		float v = p.y - low, ends = smoothstep(-0.30, 0.12, v) * smoothstep(0.55, -0.15, p.y - high) * torn;
		vec3 q = vec3(p.x - boxCentre.x, v, p.z - boxCentre.z);
		vec2 q0 = q.xz;
		q.xz *= turn(v * 1.5 - time() * 1.1 + phase * 6.28);
		vec4 a = noise(vec3(q.x * 0.30 + phase, v * 0.12 + time() * 0.02, q.z * 0.30) * 0.9);
		vec4 b = noise(vec3(q.x * 0.55, v * 0.22 - time() * 0.05, q.z * 0.55 + phase * 3.0) + (a.rga - 0.5) * 0.35);
		float r = length(q.xz + (a.ra - 0.5) * 0.35);
		float arms = 0.5 + 0.5 * cos(2.0 * atan(q.z, q.x) + b.r * 5.0);
		float dense = clamp((1.15 - r / (w * 1.25)) * 0.9 + (b.g - 0.55) * 1.9, 0.0, 1.0) * ends * (0.35 + 0.65 * arms);
		vec3 c = mix(tint, other, smoothstep(0.35, 0.70, a.g)) * dense * dense * 5.0 + vec3(0.8) * pow(dense, 6.0) * 2.0;
		// the lightning: a wandering line
		float bolt = length(q.xz - vec2(noise(vec3(v * 0.13, time() * 0.31 + phase, 0.2)).r - 0.5, noise(vec3(v * 0.13, 0.7, time() * 0.29 + phase)).r - 0.5) * 1.1 * w / 0.39);
		c += (tint + 0.35) * ends * 0.010 / (bolt * bolt + 0.0035) * (0.55 + 0.45 * sin(v * 3.0 - time() * 9.0 + phase * 20.0)) * (0.45 + 1.6 * strike);
		// nothing at the walls of its box, or the box would be seen
		c *= smoothstep(w + kSwell.x, w + kSwell.x * 0.35, abs(q0.x)) * smoothstep(0.26 + kSwell.z, 0.26 + kSwell.z * 0.3, abs(q0.y));
		sum += c * veil * step_ * boxColour.w * 2.1;
		veil *= exp(-dense * step_ * 2.2);
	}
	// stars, in cells that turn with it
	vec3 p = o + d * (far * 0.5);
	vec2 cell = vec2((p.x - boxCentre.x) * 4.5, (p.y - low) * 4.5), id = floor(cell);
	float h = hash(id + phase * 91.0);
	vec2 at = fract(cell) - 0.5 - 0.35 * vec2(cos(h * 40.0 + time()), sin(h * 70.0 + time() * 0.8));
	float twinkle = pow(0.5 + 0.5 * sin(time() * (2.0 + 5.0 * h) + h * 50.0), 5.0) * step(0.55, h);
	float inside = smoothstep(w * 1.5, w * 0.6, abs(p.x - boxCentre.x)) * smoothstep(-0.1, 0.2, p.y - low) * smoothstep(0.3, -0.1, p.y - high);
	sum += (vec3(1.0) + tint) * twinkle * inside * boxColour.w * 0.035 / (dot(at, at) * 22.0 + 0.012);
	return vec4(sum, (1.0 - veil) * 0.7);
}

// --- Water: a body with a skin that ripples, a long drop with its tail drawn up; the light runs inside in moving nets.
float wide(float v, float over) { return 1.0 + 0.16 * exp(-sq((v - 0.30) / 0.35)) - 0.45 * smoothstep(-0.9, 0.35, over); }
float water(vec3 p)
{
	float low = boxCentre.y - boxHalf.y, high = boxCentre.y + boxHalf.y, phase = boxExtra.y, v = p.y - low, over = p.y - high;
	vec3 q = p - boxCentre.xyz;
	float calm = smoothstep(0.0, 1.2, v);
	q.x += 0.085 * sin(p.y * 2.1 - time() * 2.6 + phase * 6.28) * calm + 0.05 * sin(p.y * 4.7 + time() * 3.7 + phase * 9.0) * calm;
	q.z += 0.06 * cos(p.y * 2.7 - time() * 2.2 + phase * 4.0) * calm;
	float w = boxHalf.x * 0.92 * wide(v, over);
	float hy = boxHalf.y + 0.12;
	vec3 h = vec3(w, hy, 0.30 * w / boxHalf.x);
	float r = min(0.98 * min(w, h.z), hy);
	float s = roundedBox(q, h, r);
	vec4 a = noise(vec3(p.x * 0.28 + phase, p.y * 0.20 + time() * 0.16, p.z * 0.28 + time() * 0.07));
	return s - (a.r - 0.5) * 0.28 - (a.g - 0.5) * 0.12 - 0.05 * strikeNow() * sin(v * 9.0 - boxExtra.x * 26.0);
}
vec4 body(vec3 o, vec3 d, float far)
{
	float t = 0.0, s = 1.0;
	bool hit = false;
	for (int i = 0; i < 26 && t < far; i++) {
		s = water(o + d * t);
		if (s < 0.006) { hit = true; break; }
		t += max(s * 0.7, 0.012);
	}
	if (!hit) return vec4(boxColour.rgb * boxColour.w * 0.10 * exp(-max(s, 0.0) * 9.0), 0.0);
	vec3 p = o + d * t;
	const vec2 e = vec2(0.02, -0.02);
	vec3 g = e.xyy * water(p + e.xyy) + e.yyx * water(p + e.yyx) + e.yxy * water(p + e.yxy) + e.xxx * water(p + e.xxx);
	vec3 m = dot(g, g) > 1e-12 ? normalize(g) : vec3(0.0, 0.0, 1.0);
	vec3 tint = boxColour.rgb, light = tint * boxColour.w, in_ = refract(d, m, 1.0 / 1.33);
	float facing = clamp(-dot(d, m), 0.0, 1.0), strike = strikeNow(), low = boxCentre.y - boxHalf.y, phase = boxExtra.y;
	vec2 at = gl_FragCoord.xy / misc.yz;
	vec3 c = textureLod(behind, clamp(at - m.xy * vec2(0.022, 0.030), vec2(0.002), vec2(0.998)), 0.0).rgb * mix(vec3(0.80), tint + 0.30, 0.45) * 1.45;
	// nets of light and bubbles, met on the way through
	float inside = 0.0;
	for (int i = 0; i < 9; i++) {
		vec3 q = p + in_ * (0.04 + 0.075 * float(i));
		float deep = -water(q);
		if (deep < 0.0) break;
		vec3 k = vec3(q.x * 0.42 + phase * 3.0, (q.y - low) * 0.26 + time() * 0.11, q.z * 0.42);
		vec4 a = noise(k + (noise(k * 0.7 + vec3(0.0, time() * 0.05, 0.0)).rga - 0.5) * 0.30);
		float net = pow(1.0 - abs(2.0 * a.r - 1.0), 7.0) + 0.7 * pow(1.0 - abs(2.0 * noise(k * 1.8 - vec3(0.0, time() * 0.07, 0.1)).a - 1.0), 9.0);
		inside += net * exp(-float(i) * 0.12);
		c += light * 0.010 * (0.3 + deep * 2.0);
		// a bubble a cell, rising as its size tells
		vec2 b = vec2((q.x - boxCentre.x) * 3.6, (q.y - low) * 3.6 - time() * 2.6), id = floor(b);
		float h = hash(id + phase * 57.0);
		if (h > 0.62) {
			float r = 0.10 + 0.22 * fract(h * 17.0);
			float l = length(vec3(fract(b) - 0.5 - 0.2 * vec2(sin(time() * 3.0 + h * 30.0), 0.0), (q.z - boxCentre.z) * 3.6 - (fract(h * 91.0) - 0.5)));
			c += (tint * 0.6 + 0.4) * boxColour.w * smoothstep(0.07, 0.0, abs(l - r)) * 0.55;
		}
	}
	c += (light * 0.95 + vec3(0.05) * boxColour.w) * inside * (0.40 + 1.1 * strike);
	// the skin: the lamp and the room on it, its rim, the foam where it breaks
	vec3 r = reflect(d, m);
	float f = 0.02 + 0.98 * pow(1.0 - facing, 5.0);
	c = mix(c, room(r) * 0.9 + light * 0.35, min(f * 1.3, 1.0));
	c += (light * 1.5 + vec3(0.05 * boxColour.w)) * pow(1.0 - facing, 2.6);
	c += vec3(1.5, 1.6, 1.7) * pow(clamp(dot(r, normalize(vec3(-0.35, 0.80, 0.50))), 0.0, 1.0), 90.0) * (0.5 + boxColour.w);
	float foam = smoothstep(0.55, 0.80, noise(vec3(p.x * 0.9, p.y * 0.9 - time() * 0.25, phase)).b + 0.25 * strike) * (smoothstep(0.5, 0.0, p.y - low) + smoothstep(-0.8, 0.1, p.y - boxCentre.y - boxHalf.y));
	c += (vec3(0.22) + tint * 0.5) * foam * boxColour.w * 0.7;
	return vec4(c, look.y > 0.5 ? clamp(0.45 + 0.55 * pow(1.0 - facing, 1.5) + inside * 0.3, 0.0, 1.0) : 1.0);
}

// --- Nature: a stem where the light climbs like sap, two tendrils round it, leaves on both sides, a flower at its foot.
// Three plants, each note its own: ivy, a fern with long and close leaves, a round-leaved one.
int species() { return int(fract(boxExtra.y * 7.31) * 3.0); }
float leafEdge(float a) { int k = species(); return (k == 1 ? 0.085 : k == 2 ? 0.235 : 0.175) * pow(max(sin(3.14159 * pow(clamp(a, 0.0, 1.0), k == 2 ? 1.15 : 0.75)), 0.0), k == 2 ? 0.6 : 0.8); }
vec4 plant(vec3 p, out vec3 where_) // the distance, and what: 0 sap, 1 tendril, 2 leaf, 3 flower
{
	float low = boxCentre.y - boxHalf.y, high = boxCentre.y + boxHalf.y, phase = boxExtra.y, v = p.y - low;
	vec3 q = vec3(p.x - boxCentre.x, v, p.z - boxCentre.z);
	float along = clamp(v, 0.0, 2.0 * boxHalf.y + 0.15), past = v - along;
	vec2 sway = vec2(sin(along * 1.1 + time() * 1.1 + phase * 6.28), cos(along * 0.9 + time() * 0.8 + phase * 3.0)) * vec2(0.10, 0.06) * smoothstep(0.0, 1.5, along);
	vec2 s = q.xz - sway;
	where_ = vec3(0.0);
	float sap = length(vec3(s, past)) - 0.055 - 0.02 * sin(along * 5.0 - time() * 5.0);
	vec4 best = vec4(sap, 0.0, 0.0, 0.0);
	float round_ = 0.23 + 0.05 * sin(along * 1.7 + phase * 9.0);
	for (int i = 0; i < 2; i++) {
		float a = along * (i == 0 ? 3.1 : -2.4) + phase * 6.28 + float(i) * 3.14 + 0.25 * sin(time() * 0.9 + along);
		float l = length(vec3(s - round_ * vec2(cos(a), sin(a)), past)) * 0.8 - 0.030 * (1.0 - 0.5 * smoothstep(high - 0.6, high, p.y));
		if (l < best.x) best = vec4(l, 1.0, 0.0, 0.0);
	}
	// the leaves: the two nearest cells along the stem
	int kind = species();
	float every = kind == 1 ? 0.36 : kind == 2 ? 0.62 : 0.74;
	float c0 = floor(v / every);
	for (int i = 0; i < 2; i++) {
		float id = c0 + float(i), y = (id + 0.30) * every;
		if (y < 0.25 || y > 2.0 * boxHalf.y - 0.05) continue;
		float side = mod(id, 2.0) < 0.5 ? 1.0 : -1.0, h = hash(vec2(id, phase * 37.0));
		vec3 l = vec3((s.x) * side, v - y, s.y);
		l.xz *= turn((h - 0.5) * 1.6);
		l.xy *= turn(-0.55 - 0.35 * h - 0.18 * sin(time() * (1.3 + h) + id * 1.7)); // (it breathes in the wind)
		float size = (0.44 + 0.34 * h) * (kind == 2 ? 0.78 : 1.0), a = l.x / size, bend = l.z + 0.16 * a * a - 0.05;
		float e = abs(l.y) - leafEdge(a) * size / 0.55;
		float dist = length(vec3(max(vec2(e, max(-l.x, l.x - size)), 0.0), max(abs(bend) - 0.012, 0.0))) * 0.75;
		if (dist < best.x) { best = vec4(dist, 2.0, a, h); where_ = vec3(l.y / size, bend, side); }
	}
	// the flower, opening as it nears the keys
	float open = clamp(1.25 - (low - 0.35) * 0.06, 0.45, 1.0) + 0.25 * strikeNow();
	vec3 f = vec3(q.x, v - 0.16, q.z - 0.20);
	f.yz *= turn(0.25);
	float r = length(f.xy), a = atan(f.y, f.x) + 0.35 * sin(time() * 0.7 + phase * 6.28);
	float petal = (0.44 + 0.05 * sin(phase * 40.0)) * open * (kind == 1 ? 0.40 + 0.60 * abs(cos(4.0 * a)) : kind == 2 ? 0.74 + 0.26 * abs(cos(3.0 * a)) : 0.62 + 0.38 * abs(cos(2.5 * a)));
	float cup = f.z - 0.35 * r * r + 0.03 * cos(5.0 * a);
	float dist = length(vec2(max(r - petal, 0.0), max(abs(cup) - 0.014, 0.0))) * 0.6;
	if (dist < best.x) { best = vec4(dist, 3.0, r / max(petal, 0.01), a); }
	return best;
}
vec4 growth(vec3 o, vec3 d, float far)
{
	float t = 0.0, near = 1e3;
	vec4 s = vec4(1.0);
	vec3 at = vec3(0.0), here;
	bool hit = false;
	for (int i = 0; i < 44 && t < far; i++) {
		s = plant(o + d * t, at);
		near = min(near, s.x + (s.y < 0.5 ? 0.0 : 0.10));
		if (s.x < 0.006) { hit = true; break; }
		t += max(s.x * 0.85, 0.008);
	}
	vec3 tint = boxColour.rgb, light = tint * boxColour.w;
	float strike = strikeNow();
	vec3 glow = light * (0.10 + 0.35 * strike) * exp(-near * 7.0) * walls(o + d * far * 0.5);
	if (!hit) return vec4(glow, 0.0);
	vec3 p = o + d * t;
	const vec2 e = vec2(0.012, -0.012);
	vec3 g = e.xyy * plant(p + e.xyy, here).x + e.yyx * plant(p + e.yyx, here).x + e.yxy * plant(p + e.yxy, here).x + e.xxx * plant(p + e.xxx, here).x;
	vec3 m = dot(g, g) > 1e-12 ? normalize(g) : -d;
	float lamp = 0.25 + 0.75 * clamp(dot(m, normalize(vec3(-0.3, 0.8, 0.55))), 0.0, 1.0), shine = pow(clamp(dot(reflect(d, m), normalize(vec3(-0.3, 0.8, 0.5))), 0.0, 1.0), 24.0);
	float fromSap = exp(-length(p.xz - boxCentre.xz) * 3.2), rim = pow(1.0 - abs(dot(d, m)), 3.0);
	vec3 green = mix(vec3(0.05, 0.30, 0.06), vec3(0.20, 0.42, 0.05), s.w), c;
	if (s.y < 0.5) {
		float climb = 0.5 + 0.5 * sin((p.y - boxCentre.y) * 3.0 - time() * 6.0);
		c = (light * 2.1 + vec3(boxColour.w) * 0.22) * (0.35 + 1.0 * climb * climb + strike);
	} else if (s.y < 1.5) {
		c = vec3(0.10, 0.20, 0.05) * lamp * 0.7 + light * (0.45 * fromSap + 0.5 * rim);
	} else if (s.y < 2.5) {
		float a = s.z, side = abs(at.x), veins = smoothstep(0.020, 0.0, side) * 0.6 + smoothstep(0.10, 0.0, abs(fract(a * 6.0 - side * 9.0) - 0.5)) * 0.35;
		c = green * (0.55 * lamp + 0.10) + shine * 0.35;
		c += (green * 2.3 + tint * 0.40) * boxColour.w * (0.16 + 1.15 * fromSap) * (0.65 + 0.7 * veins);
		c += light * rim * 0.4;
	} else {
		float r = s.z;
		c = (tint * 0.85 + 0.12) * (0.45 * lamp + 0.15) + shine * 0.3;
		c += mix(light * 1.9 + vec3(0.35) * boxColour.w, light * 0.8, smoothstep(0.1, 0.9, r)) * (0.7 + 0.5 * abs(cos(2.5 * s.w))) * (0.8 + 1.4 * strike);
		c += vec3(1.6, 1.15, 0.35) * boxColour.w * smoothstep(0.30, 0.12, r) * 1.5;
	}
	return vec4(c + glow, 1.0);
}

// --- Storm: a column of cloud, dark, lit from the inside by the lightning that wanders down it.
float bolt(float v, float seed) // how far aside the lightning passes at a height: a broken line, not a wave
{
	return (noise(vec3(v * 0.09, seed, 0.31)).r - 0.5) * 1.25 + (noise(vec3(v * 0.27, seed, 0.67)).a - 0.5) * 0.75 + (abs(fract(v * 1.9 + seed * 7.0) - 0.5) - 0.25) * 0.22 + (abs(fract(v * 5.3 + seed * 3.0) - 0.5) - 0.25) * 0.09;
}
vec4 storm(vec3 o, vec3 d, float far, float step_, float t0)
{
	float torn = shreds(o + d * 0.5 * (t0 + far));
	float low = boxCentre.y - boxHalf.y, high = boxCentre.y + boxHalf.y, w = boxHalf.x, phase = boxExtra.y, strike = strikeNow();
	vec3 tint = boxColour.rgb, sum = vec3(0.0);
	float veil = 1.0;
	// two strokes, each living a moment, then elsewhere
	float seed[2], force[2];
	for (int k = 0; k < 2; k++) {
		float beat = time() * (k == 0 ? 3.1 : 4.3) + phase * 31.0 + float(k) * 7.7, h = hash(vec2(floor(beat), phase * 53.0 + float(k)));
		seed[k] = h * 13.0;
		force[k] = (0.35 + 1.5 * h * h) * (exp(-fract(beat) * 3.0) * (0.6 + 0.4 * sin(fract(beat) * 55.0)) + 0.22) * (1.0 + 2.2 * strike);
	}
	for (float t = t0; t < far; t += step_) {
		vec3 p = o + d * t;
		float v = p.y - low, x = p.x - boxCentre.x, z = p.z - boxCentre.z;
		float ends = smoothstep(-0.45, 0.10, v) * smoothstep(0.65, -0.05, p.y - high) * torn;
		vec3 s = vec3(p.x * 0.30 + phase * 5.0, p.y * 0.24 - time() * 0.045, z * 0.30 + time() * 0.05);
		vec4 a = noise(s * 0.9), b = noise(s * 2.3 + (a.rga - 0.5) * 0.35);
		float r = length(vec2(x, z * 1.2)) / (w * 1.42);
		float dense = clamp((1.0 - r * r) * 0.95 + (a.g - 0.5) * 2.3 + (b.a - 0.5) * 1.9 - 0.10, 0.0, 1.0) * ends;
		dense *= smoothstep(w + kSwell.x, w + kSwell.x * 0.4, abs(x));
		vec3 light = vec3(0.0);
		float core = 0.0;
		for (int k = 0; k < 2; k++) {
			float at = bolt(v + (k == 0 ? 0.0 : 9.0), seed[k]) * w * 1.35;
			float far2 = sq(x - at) + sq(z * 0.8);
			light += (tint * 1.1 + 0.10) * force[k] * 0.026 / (far2 + 0.020);
			core += force[k] * 0.0024 / (far2 + 0.0006);
		}
		vec3 cloud_ = vec3(0.030, 0.036, 0.052) * (0.4 + 0.9 * clamp(b.g * 1.4 + 0.25 * v / max(boxHalf.y, 0.5), 0.0, 1.5)) + tint * (0.015 + 0.14 * b.g * b.g) * boxColour.w;
		sum += (cloud_ + light * boxColour.w * 0.75) * dense * veil * step_ * 6.0;
		sum += (tint * 0.8 + 0.55) * core * ends * (0.35 + 0.65 * veil) * step_ * boxColour.w * 3.0;
		veil *= exp(-dense * step_ * 4.6);
	}
	return vec4(sum, 1.0 - veil);
}

// --- Ice: a crystal with six faces, its points cut, smaller ones grown on its sides, cracks that catch the light inside.
float six(vec2 p, float r) { p = abs(p); return max(p.x * 0.8660254 + p.y * 0.5, p.y) - r; }
float needle(vec3 q, float r, float h, float tip) // along y, from -h to h
{
	float s = six(q.xz, r);
	return max(s, dot(vec2(s + r, abs(q.y) - h), vec2(tip, 1.0) / length(vec2(tip, 1.0))));
}
float ice(vec3 p)
{
	float low = boxCentre.y - boxHalf.y, phase = boxExtra.y, v = p.y - low;
	vec3 q = p - boxCentre.xyz;
	vec3 m = q;
	m.xz *= turn(phase * 6.28 + 0.2 * sin(v * 0.7 + phase * 20.0));
	float s = needle(m, boxHalf.x * (0.74 + 0.10 * sin(v * 1.3 + phase * 9.0)), boxHalf.y + 0.22, 1.5);
	const float every = 0.66;
	float c0 = floor(v / every);
	for (int i = -1; i < 2; i++) {
		float id = c0 + float(i), h = hash(vec2(id, phase * 61.0)), y = (id + 0.5) * every;
		if (y < 0.20 || y > 2.0 * boxHalf.y - 0.10 || h < 0.18) continue;
		vec3 l = vec3(q.x, v - y, q.z);
		l.xz *= turn(h * 41.0);
		l.x -= boxHalf.x * 0.55;
		l.xy *= turn(-0.75 - 0.5 * fract(h * 17.0));
		s = min(s, needle(l, 0.095 + 0.075 * fract(h * 7.0), 0.40 + 0.26 * fract(h * 29.0), 3.2));
	}
	return s;
}
vec4 crystal(vec3 o, vec3 d, float far)
{
	float t = 0.0, s = 1.0, near = 1e3;
	bool hit = false;
	for (int i = 0; i < 34 && t < far; i++) {
		s = ice(o + d * t);
		near = min(near, s);
		if (s < 0.005) { hit = true; break; }
		t += max(s * 0.8, 0.010);
	}
	vec3 tint = boxColour.rgb, light = tint * boxColour.w;
	float strike = strikeNow(), phase = boxExtra.y;
	vec3 glow = light * (0.16 + 0.5 * strike) * exp(-max(near, 0.0) * 8.0) * walls(o + d * far * 0.5);
	if (!hit) return vec4(glow, 0.0);
	vec3 p = o + d * t;
	const vec2 e = vec2(0.008, -0.008);
	vec3 g = e.xyy * ice(p + e.xyy) + e.yyx * ice(p + e.yyx) + e.yxy * ice(p + e.yxy) + e.xxx * ice(p + e.xxx);
	vec3 m = dot(g, g) > 1e-14 ? normalize(g) : -d;
	m = normalize(m + (noise(p * 0.8).rag - 0.5) * 0.12);
	float facing = clamp(-dot(d, m), 0.0, 1.0);
	vec3 in_ = refract(d, m, 1.0 / 1.31), r = reflect(d, m);
	vec2 at = gl_FragCoord.xy / misc.yz;
	vec3 c = textureLod(behind, clamp(at - m.xy * vec2(0.035, 0.045), vec2(0.002), vec2(0.998)), 0.0).rgb * vec3(0.72, 0.85, 0.95);
	// the cracks: thin sheets where two clouds are even, met on the way through
	float cracks = 0.0, milk = 0.0;
	for (int i = 0; i < 8; i++) {
		vec3 q = p + in_ * (0.03 + 0.07 * float(i));
		if (ice(q) > 0.0) break;
		vec4 a = noise(vec3(q.x * 0.55 + phase, q.y * 0.30, q.z * 0.55 + phase * 3.0));
		cracks += pow(max(1.0 - abs(a.r - a.a) * 2.0, 0.0), 26.0) + 0.6 * smoothstep(0.80, 0.95, a.b);
		milk += smoothstep(0.45, 0.75, a.g) * 0.12;
	}
	float pulse_ = 0.65 + 0.35 * sin((p.y - boxCentre.y) * 1.6 - time() * 1.8 + phase * 9.0);
	c += light * (0.16 + 0.55 * milk) * pulse_ + (light * 1.0 + vec3(0.10, 0.14, 0.17) * boxColour.w) * cracks * (0.22 + 0.6 * strike);
	float f = 0.03 + 0.97 * pow(1.0 - facing, 4.0);
	c = mix(c, room(r) * 1.1 + light * 0.5 + vec3(0.02, 0.035, 0.05), min(f * 1.5, 1.0));
	// each face takes the lamp or not: that is what tells a crystal from a drop
	c += (vec3(0.30, 0.42, 0.52) * 0.5 + light * 0.9) * pow(clamp(dot(m, normalize(vec3(-0.45, 0.65, 0.6))), 0.0, 1.0), 3.0) * 0.55;
	c += vec3(1.5, 1.75, 2.0) * pow(clamp(dot(r, normalize(vec3(-0.35, 0.80, 0.50))), 0.0, 1.0), 60.0) * (0.4 + boxColour.w);
	float frost = smoothstep(0.42, 0.66, noise(p * vec3(1.3, 0.9, 1.3)).g + 0.22 * smoothstep(0.7, 0.0, p.y - boxCentre.y + boxHalf.y));
	c = mix(c, vec3(0.30, 0.37, 0.43) * (0.35 + 0.65 * max(m.y, 0.0)) + light * 0.65, frost * 0.42);
	vec2 cell = p.xy * 8.0, id = floor(cell), away = abs(fract(cell) - 0.5);
	float h = hash(id + phase * 7.0);
	c += (vec3(1.0) + tint) * step(0.86, h) * exp(-(away.x + away.y) * 9.0 - 60.0 * away.x * away.y) * pow(0.5 + 0.5 * sin(time() * (2.0 + 4.0 * h) + h * 90.0), 10.0) * 3.5 * boxColour.w;
	return vec4(c + glow, look.y > 0.5 ? clamp(0.40 + 0.6 * pow(1.0 - facing, 1.4) + 0.25 * cracks + 0.4 * frost, 0.0, 1.0) : 1.0);
}

// --- Gold: molten metal, heavy, its folds running down; it takes the lamps of a studio, and glows where it is hottest.
float metal(vec3 p)
{
	float low = boxCentre.y - boxHalf.y, high = boxCentre.y + boxHalf.y, phase = boxExtra.y, v = p.y - low;
	vec3 q = p - boxCentre.xyz;
	float calm = smoothstep(0.0, 1.0, v);
	q.x += 0.06 * sin(p.y * 1.3 + time() * 0.9 + phase * 6.28) * calm;
	float swell_ = 0.10 * sin(v * 2.3 + time() * 1.7 + phase * 17.0) + 0.07 * sin(v * 4.1 + time() * 2.6 + phase * 5.0);
	float w = boxHalf.x * (0.80 + swell_ + 0.22 * exp(-sq((v - 0.28) / 0.30))) * (1.0 - 0.5 * smoothstep(-0.7, 0.3, p.y - high));
	float hy = boxHalf.y + 0.10, s = roundedBox(q, vec3(w, hy, 0.26 * w / boxHalf.x), min(0.98 * min(w, 0.26 * w / boxHalf.x), hy));
	vec4 a = noise(vec3(p.x * 0.33 + phase, p.y * 0.13 + time() * 0.10, p.z * 0.33));
	return s - (a.r - 0.5) * 0.30;
}
vec3 studio(vec3 r) // two long lamps, a horizon: what makes metal look like metal
{
	float side = smoothstep(0.32, 0.55, r.x) * smoothstep(0.98, 0.80, r.x) + 0.55 * smoothstep(-0.30, -0.50, r.x) * smoothstep(-0.95, -0.75, r.x);
	return vec3(0.020, 0.018, 0.022) + vec3(0.32, 0.30, 0.27) * smoothstep(-0.15, 0.75, r.y) + vec3(1.9, 1.8, 1.65) * side * (0.35 + 0.65 * smoothstep(-0.8, 0.5, r.y));
}
vec4 molten(vec3 o, vec3 d, float far)
{
	float t = 0.0, s = 1.0, near = 1e3;
	bool hit = false;
	for (int i = 0; i < 28 && t < far; i++) {
		s = metal(o + d * t);
		near = min(near, s);
		if (s < 0.006) { hit = true; break; }
		t += max(s * 0.75, 0.012);
	}
	vec3 tint = boxColour.rgb, light = tint * boxColour.w;
	float strike = strikeNow(), phase = boxExtra.y;
	vec3 glow = light * (0.14 + 0.5 * strike) * exp(-max(near, 0.0) * 8.0) * walls(o + d * far * 0.5);
	if (!hit) return vec4(glow, 0.0);
	vec3 p = o + d * t;
	const vec2 e = vec2(0.02, -0.02);
	vec3 g = e.xyy * metal(p + e.xyy) + e.yyx * metal(p + e.yyx) + e.yxy * metal(p + e.yxy) + e.xxx * metal(p + e.xxx);
	vec3 m = dot(g, g) > 1e-12 ? normalize(g) : -d;
	float ripple = noise(vec3(p.x * 0.9 + phase, p.y * 0.5 + time() * 0.16, p.z)).g;
	m = normalize(m + vec3(ripple - 0.5, noise(vec3(p.y * 0.5 + time() * 0.16, p.x * 0.9, phase)).a - 0.5, 0.0) * 0.55);
	float facing = clamp(-dot(d, m), 0.0, 1.0);
	vec3 r = reflect(d, m), metal_ = mix(vec3(1.0, 0.62, 0.20), vec3(0.30) + tint * 0.95, 0.30);
	vec3 c = studio(r) * mix(metal_, vec3(1.0, 0.93, 0.80), pow(1.0 - facing, 5.0));
	c += metal_ * vec3(0.050, 0.038, 0.022) * (0.3 + facing);
	// the hands' colour: on the rims, and in the seams where it is still liquid
	float seam = pow(1.0 - abs(2.0 * noise(vec3(p.x * 0.5 + phase * 2.0, p.y * 0.30 + time() * 0.12, p.z * 0.5)).r - 1.0), 14.0);
	c += light * (1.3 * pow(1.0 - facing, 2.0) + seam * (0.9 + 2.6 * strike));
	c += (vec3(1.0, 0.45, 0.10) * 0.35 + light * 0.6) * strike;
	return vec4(c + glow, 1.0);
}

// --- Neon: a tube of glass, and in it a liquid that shines, two colours that never mix, rising in slow drops.
vec4 neon(vec3 o, vec3 d, float far, float step_, float t0)
{
	float low = boxCentre.y - boxHalf.y, w = boxHalf.x, phase = boxExtra.y, strike = strikeNow();
	vec3 tint = boxColour.rgb, other = mix(tint.gbr, tint.brg, step(0.5, phase)) * 0.75 + tint * 0.35 + vec3(0.10, 0.0, 0.14);
	vec3 sum = vec3(0.0);
	float near = 1e3, veil = 1.0;
	vec3 h = vec3(w * 0.96, boxHalf.y + 0.02, 0.27);
	float r = min(0.265, min(h.y, h.x) * 0.98);
	for (float t = t0; t < far; t += step_) {
		vec3 q = o + d * t - boxCentre.xyz;
		float s = roundedBox(q, h, r), v = q.y + boxHalf.y;
		near = min(near, s);
		if (s > -0.035) continue;
		// drops going up and down, that join when they meet
		float field = 0.0;
		for (int k = 0; k < 2; k++) {
			float way = k == 0 ? 1.0 : -0.7, y = v * 0.95 - time() * 0.75 * way + phase * 9.0 + float(k) * 0.5, c0 = floor(y);
			for (int j = 0; j < 2; j++) {
				float id = c0 + float(j), a = hash(vec2(id, phase * 19.0 + float(k)));
				vec3 b = vec3(q.x - (a - 0.5) * w * 1.1 - 0.05 * sin(time() * 1.7 + a * 20.0), (y - id - 0.25 - 0.4 * fract(a * 13.0) + (j == 0 ? 0.0 : 0.0)) / 0.95, q.z - (fract(a * 7.0) - 0.5) * 0.12);
				field += (0.030 + 0.045 * fract(a * 31.0)) / (dot(b, b) + 0.012);
			}
		}
		float in_ = smoothstep(0.75, 1.15, field), skin = exp(-sq((field - 0.95) / 0.20));
		vec3 c = mix(other * 0.10, tint * 1.25 + 0.04, in_) + (tint * 0.8 + other * 0.5 + 0.18) * skin * 0.55;
		sum += c * step_ * boxColour.w * (3.9 + 4.0 * strike) * veil;
		veil *= exp(-step_ * 1.5);
	}
	// the glass around: a bright line at its edge, the glow of the whole in the air
	vec2 q2 = (world + d * far * 0.5).xy - boxCentre.xy;
	float edge = roundedBox(vec3(q2, 0.0), vec3(h.xy, 1.0), r);
	sum += (tint * 1.6 + 0.45) * boxColour.w * (exp(-sq((edge + 0.015) / 0.016)) * 1.5 + 0.35 * exp(-abs(edge) * 14.0)) * (0.92 + 0.08 * sin(time() * 47.0 + phase * 60.0));
	sum += tint * boxColour.w * 0.12 * exp(-max(edge, 0.0) * 6.0);
	sum += vec3(0.8) * smoothstep(0.035, 0.0, abs(q2.x + w * 0.52)) * smoothstep(h.y, h.y - 0.5, abs(q2.y)) * 0.35 * boxColour.w;
	return vec4(sum, near < 0.0 ? 0.88 : 0.0);
}

// --- Blossom: a branch of cherry tree, dark and knotted, the light running under its bark, flowers all along it.
float bloomAt(vec3 f, float size, float turned, out float r)
{
	float l = length(f.xy), a = atan(f.y, f.x) + turned, lobe = abs(cos(2.5 * a));
	float petal = size * (0.52 + 0.48 * pow(lobe, 0.55) - 0.13 * smoothstep(0.93, 1.0, lobe));
	r = l / petal;
	float cup = f.z - 0.55 * l * l / size + 0.05 * size * lobe;
	return length(vec2(max(l - petal, 0.0), max(abs(cup) - 0.012, 0.0))) * 0.62;
}
vec4 branch(vec3 p) // the distance; what: 0 wood, 1 flower, 2 bud; how far from its heart; which
{
	float low = boxCentre.y - boxHalf.y, phase = boxExtra.y, v = p.y - low, top = 2.0 * boxHalf.y;
	vec3 q = vec3(p.x - boxCentre.x, v, p.z - boxCentre.z);
	float along = clamp(v, -0.05, top + 0.10), past = v - along;
	vec2 way = vec2(sin(along * 1.25 + phase * 6.28) * 0.11 + sin(along * 3.1 + phase * 11.0) * 0.045, cos(along * 1.6 + phase * 4.0) * 0.07);
	float thick = (0.078 + 0.030 * noise(vec3(along * 0.22, phase, 0.2)).r + 0.03 * exp(-sq((fract(along * 0.9 + phase) - 0.5) / 0.09))) * (1.0 - 0.45 * clamp(along / max(top, 0.1), 0.0, 1.0));
	vec4 best = vec4((length(vec3(q.xz - way, past)) - thick) * 0.85, 0.0, 0.0, 0.0);
	const float every = 0.40;
	float c0 = floor(v / every), r;
	for (int i = -1; i < 2; i++) {
		float id = c0 + float(i), h = hash(vec2(id, phase * 43.0)), y = (id + 0.5) * every;
		if (y < 0.02 || y > top + 0.02 || h < 0.10) continue;
		float a = 1.571 + (mod(id, 2.0) < 0.5 ? 1.0 : -1.0) * (0.35 + 1.0 * fract(h * 7.0)), sway = 0.05 * sin(time() * (0.9 + h) + id);
		vec3 f = vec3(q.x - way.x - (0.13 + 0.10 * fract(h * 3.0)) * cos(a) - sway, v - y - 0.10 * (fract(h * 23.0) - 0.5), q.z - way.y - 0.15 * sin(a) - 0.03);
		bool bud = h > 0.86;
		if (bud) {
			float s = (length(f * vec3(1.0, 0.75, 1.0)) - 0.075) * 0.8;
			if (s < best.x) best = vec4(s, 2.0, 0.0, h);
		} else {
			f.xz *= turn((a - 1.571) * -0.55);
			f.yz *= turn(0.35 * (fract(h * 51.0) - 0.4));
			float s = bloomAt(f, (0.21 + 0.10 * fract(h * 11.0)) * (1.0 + 0.10 * strikeNow()), h * 40.0 + 0.15 * sin(time() * 0.7 + id), r);
			if (s < best.x) best = vec4(s, 1.0, r, h);
		}
	}
	return best;
}
vec4 cherry(vec3 o, vec3 d, float far)
{
	float t = 0.0, near = 1e3;
	vec4 s = vec4(1.0);
	bool hit = false;
	for (int i = 0; i < 42 && t < far; i++) {
		s = branch(o + d * t);
		near = min(near, s.x);
		if (s.x < 0.005) { hit = true; break; }
		t += max(s.x * 0.9, 0.008);
	}
	vec3 tint = boxColour.rgb, light = tint * boxColour.w;
	float strike = strikeNow();
	vec3 glow = light * (0.20 + 0.45 * strike) * exp(-near * 6.0) * walls(o + d * far * 0.5);
	if (!hit) return vec4(glow, 0.0);
	vec3 p = o + d * t;
	const vec2 e = vec2(0.010, -0.010);
	vec3 g = e.xyy * branch(p + e.xyy).x + e.yyx * branch(p + e.yyx).x + e.yxy * branch(p + e.yxy).x + e.xxx * branch(p + e.xxx).x;
	vec3 m = dot(g, g) > 1e-13 ? normalize(g) : -d;
	if (s.y > 0.5 && dot(m, d) > 0.0) m = -m;
	float lamp = 0.30 + 0.70 * clamp(dot(m, normalize(vec3(-0.3, 0.75, 0.6))), 0.0, 1.0), rim = pow(1.0 - abs(dot(d, m)), 3.0);
	vec3 pink = mix(vec3(0.92, 0.42, 0.55), vec3(0.95, 0.72, 0.78), fract(s.w * 9.0)), c;
	if (s.y < 0.5) {
		float bark = noise(vec3(p.x * 1.4, p.y * 0.35, p.z * 1.4)).g, crack = pow(1.0 - abs(2.0 * noise(vec3(p.x * 0.9, p.y * 0.30 - time() * 0.02, p.z * 0.9 + boxExtra.y)).r - 1.0), 7.0);
		c = vec3(0.050, 0.026, 0.020) * (0.35 + 1.5 * bark) * lamp + (light * 1.9 + vec3(0.12) * boxColour.w) * crack * (0.55 + 0.45 * sin(p.y * 2.2 - time() * 4.0) + 1.8 * strike) + light * rim * 0.8;
	} else if (s.y < 1.5) {
		float r = clamp(s.z, 0.0, 1.0);
		vec3 petal = mix(pink * vec3(0.95, 0.50, 0.62), pink * 1.05 + 0.03, smoothstep(0.05, 0.75, r));
		petal = mix(petal, tint * 0.75 + 0.22, 0.34);
		c = petal * (0.40 * lamp + 0.10) + petal * boxColour.w * (0.42 + 0.35 * r + 1.0 * strike) + light * (0.25 * rim + 0.18 * r);
		c += vec3(1.5, 0.75, 0.25) * boxColour.w * (smoothstep(0.16, 0.06, r) + 0.7 * smoothstep(0.05, 0.0, abs(r - 0.34)) * step(0.55, abs(sin(atan(p.y, p.x) * 23.0))));
	} else {
		c = pink * vec3(0.9, 0.35, 0.50) * (0.5 * lamp + 0.45 * boxColour.w) + light * rim;
	}
	return vec4(c + glow, 1.0);
}

void main()
{
	vec3 d = normalize(world - eye.xyz), low = boxCentre.xyz - boxHalf.xyz - kSwell, high = boxCentre.xyz + boxHalf.xyz + kSwell;
	// out of the box: the nearest of the far faces
	vec3 inv = 1.0 / mix(d, vec3(1e-5), lessThan(abs(d), vec3(1e-5))), a = (low - world) * inv, b = (high - world) * inv, m = max(a, b);
	float far = max(min(m.x, min(m.y, m.z)), 0.0);
	float grain = fract(52.9829189 * fract(dot(gl_FragCoord.xy + 5.588 * fract(misc.x * 7.3) * 8.0, vec2(0.06711056, 0.00583715))));
	int kind = int(mood.x + 0.5);
	vec2 here = world.xy + d.xy * far * 0.5;
	vec4 lit = airAt(airLit, here);
	vec3 w = world - vec3(clamp(airAt(air, here).x * 0.40, -0.26, 0.26) * smoothstep(0.3, 1.8, here.y - kStrikeLine), 0.0, 0.0); // (its foot stays on its key)
	if (kind == 1) colour = body(w, d, far);
	else if (kind == 2) { float s = max(far / 18.0, 0.035); colour = fire(w, d, far, s, s * grain); }
	else if (kind == 3) colour = growth(w, d, far);
	else if (kind == 4) { float s = max(far / 16.0, 0.04); colour = cosmos(w, d, far, s, s * grain); }
	else if (kind == 5) { float s = max(far / 16.0, 0.04); colour = storm(w, d, far, s, s * grain); }
	else if (kind == 6) colour = crystal(w, d, far);
	else if (kind == 7) colour = molten(w, d, far);
	else if (kind == 8) { float s = max(far / 16.0, 0.035); colour = neon(w, d, far, s, s * grain); }
	else colour = cherry(w, d, far);
	colour.rgb *= 1.0 + 0.8 * min(lit.a, 1.5) * smoothstep(0.3, 1.8, here.y - kStrikeLine);
	// where it meets the keys' line it burns
	if (boxExtra.w > 0.5) {
		float x = world.x + d.x * far * 0.5 - boxCentre.x, y = world.y + d.y * far * 0.5 - 0.35;
		colour.rgb += (boxColour.rgb * boxColour.w + vec3(0.2 * boxColour.w)) * exp(-abs(y) * 4.0 - x * x * 9.0) * (0.10 + 1.0 * strikeNow());
	}
	colour *= appearing(world.y + d.y * far * 0.5);
}
