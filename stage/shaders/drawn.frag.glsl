// SPDX-License-Identifier: AGPL-3.0-or-later
// A note of a drawn mood: what an animated film would paint there, flat, in the notes' plane, its tones cut in two or
// three as on a cel: a carp streamer in the wind, a string of lanterns, a comet, a wisp, a ribbon, an aura, a tube of
// light. It is measured from its lower end (v, in keys), so that it keeps its shape however long it is held.
in vec3 world;
in vec3 n;
flat in vec4 boxCentre, boxHalf, boxColour, boxExtra; // extra: since the strike (-1: to come), its phase, how hard, on the line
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

// --- Summer: a carp streamer, its mouth to the keys, swimming in the wind.
vec4 carp(float x, float v, float top, float w, float px)
{
	float phase = boxExtra.y, whole = max(top, 0.85), head = min(0.42, whole * 0.45), tail = min(0.70, whole * 0.35);
	float wave = v * 1.25 - time() * 3.4 + phase * 20.0, loose = smoothstep(0.0, 1.8, v);
	x -= sin(wave) * 0.13 * loose;
	float s = x / (w * 1.12);
	float wide = v < head ? sqrt(max(1.0 - sq(1.0 - v / head) * 0.85, 0.0)) : mix(1.0, 0.55, smoothstep(head, whole - tail, v));
	wide = mix(wide, 1.10, smoothstep(whole - tail, whole, v));
	float end = whole - 0.42 * tail * (1.0 - abs(s)), e = px / w;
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
	float count = max(floor(top / 1.15 + 0.5), 1.0), each = max(top, 0.30) / count, id = clamp(floor(v / each), 0.0, count - 1.0);
	float y = v - (id + 0.5) * each, small = min(each / 1.0, 1.0), phase = boxExtra.y, h = hash(vec2(id, phase * 31.0));
	x -= 0.05 * sin(time() * 1.7 + id * 1.3 + phase * 9.0) * small;
	float hy = 0.40 * each, wx = w * 1.18 * mix(0.80, 1.0, small), t = y / hy;
	float wide = wx * sqrt(max(1.0 - 0.72 * t * t * t * t, 0.0));
	vec4 c = vec4(vec3(0.020, 0.012, 0.010), 1.0) * cut(0.0, 0.018 - abs(x), px) * step(0.0, v) * step(v, top); // the string
	float body = cut(0.0, wide - abs(x), px) * cut(0.0, hy - abs(y), px);
	vec3 tint = boxColour.rgb, paper = fract(h * 5.0) < 0.30 ? vec3(1.0, 0.66, 0.36) * 0.8 + tint * 0.3 : tint * 0.95 + vec3(0.10, 0.045, 0.01);
	float flame = exp(-(sq(x / wx) * 1.6 + sq(t + 0.15) * 1.3)) * (0.94 + 0.06 * sin(time() * 9.0 + h * 50.0));
	float rib = abs(fract((t + 0.18 * sq(x / wx)) * 4.0) - 0.5) * 2.0;
	vec3 lit = paper * (0.26 + 1.25 * flame) * (0.72 + 0.28 * cut(0.22, rib, 0.12)) + vec3(1.0, 0.72, 0.35) * pow(flame, 3.0) * 0.55;
	float mark = length(vec2(x, y) / (wx * 0.50));
	lit = mix(lit, vec3(0.05, 0.006, 0.004) + paper * 0.12, cut(0.0, 0.16 - abs(mark - 0.80), 0.05) * 0.75 * step(0.6, small)); // a ring painted on it
	c = over(vec4(lit * boxColour.w * (0.95 + 1.6 * strikeNow()), 1.0) * body, c);
	float cap = cut(0.0, wx * 0.62 - abs(x), px) * cut(0.0, 0.085 * small - abs(abs(y) - hy), px);
	c = over(vec4(vec3(0.030, 0.016, 0.010) + tint * 0.05 * boxColour.w, 1.0) * cap, c);
	c.rgb += paper * boxColour.w * 0.20 * exp(-(sq(x / wx) * 0.9 + sq(y / max(each, 0.4)) * 2.2)) * (1.0 - 0.7 * body);
	return c;
}

// --- Comet: a head that burns, two tails that part, dust in them.
vec4 comet(float x, float v, float top, float w, float px)
{
	float phase = boxExtra.y, strike = strikeNow(), u = clamp(v / max(top, 0.3), 0.0, 1.0);
	vec3 tint = boxColour.rgb, warm = vec3(1.0, 0.42, 0.50) * 0.65 + tint * 0.35, cold = vec3(0.35, 0.80, 1.0) * 0.55 + tint * 0.55;
	float at = 0.20, r2 = sq(x) + sq(v - at);
	float inside = smoothstep(-0.10, 0.25, v) * smoothstep(top + 0.15, top - 0.30, v);
	float apart = 0.16 * smoothstep(0.2, 3.0, v), wide = w * (0.55 + 0.10 * sin(v * 0.9 - time() * 2.0 + phase * 9.0));
	float a = exp(-sq((x + apart) / wide) * 2.6), b = exp(-sq((x - apart) / (wide * 0.7)) * 3.2);
	float grain = noise(vec3(x * 0.55 + phase, v * 0.10 - time() * 0.55, phase)).g, line = noise(vec3(x * 1.6 + phase * 3.0, v * 0.035 - time() * 0.30, 0.3)).r;
	float dust = 0.45 + 1.1 * smoothstep(0.35, 0.75, grain * 0.6 + line * 0.5);
	vec3 c = (cold * a + warm * b) * dust * inside * (1.15 - 0.55 * u) * 1.05;
	c += (tint * 0.8 + 0.35) * exp(-sq(x / (w * 0.16))) * inside * (1.0 - 0.75 * u) * 0.9; // the ray in the middle
	vec2 cell = vec2(x * 7.0, v * 3.0 - time() * 5.0), id = floor(cell);
	float h = hash(id + phase * 11.0);
	c += (tint + 0.6) * step(0.90, h) * exp(-dot(fract(cell) - 0.5, fract(cell) - 0.5) * 16.0) * inside * a * 1.7;
	c *= boxColour.w;
	float cross_ = exp(-abs(x) * 26.0 - abs(v - at) * 3.6) + exp(-abs(v - at) * 26.0 - abs(x) * 3.6);
	c += (tint * 0.9 + 0.55) * boxColour.w * (2.6 * exp(-r2 * 34.0) + 0.55 * exp(-r2 * 7.0) + 0.75 * cross_) * (0.9 + 1.4 * strike);
	return vec4(c, clamp(0.55 * a * inside + exp(-r2 * 18.0), 0.0, 0.9));
}

// --- Tide: a wisp: a small round light, veils of it trailing in still air.
vec4 wisp(float x, float v, float top, float w, float px)
{
	float phase = boxExtra.y, strike = strikeNow(), at = 0.32;
	vec3 tint = boxColour.rgb, pale = mix(tint, vec3(0.80, 0.95, 1.0), 0.28);
	float inside = smoothstep(0.0, 0.35, v) * smoothstep(top + 0.10, top - min(0.9, top * 0.5), v), loose = smoothstep(0.15, 1.6, v);
	vec3 c = vec3(0.0);
	float veil = 0.0;
	for (int i = 0; i < 4; i++) {
		float f = float(i), turn_ = v * (1.15 + 0.13 * f) - time() * (1.25 + 0.16 * f) + f * 1.57 + phase * 6.28;
		float to = sin(turn_) * w * (0.35 + 0.35 * loose), d = abs(x - to), face = 0.55 + 0.45 * cos(turn_);
		c += mix(pale, tint, 0.25 * f) * (0.020 / (d + 0.018) * 0.75 + 0.55 * exp(-sq(d / (w * 0.42)))) * face;
		veil += 0.30 * exp(-sq(d / (w * 0.45)));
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
	float phase = boxExtra.y, strike = strikeNow(), a = v * 1.35 - time() * 1.1 + phase * 6.28, turned = cos(a);
	x -= 0.10 * sin(a * 0.5 + 1.0) * smoothstep(0.3, 1.5, v);
	float wide = w * 1.05 * max(abs(turned), 0.14), s = x / wide;
	vec3 tint = boxColour.rgb, face = tint * 0.80 + vec3(0.20, 0.10, 0.17), back = tint * 0.30 + vec3(0.62, 0.36, 0.52), gold = vec3(1.0, 0.62, 0.20);
	float in_ = cut(0.0, 1.0 - abs(s), px / wide) * cut(0.30, v, px) * cut(0.0, top - 0.22 * abs(s) - v + 0.05, px);
	vec3 c = turned > 0.0 ? face : back;
	c *= 0.55 + 0.45 * step(-0.2, sin(a + 0.8 * s)) + 0.35 * exp(-sq((s - 0.35 * sin(a)) / 0.16)); // the satin's light
	if (turned > 0.0) { // white stars on it
		vec2 q = vec2(s, fract(v / 0.62) * 1.9 - 0.95);
		c = mix(c, vec3(1.0, 0.95, 0.85), 1.0 - cut(0.0, star(q * vec2(turned, 1.0) * 1.1, 0.42), 0.04));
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
	float phase = boxExtra.y, strike = strikeNow(), t = onTwos(), side = x < 0.0 ? 0.37 : 0.0;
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
	return vec4(c * boxColour.w, 0.90 * (1.0 - cut(0.0, d, px)));
}

void main()
{
	vec3 d = normalize(world - eye.xyz);
	float t = (boxCentre.z - world.z) / min(d.z, -1e-3), top = 2.0 * boxHalf.y, w = boxHalf.x;
	vec3 p = world + d * max(t, 0.0);
	float x = p.x - boxCentre.x, v = p.y - boxCentre.y + boxHalf.y, px = max(length(fwidth(p.xy)) * 0.75, 0.004);
	int kind = int(mood.x + 0.5);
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
