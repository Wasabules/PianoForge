// SPDX-License-Identifier: AGPL-3.0-or-later
// What the waves of the strikes look like in the air over the keys: one field for them all (air.frag.glsl), in which they
// answer each other, and what each mood's air makes of it: gas that a blast lights, water that ripples, tubes of light that
// run into one another as drops do, frost, dust of gold, lines of wind. Whatever is drawn here follows the field and never
// a circle, so that nothing is ever seen laid over something else.
in vec3 world;
uniform sampler2D air;    // moved, pressed, where fronts run into each other
uniform sampler2D airLit; // the fronts' colours, and their sum
uniform sampler3D cloud;
uniform float over;       // how much more light they need to be seen over the mood's place (1 over anything else)
out vec4 colour;

float time() { return misc.x; }
float onTwos() { return floor(misc.x * 12.0) / 12.0; }
vec4 noise(vec3 p) { return textureLod(cloud, p, 0.0); }
float cut(float edge, float x, float soft) { return smoothstep(edge - soft, edge + soft, x); }
// A line where x is `at`, as wide as asked, in keys, whatever the slope there, and never thinner than a pixel.
float line(float x, float at, float wide)
{
	vec2 g = vec2(dFdx(x), dFdy(x)), k = vec2(dFdx(world.x), dFdy(world.y));
	float slope = length(g / max(abs(k), vec2(1e-5))), pixel = max(abs(k.x), abs(k.y));
	return exp(-sq((x - at) / max(slope, 0.02) / max(wide, pixel * 0.8))) * smoothstep(0.03, 0.20, slope);
}
vec3 tintOf(vec4 l) { return l.rgb / max(l.a, 1e-3); }
float shock(float w) { return pow(w, 1.4); } // the light where two waves stand against each other

// Cosmos: a blast in a cloud of gas. The front lights the gas it goes through, thread by thread; behind it the gas glows a
// little longer; where two run into each other it is pressed so hard that it burns white.
vec3 nebula(vec2 p)
{
	vec4 a = noise(vec3(p * 0.085, time() * 0.020)), b = noise(vec3(p * 0.21 + (a.ra - 0.5) * 0.35, time() * 0.035 + 0.4));
	vec2 torn = (vec2(a.r, a.a) - 0.5) * 1.5 + (vec2(b.r, b.a) - 0.5) * 0.7;
	float loose = smoothstep(0.0, 1.6, p.y - kStrikeLine);
	vec2 q = p + torn * (0.25 + 0.75 * loose);
	vec4 f = airAt(air, q), l = airAt(airLit, q), wide = airAt(airLit, q + torn * 0.6);
	vec2 g = p - f.xy * 0.8; // (the gas goes with what pushes it)
	float threads = pow(1.0 - abs(2.0 * noise(vec3(g * 0.17 + (a.gr - 0.5) * 0.5, 0.2 + time() * 0.02)).r - 1.0), 7.0) + 0.7 * pow(1.0 - abs(2.0 * noise(vec3(g * 0.40 + (b.gr - 0.5) * 0.4, 0.7)).a - 1.0), 9.0);
	float gas = smoothstep(0.30, 0.75, b.g * 0.6 + a.g * 0.5);
	vec3 tint = tintOf(l), cool = mix(tint, vec3(0.35, 0.55, 1.0), 0.35), other = mix(tint, tint.brg * vec3(0.8, 0.5, 1.1) + vec3(0.10, 0.0, 0.15), 0.6);
	vec3 c = cool * pow(l.a, 1.4) * (0.10 + 0.25 * gas) + (tint * 1.2 + 0.12) * l.a * threads * 1.1;
	c += other * wide.a * gas * 0.10;
	return c + (tint + 0.55) * shock(f.w) * (0.15 + 1.3 * threads + 0.5 * gas);
}

// Water: a wave there is seen by what it does to the light: it gathers it in a net of moving lines, the finer the harder the
// water is pressed; the net goes with the water, is drawn out where a front passes, and tightens where two of them meet.
vec3 ripples(vec2 p)
{
	const float e = 0.20;
	vec4 a = noise(vec3(p * 0.07, time() * 0.05));
	vec2 q = p + (vec2(a.r, a.a) - 0.5) * 1.3 * smoothstep(0.0, 2.0, p.y - kStrikeLine);
	vec4 f = airAt(air, q), l = airAt(airLit, q), wide = airAt(airLit, q + (vec2(a.g, a.b) - 0.5) * 1.6);
	vec2 slope = vec2(airAt(air, q + vec2(e, 0.0)).z - airAt(air, q - vec2(e, 0.0)).z, airAt(air, q + vec2(0.0, e)).z - airAt(air, q - vec2(0.0, e)).z) / (2.0 * e), g = p - f.xy * 1.3 + slope * 0.22;
	vec4 b = noise(vec3(g * 0.10, 0.3 + time() * 0.06));
	float net = pow(1.0 - abs(2.0 * noise(vec3(g * 0.155 + (b.rg - 0.5) * 0.30, time() * 0.10)).r - 1.0), 9.0), fine = pow(1.0 - abs(2.0 * noise(vec3(g * 0.31 + (b.gr - 0.5) * 0.30, 0.6 - time() * 0.13)).r - 1.0), 8.0);
	float glint = pow(max(dot(normalize(vec3(-slope * 0.45, 1.0)), normalize(vec3(-0.40, 0.66, 0.64))), 0.0), 26.0) * min(length(slope), 1.0);
	vec3 tint = mix(tintOf(l), vec3(0.30, 0.80, 0.95), 0.40);
	return tint * (wide.a * 0.13 + max(f.z, 0.0) * 0.12) + (tint * 1.1 + 0.06) * (net * (0.35 * wide.a + 0.60 * l.a) + fine * (0.55 * l.a * l.a + 0.8 * f.w)) + (tint * 0.6 + 0.45) * glint * 0.42 + (tint + 0.5) * shock(f.w) * 0.16;
}

// Fire: the front is a sheet of flame that the air tears upward.
vec3 flames(vec2 p)
{
	vec4 a = noise(vec3(p.x * 0.13, p.y * 0.075 - time() * 0.20, time() * 0.05)), b = noise(vec3(p.x * 0.33, p.y * 0.19 - time() * 0.42, 0.3 + time() * 0.06));
	float loose = smoothstep(0.0, 1.2, p.y - kStrikeLine);
	vec2 q = p + vec2((a.r - 0.5) * 1.5 + (b.r - 0.5) * 0.6, -(0.35 + 1.5 * a.g * b.g) * 1.1) * loose;
	vec4 f = airAt(air, q), l = airAt(airLit, q);
	float hot = clamp(pow(l.a, 0.65) * (0.35 + 1.7 * smoothstep(0.30, 0.80, b.g * 0.7 + a.a * 0.4)) + 1.2 * f.w - 0.26, 0.0, 2.2);
	vec3 tint = tintOf(l), c = mix(pow(tint, vec3(1.7)) * 0.9 + vec3(0.10, 0.012, 0.0), tint * 1.4 + vec3(0.12, 0.06, 0.0), smoothstep(0.10, 0.55, hot));
	return mix(c, tint * 1.3 + vec3(0.75, 0.52, 0.28), smoothstep(0.55, 1.5, hot)) * hot * 0.85;
}

// What hangs in the air and shines as a front goes by: pollen, dust of gold, crystals.
float grains(vec2 p, float size, float many, float pace)
{
	vec2 q = p / size, id = floor(q);
	float h = hash(id), turned = 0.5 + 0.5 * sin(time() * pace * (0.5 + h) + h * 90.0);
	vec2 at = fract(q) - 0.5 - 0.6 * (vec2(fract(h * 71.0), fract(h * 113.0)) - 0.5);
	return step(1.0 - many, fract(h * 37.0)) * exp(-dot(at, at) * 55.0) * (0.25 + 1.5 * turned * turned * turned);
}
vec3 pollen(vec2 p)
{
	vec4 a = noise(vec3(p * 0.075, time() * 0.03)), b = noise(vec3(p * 0.19, time() * 0.05 + 0.3));
	vec2 q = p + ((vec2(a.r, a.a) - 0.5) * 1.8 + (vec2(b.r, b.a) - 0.5) * 0.6) * smoothstep(0.0, 1.6, p.y - kStrikeLine);
	vec4 f = airAt(air, q), l = airAt(airLit, q);
	vec2 g = p - f.xy;
	float veil = smoothstep(0.30, 0.75, b.g * 0.6 + a.g * 0.45), dust = grains(g, 0.21, 0.62, 3.0) + 0.8 * grains(g + 7.7, 0.13, 0.50, 4.0);
	vec3 tint = mix(tintOf(l), vec3(0.75, 0.85, 0.25), 0.45);
	return tint * l.a * (0.05 + 0.26 * veil) + (vec3(1.0, 0.82, 0.32) + tint * 0.4) * (l.a + f.w) * dust * 1.5 + (tint + 0.3) * shock(f.w) * (0.10 + 0.5 * veil);
}

// Storm: the blast wrings the water out of the air, a torn cloud; where two run into each other, the lightning jumps.
vec3 squall(vec2 p)
{
	vec4 a = noise(vec3(p * 0.075, time() * 0.05)), b = noise(vec3(p * 0.20 + (a.ra - 0.5) * 0.3, time() * 0.08 + 0.4));
	vec2 q = p + ((vec2(a.r, a.a) - 0.5) * 2.0 + (vec2(b.r, b.a) - 0.5) * 0.8) * (0.2 + 0.8 * smoothstep(0.0, 1.6, p.y - kStrikeLine));
	vec4 f = airAt(air, q), l = airAt(airLit, q), sharp = airAt(airLit, p + (vec2(b.r, b.a) - 0.5) * 0.7);
	float heap = smoothstep(0.30, 0.78, b.g * 0.65 + a.g * 0.45);
	vec3 tint = tintOf(l), cloud_ = mix(vec3(0.30, 0.36, 0.50), tint, 0.40);
	float arc = pow(1.0 - abs(2.0 * noise(vec3(p * 0.14 + (b.ra - 0.5) * 0.40, time() * 0.55)).r - 1.0), 24.0) * smoothstep(0.35, 0.60, noise(vec3(p * 0.09, time() * 0.9 + 0.5)).a); // (it writhes; it does not blink)
	return cloud_ * pow(l.a, 0.7) * (0.08 + 0.70 * heap * heap) + (tint * 0.8 + 0.45) * arc * (1.8 * f.w + 0.80 * pow(sharp.a, 1.3)) * 1.6 + (tint + 0.4) * shock(f.w) * 0.25;
}

// Ice: the front freezes what it goes through: a sheet of frost, needle by needle, that shines and is gone.
vec3 frost(vec2 p)
{
	vec4 a = noise(vec3(p * 0.09, 0.3));
	vec2 q = p + (vec2(a.r, a.a) - 0.5) * 1.1 * smoothstep(0.0, 1.6, p.y - kStrikeLine);
	vec4 f = airAt(air, q), l = airAt(airLit, q), soft = airAt(airLit, q + (vec2(a.g, a.b) - 0.5) * 1.5);
	float needles = 0.0; // three ways of them, sixty degrees apart
	for (int i = 0; i < 3; i++) {
		float t = 1.0472 * float(i) + 0.35;
		vec2 n = mat2(cos(t), -sin(t), sin(t), cos(t)) * p, id = floor(vec2(n.x * 1.1 + hash(vec2(floor(n.y * 7.0), float(i))) * 9.0, n.y * 7.0));
		float h = hash(id + float(i) * 5.0), along = fract(n.x * 1.1 + hash(vec2(id.y, float(i))) * 9.0) - 0.5, across = fract(n.y * 7.0) - 0.5;
		needles += step(0.52, h) * exp(-sq(across / (0.16 * (1.0 - 1.9 * abs(along)) + 0.01))) * step(abs(along), 0.5) * (0.35 + 0.65 * h);
	}
	vec3 tint = mix(tintOf(l), vec3(0.62, 0.86, 1.0), 0.50);
	return tint * pow(l.a, 1.5) * 0.30 + (tint + 0.15) * needles * (0.75 * l.a + 0.30 * soft.a + 1.0 * f.w) + vec3(0.9, 1.0, 1.1) * grains(p, 0.17, 0.35, 5.0) * (l.a + f.w) * 1.5 + (tint + 0.5) * shock(f.w) * 0.30;
}

// Gold: a breath in dust of gold.
vec3 gilding(vec2 p)
{
	vec4 a = noise(vec3(p * 0.07, time() * 0.02)), b = noise(vec3(p * 0.18 + (a.ra - 0.5) * 0.4, time() * 0.03 + 0.4));
	vec2 q = p + ((vec2(a.r, a.a) - 0.5) * 1.6 + (vec2(b.r, b.a) - 0.5) * 0.5) * (0.2 + 0.8 * smoothstep(0.0, 1.6, p.y - kStrikeLine));
	vec4 f = airAt(air, q), l = airAt(airLit, q);
	vec2 g = p - f.xy;
	float silk = pow(1.0 - abs(2.0 * noise(vec3(g * 0.12 + (b.gr - 0.5) * 0.25, 0.5)).r - 1.0), 5.0), dust = grains(g, 0.16, 0.70, 4.0) + grains(g + 3.3, 0.10, 0.60, 6.0);
	const vec3 gold = vec3(1.0, 0.56, 0.15);
	vec3 tint = mix(tintOf(l), gold, 0.70);
	return tint * l.a * (0.06 + 0.42 * silk) + (gold + vec3(0.25, 0.22, 0.15)) * dust * (l.a + 1.3 * f.w) * 1.7 + (gold + 0.35) * shock(f.w) * (0.15 + 0.5 * silk);
}

// Neon: tubes of light. Each front is one, and where two of them touch they join, as drops do: one line around them all.
vec3 tubes(vec2 p)
{
	vec4 f = airAt(air, p), l = airAt(airLit, p);
	vec3 tint = tintOf(l), other = vec3(tint.g * 0.7 + 0.10, tint.b * 0.7, tint.r * 0.7 + 0.15);
	float h = f.z, bright = smoothstep(0.02, 0.30, l.a);
	vec3 c = (tint * 1.5 + 0.22) * line(h, 0.30, 0.055) * bright + tint * 0.30 * line(h, 0.30, 0.28) * bright;
	c += (other * 1.3 + 0.10) * line(h, 0.62, 0.035) * smoothstep(0.2, 0.7, l.a) + other * 0.6 * line(h, -0.16, 0.030) * smoothstep(0.0, 0.25, l.a);
	return c * 0.9 + (tint + other) * shock(f.w) * 0.16;
}

// Blossom: a breath of the evening: a veil of light, thin streams in it.
vec3 breath(vec2 p)
{
	vec4 a = noise(vec3(p * 0.06, time() * 0.03)), b = noise(vec3(p * 0.16 + (a.ra - 0.5) * 0.5, time() * 0.05 + 0.4));
	vec2 q = p + ((vec2(a.r, a.a) - 0.5) * 2.2 + (vec2(b.r, b.a) - 0.5) * 0.5) * smoothstep(0.0, 1.6, p.y - kStrikeLine);
	vec4 f = airAt(air, q), l = airAt(airLit, q);
	vec2 g = p - f.xy;
	float streams = pow(1.0 - abs(2.0 * noise(vec3(g.x * 0.10, g.y * 0.16, 0.6) + vec3((b.gr - 0.5) * 0.25, 0.0)).r - 1.0), 8.0);
	vec3 tint = mix(tintOf(l), vec3(1.0, 0.55, 0.66), 0.45);
	return tint * l.a * (0.07 + 0.55 * streams + 0.10 * b.g) + (tint + 0.35) * shock(f.w) * (0.12 + 0.6 * streams);
}

// Drawn from here on: lines and tones, as a hand would. Summer: a few strokes of wind; the rest is the grass's.
vec3 strokes(vec2 p)
{
	vec4 a = noise(vec3(p * 0.050, 0.2)), f = airAt(air, p + (vec2(a.r, a.a) - 0.5) * 2.4), l = airAt(airLit, p + (vec2(a.r, a.a) - 0.5) * 2.4);
	float some = smoothstep(0.50, 0.66, noise(vec3((p - f.xy) * vec2(0.060, 0.085), 0.4 + time() * 0.05)).r), here = smoothstep(0.10, 0.50, l.a);
	return vec3(0.85, 0.95, 0.95) * line(f.z, 0.50, 0.030 + 0.075 * some) * some * here * 0.75 + vec3(1.0, 1.0, 0.85) * grains(p - f.xy, 0.42, 0.30, 2.0) * l.a * 0.5;
}
// Festival: the glitter that a burst throws around it, and its smoke; the next ones push both about.
vec3 smoke(vec2 p)
{
	vec4 a = noise(vec3(p * 0.080, time() * 0.02)), b = noise(vec3(p * 0.23 + (a.ra - 0.5) * 0.4, 0.5 + time() * 0.02));
	vec2 q = p + (vec2(a.r, a.a) - 0.5) * 1.8 + (vec2(b.r, b.a) - 0.5) * 0.9;
	vec4 f = airAt(air, q), l = airAt(airLit, q);
	vec2 g = p - f.xy * 1.2;
	float heap = smoothstep(0.35, 0.75, b.g * 0.6 + a.g * 0.5), tones = 0.6 * cut(0.30, heap * min(l.a, 1.2), 0.05) + 0.4 * cut(0.62, heap * min(l.a, 1.2), 0.05);
	vec3 tint = tintOf(l), gold = vec3(1.0, 0.70, 0.32);
	return tint * (0.05 * l.a + 0.15 * tones) + (mix(tint, gold, 0.55) + 0.25) * (grains(g, 0.26, 0.60, 11.0) + grains(g + 4.4, 0.17, 0.45, 15.0)) * (1.2 * l.a + 2.0 * f.w) + (tint + 0.4) * shock(f.w) * 0.15;
}
// Comet: stars that light up as a wave goes by, in tones of evening, rose behind the front and blue before it.
vec3 wake(vec2 p)
{
	vec4 a = noise(vec3(p * 0.07, 0.2)), f = airAt(air, p + (vec2(a.r, a.a) - 0.5) * 1.6), l = airAt(airLit, p + (vec2(a.r, a.a) - 0.5) * 1.6);
	vec3 tint = tintOf(l), c = vec3(0.0);
	for (int i = 0; i < 3; i++) { // four rays each, the larger ones few
		float size = i == 0 ? 1.25 : i == 1 ? 0.72 : 0.36;
		vec2 q = (p - f.xy) / size + float(i) * 5.3, id = floor(q);
		float h = hash(id + float(i) * 2.0), beat = 0.55 + 0.45 * sin(time() * (3.0 + 5.0 * h) + h * 70.0), here = airAt(airLit, (id + 0.5 - float(i) * 5.3) * size + f.xy).a;
		vec2 at = abs(fract(q) - 0.5 - 0.35 * (vec2(fract(h * 71.0), fract(h * 113.0)) - 0.5));
		float star = 0.55 * exp(-(at.x + at.y) * 9.0) * exp(-min(at.x, at.y) * 38.0) + 0.9 * exp(-dot(at, at) * 260.0);
		c += mix(tint * 0.8 + vec3(0.25, 0.40, 0.55), tint * 0.6 + vec3(0.60, 0.30, 0.42), step(0.5, fract(h * 19.0))) * step(i == 0 ? 0.55 : 0.42, h) * star * beat * (2.6 * here + 2.0 * f.w);
	}
	float tones = 0.5 * cut(0.22, l.a, 0.03) + 0.5 * cut(0.55, l.a, 0.04);
	return c + mix(tint, vec3(0.95, 0.45, 0.62), 0.35) * tones * 0.16 + (tint * 0.6 + 0.4) * cut(0.62, f.w, 0.04) * 0.20;
}
// Tide: the rings are the sea's (place_tide.frag.glsl); over it, no more than their light, and a spark where they cross.
vec3 stillness(vec2 p)
{
	vec4 f = airAt(air, p), l = airAt(airLit, p);
	vec3 tint = mix(tintOf(l), vec3(0.85, 0.75, 0.80), 0.25);
	float low = exp(-max(p.y - kStrikeLine, 0.0) * 0.9);
	return tint * l.a * low * 0.10 + (tint + 0.35) * grains(p - f.xy, 0.24, 0.35, 5.0) * (0.8 * l.a + 1.2 * f.w) * 0.9;
}
// Magic: the circles open into each other: one figure, two lines around it and signs between them.
vec3 figure(vec2 p)
{
	vec4 f = airAt(air, p), l = airAt(airLit, p);
	vec3 tint = tintOf(l) * 0.9 + 0.16;
	float here = smoothstep(0.05, 0.40, l.a), between = cut(0.24, f.z, 0.02) * (1.0 - cut(0.62, f.z, 0.02));
	vec2 cell = p * 5.2, id = floor(cell);
	float signs = step(0.50, hash(id + 3.0)) * step(abs(fract(cell.x) - 0.5), 0.34) * step(abs(fract(cell.y) - 0.5), 0.34) * step(0.35, hash(floor(cell * 3.0) + 8.0));
	return tint * (line(f.z, 0.24, 0.036) + line(f.z, 0.62, 0.032) * smoothstep(0.3, 0.7, l.a)) * here * 1.05 + tint * signs * between * here * 0.55;
}
// Aura: the blow's own wave, a jagged edge white then coloured, drawn anew twelve times a second.
vec3 blow(vec2 p)
{
	float t = onTwos();
	vec4 a = noise(vec3(p * 0.30, t * 0.9)), b = noise(vec3(p * 0.95, t * 1.7));
	vec2 q = p + ((vec2(a.r, a.a) - 0.5) * 1.1 + (vec2(b.r, b.a) - 0.5) * 0.45) * (0.35 + 0.65 * smoothstep(0.0, 1.4, p.y - kStrikeLine));
	vec4 f = airAt(air, q), l = airAt(airLit, q);
	vec3 tint = tintOf(l);
	float fresh = pow(l.a, 0.6), edge = cut(0.34, fresh, 0.02), core = cut(0.66, fresh, 0.03), clash = cut(0.34, f.w * (0.75 + 0.5 * a.g), 0.03);
	return tint * edge * 0.55 + (tint * 0.7 + 0.6) * core * 0.85 + (tint * 0.4 + 1.1) * clash * 0.9;
}
// Concert: sound, on a net of lamps: each as large as the air is pressed there, so that the waves of two notes are seen to
// beat with each other.
vec3 sound(vec2 p)
{
	const float size = 0.30;
	vec2 cell = vec2(p.x + 0.5 * size * mod(floor(p.y / (size * 0.866)), 2.0), p.y) / vec2(size, size * 0.866), id = floor(cell), at = (fract(cell) - 0.5) * vec2(1.0, 0.866);
	vec2 middle = vec2((id.x + 0.5) * size - 0.5 * size * mod(id.y, 2.0), (id.y + 0.5) * size * 0.866);
	vec4 f = airAt(air, middle), l = airAt(airLit, middle);
	vec3 tint = tintOf(l), other = tint.gbr * 0.75 + vec3(0.10, 0.02, 0.12);
	float r = 0.42 * sqrt(clamp(max(f.z, 0.0) * 0.55 + 0.45 * l.a + 0.5 * f.w, 0.0, 1.0)), soft = max(length(fwidth(cell)) * 0.6, 0.05), under = 0.30 * sqrt(clamp(-f.z * 0.9, 0.0, 1.0));
	return (mix(tint, other, 0.5 + 0.5 * sin(middle.y * 0.9 - time() * 3.0)) * 0.75 + tint * 0.35 + 0.35 * f.w) * (1.0 - cut(r, length(at), soft)) * smoothstep(0.02, 0.10, r) * 0.95
	     + other * (1.0 - cut(under, length(at), soft)) * smoothstep(0.02, 0.10, under) * 0.35;
}

void main()
{
	vec2 p = world.xy;
	int kind = int(mood.x + 0.5);
	vec3 c = kind == 1 ? ripples(p) : kind == 2 ? flames(p) : kind == 3 ? pollen(p) : kind == 4 ? nebula(p) : kind == 5 ? squall(p) : kind == 6 ? frost(p) : kind == 7 ? gilding(p)
	       : kind == 8 ? tubes(p) : kind == 9 ? breath(p) : kind == 10 ? strokes(p) : kind == 11 ? smoke(p) : kind == 12 ? wake(p) : kind == 13 ? stillness(p) : kind == 14 ? figure(p)
	       : kind == 15 ? blow(p) : sound(p);
	colour = vec4(max(c, vec3(0.0)) * smoothstep(kAirHigh, kAirHigh - 3.0, p.y) * look.w * appearing(p.y) * over, 0.0);
}
