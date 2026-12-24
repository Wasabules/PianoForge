// SPDX-License-Identifier: AGPL-3.0-or-later
// A note of a drawn mood: what an animated film would paint there, flat, in the notes' plane, its tones cut in two or
// three as on a cel: a carp streamer in the wind, a string of lanterns, a comet, a wisp, a ribbon, an aura, a tube of
// light. It is measured in keys from its head (v), which leads: the lower end as it falls, the upper one as it rises. So
// it keeps its shape however long it is held, and what it has of its own (`own`) makes each another: how long its tail, of
// how many threads, how it comes undone.
in vec3 world;
in vec3 n;
flat in vec4 boxCentre, boxHalf, boxColour, boxExtra; // centre.w: its length in all (falling), -1 (rising); extra: since the strike (-1: to come), its phase, how hard, on the line (or minus how long ago it left it)
uniform sampler3D cloud;
uniform sampler2D air;    // the waves of the strikes, that shake it and light it as they pass
uniform sampler2D airLit;
out vec4 colour;

float time() { return misc.x; }
float onTwos() { return floor(misc.x * 12.0) / 12.0; } // drawn animation changes twelve times a second
vec4 noise(vec3 p) { return textureLod(cloud, p, 0.0); }
float strikeNow() { return boxExtra.x < 0.0 ? 0.0 : exp(-boxExtra.x / 0.30); }
float cut(float edge, float x, float soft) { return smoothstep(edge - soft, edge + soft, x); }
vec4 over(vec4 a, vec4 b) { return a + b * (1.0 - a.a); }
bool rises() { return boxCentre.w < 0.0; }
vec4 own(float k) { return fract(sin(vec4(1.0, 2.3, 3.7, 5.1) * (boxExtra.y * 91.7 + k * 17.3 + 1.0)) * 4375.85); }
// Whether its end is free: that of a note that rises holds to its key while it is held, then lets go.
float loose() { return !rises() ? 1.0 : boxExtra.w > 0.5 ? 0.0 : smoothstep(0.0, 0.45, -boxExtra.w); }
// What is left of a tail `v` from its head: whole, then in shreds over `reach`, torn by the air that it goes through.
float shreds(float x, float v, float top, float reach, float fine)
{
	float phase = boxExtra.y, left = (top - v) / max(min(reach, top * 0.8), 0.05);
	float n = noise(vec3(x * 0.40 * fine + phase * 7.0, v * 0.13 - time() * 0.16, phase * 3.0)).g * 0.62 + noise(vec3(x * 1.15 * fine + phase, v * 0.36 - time() * 0.42, phase + 0.4)).a * 0.38;
	return mix(1.0, smoothstep(-0.16, 0.20, left - (n - 0.18) * 1.7 * smoothstep(1.6, 0.4, left)), loose());
}

// --- Summer: a carp streamer, its mouth to the keys, swimming in the wind.
vec4 carp(float x, float v, float top, float w, float px)
{
	float phase = boxExtra.y, whole = max(top, 0.85), head = min(0.42, whole * 0.45), tail = min(0.70, whole * 0.35);
	float wave = v * (1.05 + 0.4 * own(0.0).x) - time() * (2.8 + 1.4 * own(0.0).y) + phase * 20.0, swims = smoothstep(0.0, 1.8, v) * mix(0.45, 1.0, loose());
	x -= sin(wave) * (0.10 + 0.09 * own(0.0).z) * swims;
	float s = x / (w * 1.12);
	float wide = v < head ? sqrt(max(1.0 - sq(1.0 - v / head) * 0.85, 0.0)) : mix(1.0, 0.55, smoothstep(head, whole - tail, v));
	wide = mix(wide, 1.10, smoothstep(whole - tail, whole, v));
	float end = whole - tail * (0.30 + 0.35 * own(2.0).x) * (1.0 - abs(s)) - 0.10 * sin(s * 5.0 + wave) * tail, e = px / w;
	float in_ = cut(0.0, wide - abs(s), e) * cut(0.0, v, px) * cut(0.0, end - v, px);
	if (in_ <= 0.0) return vec4(0.0);
	vec3 tint = boxColour.rgb, white = vec3(0.80, 0.78, 0.72);
	float light = 0.62 + 0.38 * step(-0.25, sin(wave + 0.9) + 0.6 * s); // the cloth's folds, two tones
	// scales: rows that overlap, each a white-rimmed arc
	float row = v / 0.24, r0 = floor(row);
	vec2 cell = vec2(fract(s * 1.6 + 0.5 * mod(r0, 2.0)) - 0.5, fract(row));
	float arc = length(cell * vec2(1.0, 0.85));
	vec3 c = mix(tint * 0.30 + 0.01, tint * 0.80 + 0.02, step(arc, 0.40));
	c = mix(c, tint * 0.35 + white * 0.55, cut(0.47, arc, 0.04) * cut(-0.56, -arc, 0.04));
	vec4 mine = own(1.0);
	if (mine.x < 0.30) c = mix(tint * 0.75 + 0.02, white * 0.95, step(0.55, fract(v * 1.1 + 0.18 * sin(s * 3.0 + mine.y * 6.0)))); // one of waves
	else if (mine.x < 0.52) c = mix(tint * 0.78 + 0.02, mix(white, vec3(0.95, 0.55, 0.12), mine.y), cut(0.52, noise(vec3(x * 0.32 + mine.z, v * 0.22, mine.w)).r, 0.012)); // one of patches, as the koi has
	float past = v - head * 1.35;
	c = mix(c, tint * 0.75 + 0.03, 1.0 - cut(0.0, past, px));
	c = mix(c, white, cut(0.06, -abs(past) + 0.12, px)); // its collar
	c = mix(c, mix(white, tint * 0.9, step(0.5, fract(s * 2.5))), cut(whole - tail * 0.75, v, px));
	vec2 eye = vec2(x, v - head * 0.72);
	float pupil = length(eye) / (w * 0.42);
	c = mix(c, white, 1.0 - cut(1.0, pupil, 0.08));
	c = mix(c, vec3(0.012), 1.0 - cut(0.55, pupil, 0.08));
	c = mix(c, tint * 0.10, cut(0.0, 0.10 - (wide - abs(s)), e) * 0.8); // the line around it
	return vec4(c * light * (0.78 + 0.50 * boxColour.w + 1.1 * strikeNow()), 1.0) * in_;
}

// --- Festival: paper lanterns on a string, a flame in each.
vec4 lantern(float x, float v, float top, float w, float px)
{
	// They hang from its upper end, which goes with it: so none changes as it is held. Only the lowest does, that swells as it
	// comes out of the key, or goes into it.
	float each = 1.15;
	if (!rises()) each = max(boxCentre.w, 0.30) / max(floor(boxCentre.w / 1.15 + 0.5), 1.0);
	float down = top - v, id = clamp(floor(down / each), 0.0, max(ceil(top / each - 0.02) - 1.0, 0.0)), room_ = min(top - id * each, each);
	float size = min(room_ / each, 1.0), y = id * each + 0.5 * room_ - down, phase = boxExtra.y, h = hash(vec2(id, phase * 31.0)), small = min(room_, 1.0);
	size = room_ < 0.30 && id > 0.5 ? size * smoothstep(0.02, 0.30, room_) : size;
	x -= (0.05 + 0.05 * loose()) * sin(time() * (1.5 + 0.5 * fract(h * 9.0)) + id * 1.3 + phase * 9.0) * small;
	float hy = 0.40 * each * size * (0.94 + 0.10 * fract(h * 3.0)), wx = w * 1.18 * smoothstep(0.0, 0.75, size) * (0.92 + 0.14 * fract(h * 7.0)), t = y / max(hy, 0.01);
	int shape = int(fract(h * 13.0) * 3.0); // long, round, or a barrel
	float wide = wx * (shape == 0 ? 0.82 * sqrt(max(1.0 - 0.45 * t * t * t * t, 0.0)) : shape == 1 ? sqrt(max(1.0 - 0.86 * t * t, 0.0)) : sqrt(max(1.0 - 0.72 * t * t * t * t, 0.0)));
	vec4 c = vec4(vec3(0.020, 0.012, 0.010), 1.0) * cut(0.0, 0.018 - abs(x), px) * step(0.0, v) * step(v, top); // the string
	float body = cut(0.0, wide - abs(x), px) * cut(0.0, hy - abs(y), px);
	vec3 tint = boxColour.rgb, paper = fract(h * 5.0) < 0.30 ? vec3(1.0, 0.66, 0.36) * 0.8 + tint * 0.3 : tint * 0.95 + vec3(0.10, 0.045, 0.01);
	float flame = exp(-(sq(x / max(wx, 0.01)) * 1.6 + sq(t + 0.15) * 1.3)) * (0.94 + 0.06 * sin(time() * 9.0 + h * 50.0));
	float rib = abs(fract((t + 0.18 * sq(x / max(wx, 0.01))) * 4.0) - 0.5) * 2.0;
	vec3 lit = paper * (0.26 + 1.25 * flame) * (0.72 + 0.28 * cut(0.22, rib, 0.12)) + vec3(1.0, 0.72, 0.35) * pow(flame, 3.0) * 0.55;
	vec2 on = vec2(x, y) / max(wx * 0.50, 0.01);
	float painted = fract(h * 29.0), mark = length(on), ink = painted < 0.30 ? cut(0.0, 0.16 - abs(mark - 0.80), 0.05) // a ring painted on it, a flower, waves, or nothing
	           : painted < 0.55 ? 1.0 - cut(0.62 + 0.28 * abs(cos(2.5 * atan(on.y, on.x))), mark, 0.05) : painted < 0.75 ? cut(0.0, 0.13 - abs(on.y + 0.25 * sin(on.x * 4.0) + 0.35) * step(abs(on.y), 0.9), 0.04) : 0.0;
	lit = mix(lit, vec3(0.05, 0.006, 0.004) + paper * 0.12, ink * 0.72 * smoothstep(0.5, 0.8, size));
	c = over(vec4(lit * boxColour.w * (0.95 + 1.6 * strikeNow()), 1.0) * body, c);
	float cap = cut(0.0, wx * 0.62 - abs(x), px) * cut(0.0, 0.085 * size - abs(abs(y) - hy), px) * step(0.08, size);
	c = over(vec4(vec3(0.030, 0.016, 0.010) + tint * 0.05 * boxColour.w, 1.0) * cap, c);
	c.rgb += (tint + vec3(0.08, 0.04, 0.0)) * boxColour.w * 0.13 * exp(-sq(x / (w * 1.2)) * 0.9) * smoothstep(-0.5, 0.3, v) * smoothstep(top + 0.5, top - 0.3, v) * (1.0 - 0.7 * body); // (of all of them: the light has no seams)
	return c;
}

// --- Comet: a head that burns; behind it a ray of gas in threads that wave and tear, a ray of dust that opens to one side,
// embers left on the way. How long, how wide, how many threads and to which side: each has its own.
vec4 comet(float x, float v, float top, float w, float px)
{
	float phase = boxExtra.y, strike = strikeNow(), at = 0.20, r2 = sq(x) + sq(v - at), free_ = loose(), along = max(v - at, 0.0);
	vec4 a = own(0.0), b = own(1.0);
	vec3 tint = boxColour.rgb, warm = mix(vec3(1.0, 0.42, 0.50), vec3(1.0, 0.66, 0.30), a.x) * 0.60 + tint * 0.40, cold = mix(vec3(0.30, 0.75, 1.0), vec3(0.40, 1.0, 0.78), b.x) * 0.50 + tint * 0.55;
	float side = a.y < 0.5 ? -1.0 : 1.0, far = 1.6 + 3.4 * a.z, on = smoothstep(-0.10, 0.15, v), body = shreds(x, v, top, 1.1 + 2.6 * b.y, 1.0);
	// it goes on, but less and less: a long note's end is hardly more than a breath
	float fades = 0.22 + 0.78 * exp(-along / far);
	vec3 c = vec3(0.0);
	int threads = 2 + int(b.z * 3.99);
	float veil = 0.0;
	for (int i = 0; i < threads; i++) {
		vec4 k = own(3.0 + float(i));
		float ends = top * mix(1.0, 0.45 + 0.55 * k.x, free_), open = w * (0.10 + 0.75 * smoothstep(0.0, 2.5 + 2.0 * k.y, along)) * (k.z * 2.0 - 1.0);
		float to = open + (noise(vec3(along * 0.10 - time() * (0.10 + 0.08 * k.w), phase + 0.2 * float(i), k.x)).r - 0.5) * 0.85 * smoothstep(0.1, 2.2, along) + 0.05 * sin(along * (2.0 + 2.0 * k.y) - time() * (3.0 + 2.0 * k.z) + k.w * 6.0) * smoothstep(0.2, 1.0, along);
		float thick = (0.030 + 0.050 * k.y) * (1.0 + 0.5 * smoothstep(0.0, 3.0, along)) * smoothstep(ends + 0.10, ends - 0.6 - 0.8 * k.z, v) + 0.004;
		float knots = 0.35 + 1.15 * smoothstep(0.38, 0.70, noise(vec3(k.x, along * 0.16 - time() * (0.55 + 0.3 * k.w), phase)).g);
		float d = exp(-sq((x - to) / thick)) + 0.22 * exp(-abs(x - to) / (thick * 2.6));
		c += mix(cold, tint + 0.12, k.z * 0.6) * d * knots * smoothstep(ends + 0.10, ends - 0.6 - 0.8 * k.z, v) * 0.95;
		veil += d * 0.35;
	}
	float bow = side * (0.05 + 0.13 * a.w) * smoothstep(0.0, 3.5, along), wide = w * (0.34 + (0.30 + 0.45 * b.w) * smoothstep(0.0, 2.5, along)), s = (x - bow) / wide;
	float comb = noise(vec3(s * 0.34 + along * 0.05 * side + phase, along * 0.055 - time() * 0.20, phase + 0.3)).g, dust = exp(-s * s * 1.9) * (0.18 + 1.25 * smoothstep(0.36, 0.72, comb));
	c += warm * dust * (0.65 + 0.35 * step(0.0, s * side)) * 0.95;
	c += (tint * 0.8 + 0.45) * exp(-sq(x / (w * 0.17))) * exp(-along * 1.5) * 1.3; // (white hot, close behind the head)
	c *= on * body * fades;
	veil = (veil + dust * 0.6) * on * body * fades;
	// embers that it leaves: they fall behind, and go out
	for (int i = 0; i < 2; i++) {
		vec2 cell = vec2(x * (5.0 + 3.0 * float(i)), v * (2.2 + float(i)) - time() * (2.6 + 1.7 * float(i))), id = floor(cell), in_ = fract(cell) - 0.5;
		float h = hash(id + phase * 11.0 + float(i) * 5.0);
		in_ -= 0.6 * (vec2(fract(h * 31.0), fract(h * 57.0)) - 0.5);
		c += (warm + 0.45) * step(0.86, h) * exp(-dot(in_, in_) * (22.0 + 30.0 * fract(h * 7.0))) * on * mix(1.0, body, 0.6) * exp(-along / (far * 1.6)) * (0.6 + 0.7 * sin(time() * 9.0 + h * 90.0)) * smoothstep(w * 1.7, w * 0.5, abs(x)) * 2.0;
	}
	c *= boxColour.w;
	float beat = 0.92 + 0.08 * sin(time() * (7.0 + 5.0 * a.x) + phase * 40.0), cross_ = exp(-abs(x) * 26.0 - abs(v - at) * 3.6) + exp(-abs(v - at) * 26.0 - abs(x) * 3.6);
	c += (tint * 0.9 + 0.55) * boxColour.w * (2.6 * exp(-r2 * 34.0) + 0.55 * exp(-r2 * 7.0) + (0.35 + 0.8 * a.w) * cross_) * beat * (0.9 + 1.4 * strike);
	return vec4(c, clamp(0.55 * veil + exp(-r2 * 18.0), 0.0, 0.9));
}

// --- Tide: a wisp: a small round light, veils of it trailing in still air.
vec4 wisp(float x, float v, float top, float w, float px)
{
	float phase = boxExtra.y, strike = strikeNow(), at = 0.32;
	vec3 tint = boxColour.rgb, pale = mix(tint, vec3(0.80, 0.95, 1.0), 0.28);
	float inside = smoothstep(0.0, 0.35, v), free_ = loose(), wanders = smoothstep(0.15, 1.6, v) + 0.9 * free_ * smoothstep(1.8, 0.0, top - v);
	int threads = 3 + int(own(0.0).x * 2.99);
	vec3 c = vec3(0.0);
	float veil = 0.0;
	for (int i = 0; i < threads; i++) {
		vec4 k = own(1.0 + float(i));
		float f = float(i), turn_ = v * (0.85 + 0.75 * k.x) - time() * (1.05 + 0.6 * k.y) + f * 1.57 + phase * 6.28;
		float ends = top * mix(1.0, 0.40 + 0.60 * k.z, free_), left = smoothstep(ends + 0.05, ends - min(0.9 + 1.2 * k.w, top * 0.7), v); // each veil thins to a hair, sooner or later
		float to = sin(turn_) * w * (0.35 + 0.35 * wanders) + (noise(vec3(v * 0.09 - time() * 0.07, k.x, phase)).r - 0.5) * 0.5 * wanders, d = abs(x - to), face = 0.55 + 0.45 * cos(turn_), thin = mix(0.18, 1.0, left);
		c += mix(pale, tint, 0.25 * f) * (0.020 * thin / (d + 0.018 * thin) * 0.75 + 0.55 * exp(-sq(d / (w * 0.42 * thin)))) * face * left * (3.6 / float(threads));
		veil += 0.30 * exp(-sq(d / (w * 0.45 * thin))) * left;
	}
	c *= inside * (0.75 + 0.25 * sin(v * 2.0 - time() * 2.4 + phase * 9.0)) * 0.95;
	float r = length(vec2(x, (v - at) * 0.92)) / (w * 0.92);
	c += pale * (1.15 * exp(-r * r * 5.0) + 0.50 * exp(-sq((r - 0.92) / 0.10)) + 0.35 * step(r, 0.92)) * (1.0 + 1.6 * strike);
	c += vec3(1.0) * exp(-r * r * 26.0) * 1.3;
	return vec4(c * boxColour.w, clamp(veil * inside + 0.7 * step(r, 0.95), 0.0, 0.85));
}

// --- Magic: a satin ribbon that turns on itself, stars on its face, a jewel in a heart at its end.
float heart(vec2 p) // its edge at 0, about 1 wide each way
{
	p.x = abs(p.x);
	p.y += 0.55;
	float d = p.y + p.x > 1.0 ? sqrt(dot(p - vec2(0.25, 0.75), p - vec2(0.25, 0.75))) - 0.3536
	                          : sqrt(min(dot(p - vec2(0.0, 1.0), p - vec2(0.0, 1.0)), dot(p - 0.5 * max(p.x + p.y, 0.0), p - 0.5 * max(p.x + p.y, 0.0)))) * sign(p.x - p.y);
	return d;
}
float star(vec2 p, float r) // five points
{
	float a = atan(p.x, p.y), k = 1.2566, s = abs(mod(a + 0.5 * k, k) - 0.5 * k);
	return length(p) * (cos(s) + 1.15 * sin(s)) - r;
}
vec4 ribbon(float x, float v, float top, float w, float px)
{
	float phase = boxExtra.y, strike = strikeNow(), flies = loose() * smoothstep(2.2, 0.0, top - v), a = v * (1.0 + 0.8 * own(0.0).y) - time() * (0.9 + 0.5 * own(0.0).z) + phase * 6.28, turned = cos(a);
	x -= 0.10 * sin(a * 0.5 + 1.0) * smoothstep(0.3, 1.5, v) + 0.22 * flies * sin(v * 2.1 - time() * 4.3 + phase * 9.0); // (its free end flaps)
	float wide = w * 1.05 * max(abs(turned), 0.14), s = x / wide;
	vec3 tint = boxColour.rgb, face = tint * 0.80 + vec3(0.20, 0.10, 0.17), back = tint * 0.30 + vec3(0.62, 0.36, 0.52), gold = vec3(1.0, 0.62, 0.20);
	float in_ = cut(0.0, 1.0 - abs(s), px / wide) * cut(0.30, v, px) * cut(0.0, top - (own(0.0).x < 0.5 ? 0.55 * (1.0 - abs(s)) : 0.5 + 0.5 * s) * min(0.7, top * 0.4) - v + 0.05, px); // (its end cut in a swallow's tail, or aslant)
	vec3 c = turned > 0.0 ? face : back;
	c *= 0.55 + 0.45 * step(-0.2, sin(a + 0.8 * s)) + 0.35 * exp(-sq((s - 0.35 * sin(a)) / 0.16)); // the satin's light
	if (turned > 0.0) { // white stars on it
		vec2 q = vec2(s, fract(v / 0.62) * 1.9 - 0.95);
		float print_ = own(1.0).x, d = print_ < 0.45 ? star(q * vec2(turned, 1.0) * 1.1, 0.42) : print_ < 0.70 ? heart(q * vec2(turned, 1.0) * 1.25) : print_ < 0.88 ? length(q * vec2(turned, 1.0)) - 0.34 : abs(s) - 0.16;
		c = mix(c, vec3(1.0, 0.95, 0.85), 1.0 - cut(0.0, d, 0.04));
	}
	c = mix(c, gold, cut(0.80, abs(s), 0.05));
	vec4 all = vec4(c * boxColour.w * (0.85 + 1.2 * strike), 1.0) * in_;
	vec2 q = vec2(x + 0.10 * sin(a * 0.5 + 1.0) * smoothstep(0.3, 1.5, v), v - 0.34) / (0.82 * (1.0 + 0.16 * strike));
	float d = heart(q);
	vec3 gem = tint * 0.75 + vec3(0.25, 0.06, 0.16);
	gem *= 0.60 + 0.65 * step(0.0, q.x * 0.6 + q.y) + 1.2 * exp(-dot(q - vec2(-0.20, 0.20), q - vec2(-0.20, 0.20)) * 90.0);
	gem = mix(gem, gold * 1.15, cut(-0.075, d, 0.02));
	all = over(vec4(gem * boxColour.w * (1.15 + 1.6 * strike), 1.0) * (1.0 - cut(0.0, d, px * 1.3)), all);
	all.rgb += (tint + 0.15) * boxColour.w * 0.16 * exp(-max(d, 0.0) * 5.0);
	return all;
}

// --- Aura: what gathers around someone about to give everything they have: a white heart, two tones, tongues that leap.
vec4 aura(float x, float v, float top, float w, float px)
{
	float phase = boxExtra.y, strike = strikeNow(), t = onTwos() * (0.85 + 0.35 * own(0.0).x), side = x < 0.0 ? 0.37 : 0.0;
	float end = max(v - top, 0.0), foot = smoothstep(-0.05, 0.22, v);
	float s1 = fract(v * 0.62 - t * 2.6 + side + phase * 5.0), s2 = fract(v * 1.55 - t * 4.1 + side * 2.0 + phase * 3.0);
	float rough = noise(vec3(x * 0.2 + phase, v * 0.35 - t * 1.3, t * 0.7)).r - 0.5;
	float wide = w * 1.15 * foot * (0.62 + 0.62 * s1 * s1 + 0.24 * s2 + 0.55 * rough + 0.5 * strike) * (1.0 - smoothstep(0.0, 0.75, end));
	float s = abs(x) / max(wide, 1e-3), e = px / max(wide, 0.05);
	vec3 tint = boxColour.rgb;
	vec3 c = tint * 0.62 * (1.0 - cut(1.0, s, e));
	c = mix(c, tint * 1.35 + 0.10, 1.0 - cut(0.68, s, e));
	c = mix(c, tint * 0.8 + 1.0, 1.0 - cut(0.34, s, e));
	// small lightning, somewhere else at each drawing
	float at = floor(t * 12.0 + 0.5), h = hash(vec2(at, phase * 17.0)), y0 = h * max(top - 0.8, 0.2);
	float bolt = (h * 7.0 - floor(h * 7.0) - 0.5) * w + (abs(fract(v * 1.7 + h) - 0.5) - 0.25) * 0.9;
	c += (tint * 0.6 + 0.7) * exp(-abs(x - bolt) * 38.0) * step(y0, v) * step(v, min(y0 + 1.6, top)) * step(0.45, fract(h * 23.0)) * 1.4;
	c += tint * 0.22 * exp(-max(abs(x) - wide, 0.0) * 4.5) * foot * exp(-end * 3.0);
	// flames that tear off its end, smaller and smaller
	for (int i = 0; i < 3; i++) {
		float k = fract(t * 1.7 + float(i) / 3.0 + phase * 3.0), h = hash(vec2(floor(t * 1.7 + float(i) / 3.0 + phase * 3.0), phase * 7.0 + float(i)));
		vec2 m = vec2(x - (h - 0.5) * w * 1.8 * (0.4 + k), v - top - 0.15 - 0.75 * k) / (w * 0.42 * (1.0 - k) + 0.01);
		float drop_ = length(vec2(m.x * (1.0 + 0.5 * max(m.y, 0.0)), m.y * 0.6));
		c = mix(c, drop_ < 0.55 ? tint * 1.35 + 0.35 : tint * 0.62, 1.0 - cut(1.0, drop_, 0.12));
	}
	return vec4(c * boxColour.w * (1.05 + 1.3 * strike), (1.0 - cut(1.0, s, e)) * 0.92);
}

// --- Concert: a tube of light diodes, arrows running down it.
vec4 tube(float x, float v, float top, float w, float px)
{
	float phase = boxExtra.y, strike = strikeNow(), hy = 0.5 * top, d = roundedBox(vec3(x, v - hy, 0.0), vec3(w * 0.94, hy, 1.0), min(w * 0.9, hy * 0.98));
	vec3 tint = boxColour.rgb, other = tint.gbr * 0.75 + vec3(0.10, 0.02, 0.12);
	float arrow = cut(0.5, abs(fract((v - abs(x) * 0.9) * 0.85 + time() * 1.6) - 0.5) * 2.0, 0.06);
	vec2 dot_ = fract(vec2(x, v) * 9.0) - 0.5;
	float led = 0.55 + 0.75 * exp(-dot(dot_, dot_) * 9.0), in_ = 1.0 - cut(-0.07, d, px);
	vec3 c = mix(tint * 0.28, mix(tint * 1.15, other, 0.20 + 0.20 * sin(time() * 2.0 + phase * 9.0)) + 0.06, arrow) * led * in_;
	c += (tint * 1.3 + 0.75) * (exp(-sq((d + 0.03) / 0.028)) * 1.2 + 0.16 * exp(-abs(d) * 9.0));
	c += vec3(0.9) * in_ * strike * 0.8;
	// its free end goes in squares of light, that fall behind
	float left = (rises() ? v : top - v) / min(0.5 + 1.3 * own(0.0).x, top * 0.7), gone = 0.0;
	if (left < 1.0 && loose() > 0.0) {
		vec2 id = floor(vec2(x, v) * 6.0);
		gone = step(left + 0.15, hash(id + phase * 7.0) * (0.75 + 0.35 * sin(time() * 3.0 + hash(id) * 40.0))) * loose();
	}
	return vec4(c * boxColour.w, 0.90 * (1.0 - cut(0.0, d, px))) * (1.0 - gone);
}

void main()
{
	vec3 d = normalize(world - eye.xyz);
	float t = (boxCentre.z - world.z) / min(d.z, -1e-3), top = 2.0 * boxHalf.y, w = boxHalf.x;
	vec3 p = world + d * max(t, 0.0);
	float x = p.x - boxCentre.x, v = p.y - boxCentre.y + boxHalf.y, px = max(length(fwidth(p.xy)) * 0.75, 0.004);
	int kind = int(mood.x + 0.5);
	if (rises() && (kind == 10 || kind == 12 || kind == 13 || kind == 14)) v = top - v; // (what has a head goes with it before)
	float free_ = smoothstep(0.3, 1.8, p.y - kStrikeLine); // (its foot stays on its key)
	x -= clamp(airAt(air, p.xy).x * 0.40, -0.26, 0.26) * free_;
	colour = kind == 10 ? carp(x, v, top, w, px) : kind == 11 ? lantern(x, v, top, w, px) : kind == 12 ? comet(x, v, top, w, px) : kind == 13 ? wisp(x, v, top, w, px)
	       : kind == 14 ? ribbon(x, v, top, w, px) : kind == 15 ? aura(x, v, top, w, px) : tube(x, v, top, w, px);
	colour.rgb *= 1.0 + 0.7 * min(airAt(airLit, p.xy).a, 1.5) * free_;
	// what glows dies before the walls of its box
	colour *= smoothstep(w + kSwell.x, w + kSwell.x - 0.12, abs(x)) * smoothstep(-kSwell.y, -kSwell.y + 0.3, v) * smoothstep(top + kSwell.y, top + kSwell.y - 0.3, v);
	if (boxExtra.w > 0.5) // where it meets the keys' line it burns
		colour.rgb += (boxColour.rgb * boxColour.w + vec3(0.2 * boxColour.w)) * exp(-abs(p.y - 0.35) * 4.0 - x * x * 9.0) * (0.10 + 1.0 * strikeNow());
	colour *= appearing(p.y);
}
