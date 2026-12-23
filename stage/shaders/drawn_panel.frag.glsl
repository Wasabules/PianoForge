// SPDX-License-Identifier: AGPL-3.0-or-later
// The places of the drawn moods, painted as the backgrounds of an animated film are: clear shapes, two or three tones
// each, light that comes from somewhere. A summer sky over fields, a festival by a river, a comet at nightfall, the
// tide at dusk, a magic circle in the clouds, a battlefield before the blow, a concert. What is struck lights them.
in vec3 world;
uniform sampler2D notesPicture;
uniform sampler2D keysMirrored;
uniform sampler3D cloud;
uniform sampler2D air;    // the waves of the strikes (air.frag.glsl)
uniform sampler2D airLit;
out vec4 colour;

vec4 noise(vec3 p) { return textureLod(cloud, p, 0.0); }
float time() { return misc.x; }
float onTwos() { return floor(misc.x * 12.0) / 12.0; }
float cut(float edge, float x, float soft) { return smoothstep(edge - soft, edge + soft, x); }
mat2 turn(float a) { float c = cos(a), s = sin(a); return mat2(c, -s, s, c); }

// A bank of cumulus: how deep inside it p is (above 0: in), heaped in round tops.
float heap(vec2 p, float foot, float tall, float seed)
{
	float towers = noise(vec3(p.x * 0.0085 + seed, 0.2, seed)).r, puffs = noise(vec3(p.x * 0.036 + seed * 3.0, p.y * 0.055, seed)).b, small = noise(vec3(p.x * 0.10, p.y * 0.14, seed + 0.4)).b;
	float top = foot + tall * smoothstep(0.34, 0.72, towers);
	return (top - p.y / mood.y) * 1.0 + (puffs - 0.45) * 0.17 + (small - 0.45) * 0.05;
}
// Its colours: lit from the upper left, cut in tones.
vec3 cumulus(vec3 c, vec2 p, float foot, float tall, float seed, vec3 lit, vec3 shade)
{
	float in_ = heap(p, foot, tall, seed);
	if (in_ < -0.01) return c;
	float toward = heap(p + vec2(-1.7, 2.1), foot, tall, seed), light = clamp((in_ - toward) * 6.0 - 0.10, -1.0, 1.0);
	vec3 k = mix(shade, lit, cut(0.10, light, 0.05));
	k = mix(k, mix(shade, lit, 0.55), cut(-0.12, light, 0.05) * (1.0 - cut(0.10, light, 0.05)));
	k = mix(k, c, smoothstep(0.35, 0.0, (p.y / mood.y - foot + 0.10) / 0.24) * 0.75); // its foot in the haze
	return mix(c, k, cut(0.0, in_, 0.006));
}
vec3 stars(vec2 p, float many, float size)
{
	vec3 c = vec3(0.0);
	for (int i = 0; i < 2; i++) {
		vec2 q = p / (size * (1.0 + 0.6 * float(i))) + float(i) * 9.1, id = floor(q);
		float h = hash(id);
		vec2 at = fract(q) - 0.5 - 0.7 * (vec2(fract(h * 71.0), fract(h * 113.0)) - 0.5);
		c += mix(vec3(0.65, 0.80, 1.0), vec3(1.0, 0.85, 0.70), fract(h * 19.0)) * step(1.0 - many, h) * (0.6 + 0.4 * sin(time() * (1.0 + 3.0 * fract(h * 31.0)) + h * 60.0)) * exp(-dot(at, at) * 520.0);
	}
	return c;
}

// The waves as they go over a water or a field that lies before us, up to `far` of the picture's height: from the keys, which
// are its near shore, away to the horizon. Where we look on it, and how much of them is seen there. (Across, it is the
// notes' plane that counts, not the panel's: a ring must be seen to leave its own key.)
vec2 before; // where the way from the eye goes through the notes' plane
vec3 ground(float up, float far, float high)
{
	float away = max(far - up, 0.0) / far, deep = 1.0 / max(away, 0.02) - 1.0;
	return vec3((before.x - eye.x) * (1.0 + deep * 0.35) + eye.x, kStrikeLine + deep * high, smoothstep(0.0, 0.12, away) * smoothstep(14.0, 8.0, deep * high));
}
// Rings on a water, drawn: a line of light on the side of a crest that faces the sky, a dark one behind it.
vec3 rings(vec3 c, vec3 g)
{
	const float e = 0.22;
	float before = airAt(air, g.xy + vec2(0.0, e)).z, behind = airAt(air, g.xy - vec2(0.0, e)).z, aside = airAt(air, g.xy + vec2(e, 0.0)).z - airAt(air, g.xy - vec2(e, 0.0)).z;
	vec4 l = airAt(airLit, g.xy), f = airAt(air, g.xy);
	float slope = (behind - before) * 0.8 + aside * 0.35, soft = 0.03 + fwidth(slope);
	vec3 tint = l.rgb / max(l.a, 1e-3);
	c = mix(c, c * 0.62, cut(0.16, -slope, soft) * g.z);
	c += (c * 0.6 + tint * 0.30 + 0.07) * cut(0.16, slope, soft) * g.z;
	c += (tint * 0.35 + 0.10) * cut(0.50, slope, soft) * g.z;
	// (and foam where two of them stand against each other)
	float foam = noise(vec3(g.x * 0.42 + 0.2 * noise(vec3(g.xy * 0.3, 0.8)).r, g.y * 0.20 - time() * 0.30, time() * 0.35)).g;
	return c + (tint * 0.5 + 0.5) * (0.6 * cut(0.62, f.w * (0.10 + 1.35 * foam), 0.04) + 0.4 * cut(0.80, f.w * (0.10 + 1.35 * foam), 0.04)) * g.z * 0.30;
}

vec3 summer(vec2 p, float up)
{
	vec3 c = mix(vec3(0.235, 0.470, 0.620), vec3(0.018, 0.105, 0.370), smoothstep(0.15, 1.0, up));
	float go = time() * 0.10;
	vec2 far = p + vec2(go * 0.5, 0.0), near = p + vec2(go, 0.0);
	float wisps = noise(vec3(p.x * 0.012 + go * 0.004, p.y * 0.075, 0.7)).g;
	c = mix(c, vec3(0.42, 0.56, 0.66), cut(0.60, wisps, 0.10) * 0.35 * smoothstep(0.5, 0.9, up));
	c = cumulus(c, far, 0.27, 0.22, 0.31, vec3(0.47, 0.56, 0.61), vec3(0.20, 0.36, 0.52));
	c = cumulus(c, near + 40.0, 0.12, 0.62, 0.77, vec3(0.74, 0.72, 0.66), vec3(0.22, 0.37, 0.55));
	// hills, then the field, the wind going over it
	for (int i = 0; i < 2; i++) {
		float f = float(i), hill = 0.275 - 0.055 * f + (noise(vec3(p.x * (0.013 + 0.008 * f) + f * 0.4, 0.3, 0.2)).r - 0.5) * 0.17;
		float trees = noise(vec3(p.x * 0.14, p.y * 0.16, 0.3 + f)).b;
		vec3 green = mix(vec3(0.060, 0.170, 0.170), vec3(0.035, 0.150, 0.060), f) * (0.70 + 0.55 * step(0.42, trees));
		c = mix(c, green, 1.0 - cut(hill + (trees - 0.5) * 0.030, up, 0.003));
	}
	float edge = 0.150 + 0.020 * sin(p.x * 0.11 + 1.0);
	if (up < edge + 0.03) {
		float blade = abs(fract(p.x * 1.7 + 0.25 * sin(time() * 1.8 + p.x * 0.3)) - 0.5), tips = edge + 0.030 * (0.5 - blade) * hash(vec2(floor(p.x * 1.7), 3.0));
		float deep = 1.0 / (0.16 + up), wind = noise(vec3(p.x * 0.020 * deep * 0.3 - time() * 0.045, up * 1.3, 0.15)).g;
		vec3 g = ground(up, 0.30, 5.0);
		wind += 0.22 * airAt(airLit, g.xy).a * g.z; // (and a gust from each strike)
		vec3 grass = mix(vec3(0.050, 0.190, 0.028), vec3(0.150, 0.340, 0.050), cut(0.50, wind, 0.03));
		grass = mix(grass, vec3(0.330, 0.470, 0.120), cut(0.63, wind, 0.02));
		float flower = hash(floor(p * vec2(2.4, 3.4))), fl = length(fract(p * vec2(2.4, 3.4)) - 0.5);
		grass = mix(grass, vec3(0.75, 0.72, 0.60), step(0.955, flower) * (1.0 - cut(0.16, fl, 0.05)));
		c = mix(c, grass * (0.55 + 2.6 * up), 1.0 - cut(tips, up, 0.003));
	}
	return c * 0.60;
}

// Fireworks: a few in the sky, each with its own time; and the sky, the roofs, the lanterns, again in the river.
vec3 bursts(vec2 p)
{
	vec3 c = vec3(0.0);
	for (int i = 0; i < 4; i++) {
		float f = float(i), beat = time() * (0.23 + 0.035 * f) + f * 0.37, id = floor(beat), t = fract(beat) * (1.0 / (0.23 + 0.035 * f)), h = hash(vec2(id, f + 5.0)), h2 = fract(h * 57.0);
		vec2 at = vec2(6.0 + 40.0 * h, mood.y * (0.46 + 0.24 * h2));
		float rise = 0.9;
		vec3 tint = h2 < 0.30 ? vec3(1.0, 0.55, 0.20) : h2 < 0.55 ? vec3(1.0, 0.18, 0.32) : h2 < 0.8 ? vec3(0.25, 0.75, 1.0) : vec3(0.55, 1.0, 0.40);
		if (t < rise) { // it goes up
			vec2 q = p - vec2(at.x + 0.3 * sin(t * 20.0) * (rise - t), at.y * (1.0 - sq(1.0 - t / rise)));
			c += vec3(1.0, 0.65, 0.30) * exp(-abs(q.x) * 7.0 - abs(q.y) * (q.y > 0.0 ? 7.0 : 0.9)) * 0.35;
			continue;
		}
		t -= rise;
		if (t > 2.8) continue;
		float wide = mood.y * (0.17 + 0.09 * fract(h * 13.0)), open = 1.0 - exp(-3.2 * t), die = exp(-t * 1.15) * smoothstep(2.8, 1.8, t);
		vec2 q = p - at + vec2(0.0, 0.55 * t * t);
		float l = length(q), a = atan(q.y, q.x);
		for (int ring = 0; ring < 2; ring++) {
			float n = ring == 0 ? 30.0 : 16.0, r = wide * open * (ring == 0 ? 1.0 : 0.55), k = a / 6.2832 * n + f, off = (fract(k) - 0.5) / n * 6.2832 * l;
			float tail = l < r ? exp((l - r) * 1.1 / (0.35 + t * 0.5)) : exp((r - l) * 9.0);
			float shine = exp(-abs(off) * 7.5) * tail * smoothstep(0.0, 0.5, l), twinkle = t > 1.0 ? 0.4 + 0.9 * step(0.5, fract(sin(floor(k) * 12.9 + floor(time() * 15.0)) * 437.5)) : 1.0;
			c += (ring == 0 ? tint : mix(tint.gbr, vec3(1.0, 0.9, 0.7), 0.5)) * shine * die * twinkle * 1.15;
		}
		c += tint * exp(-l * l / (wide * wide * 0.8)) * die * 0.10 + vec3(1.0, 0.9, 0.75) * exp(-l * l * 0.7) * exp(-t * 9.0) * 1.6;
	}
	return c;
}
vec3 shore(vec2 p, float up, vec3 light)
{
	vec3 c = mix(vec3(0.030, 0.020, 0.062), vec3(0.0030, 0.0050, 0.0210), smoothstep(0.22, 0.90, up)) + stars(p, 0.22, 2.2) * 0.35 * smoothstep(0.4, 0.8, up) + light;
	float x = p.x;
	float hill = 0.36 + (noise(vec3(x * 0.012, 0.6, 0.3)).r - 0.5) * 0.20;
	c = mix(c, vec3(0.0075, 0.0080, 0.0230) + light * 0.05, 1.0 - cut(hill, up, 0.003));
	// roofs, their eaves turned up; a tower of five; a gate
	float id = floor(x / 6.5), h = hash(vec2(id, 8.0)), s = (fract(x / 6.5) - 0.5) * 6.5, tall = 0.245 + 0.045 * h;
	float roof = tall + 0.045 * exp(-abs(s) * 1.1) + 0.0016 * s * s - 0.020 * step(2.9, abs(s));
	float in_ = 1.0 - cut(roof, up, 0.002);
	float t = (x - 41.0), storey = (up - 0.25) / 0.052, st = floor(storey), fs = fract(storey), wide = (2.9 - 0.36 * st) * (fs > 0.55 ? 1.0 + 0.55 * (1.0 - fs) : 0.52);
	in_ = max(in_, step(0.0, storey) * step(st, 4.5) * step(abs(t), wide));
	in_ = max(in_, step(abs(t), 0.09) * step(up, 0.57) * step(0.25, up));
	float g = x - 11.0;
	in_ = max(in_, step(abs(abs(g) - 1.9 - 0.5 * (0.40 - up)), 0.17) * step(up, 0.405));
	in_ = max(in_, step(abs(g), 3.1) * step(abs(up - 0.405 - 0.0018 * g * g), 0.0085) + step(abs(g), 2.3) * step(abs(up - 0.370), 0.0050));
	c = mix(c, vec3(0.0032, 0.0028, 0.0085) + light * 0.02, in_);
	vec2 win = vec2(x * 1.55, p.y * 1.9);
	c += vec3(0.42, 0.19, 0.050) * step(0.62, hash(floor(win) + 3.0)) * step(0.22, fract(win.x)) * step(0.35, fract(win.y)) * step(up, tall - 0.012) * step(0.200, up) * (0.7 + 0.3 * sin(floor(win.x) * 7.0)) * 0.55;
	return c;
}
vec3 festival(vec2 p, float up)
{
	const float bank = 0.200;
	vec3 c;
	if (up > bank)
		c = shore(p, up, bursts(p));
	else { // the river
		float deep = (bank - up) / bank, wave = (noise(vec3(p.x * 0.05, up * 3.5 - time() * 0.02, time() * 0.05)).r - 0.5) * (0.6 + 2.4 * deep);
		vec2 q = vec2(p.x + wave * 1.5, (2.0 * bank - up + wave * 0.02) * mood.y);
		q.y = (bank + (bank - up) * 2.6) * mood.y;
		c = shore(q, q.y / mood.y, bursts(q)) * vec3(0.55, 0.62, 0.80) * 0.75 + vec3(0.002, 0.003, 0.010);
		c += vec3(0.030, 0.035, 0.070) * cut(0.62, noise(vec3(p.x * 0.05, up * 9.0, time() * 0.04)).a, 0.02) * 0.5;
		c = rings(c, ground(up, bank, 9.0));
	}
	// lanterns on their lines, near
	for (int i = 0; i < 2; i++) {
		float f = float(i), span = 17.0 + 5.0 * f, u = fract(p.x / span + 0.3 * f), line = 0.985 - 0.085 * f - 0.34 * u * (1.0 - u) * (0.55 - 0.15 * f) + 0.004 * sin(time() * 0.9 + f * 2.0);
		c = mix(c, vec3(0.004), step(abs(up - line), 0.0014));
		float every = 2.1, id = floor(p.x / every), x = (fract(p.x / every) - 0.5) * every, uu = fract((id + 0.5) * every / span + 0.3 * f);
		float y = (up - (0.985 - 0.085 * f - 0.34 * uu * (1.0 - uu) * (0.55 - 0.15 * f) + 0.004 * sin(time() * 0.9 + f * 2.0))) * mood.y + 0.62;
		float l = length(vec2(x + 0.05 * sin(time() * 1.3 + id), y * 0.86)) / 0.46;
		vec3 paper = mod(id, 2.0) < 0.5 ? vec3(0.85, 0.13, 0.045) : vec3(0.90, 0.52, 0.22);
		c = mix(c, paper * (0.35 + 0.95 * exp(-l * l * 1.8)) * (0.85 + 0.15 * cut(0.3, abs(fract(y * 4.5) - 0.5), 0.1)), (1.0 - cut(1.0, l, 0.05)) * 0.95);
		c += paper * 0.070 * exp(-l * 0.75);
	}
	return c;
}

vec3 nightfall(vec2 p, float up)
{
	vec3 c = mix(vec3(0.330, 0.115, 0.070), vec3(0.140, 0.045, 0.125), smoothstep(0.26, 0.45, up));
	c = mix(c, vec3(0.022, 0.028, 0.115), smoothstep(0.40, 0.70, up));
	c = mix(c, vec3(0.0040, 0.0080, 0.0420), smoothstep(0.65, 1.0, up));
	c += stars(p, 0.42, 1.5) * 0.60 * smoothstep(0.42, 0.85, up);
	// the comet, its two tails, what has broken off it
	vec2 at = vec2(30.0, 0.55 * mood.y), way = normalize(vec2(0.80, 0.42));
	for (int i = 0; i < 4; i++) {
		float f = float(i), size = i == 0 ? 1.0 : 0.30 - 0.05 * f;
		vec2 q = p - at - (i == 0 ? vec2(0.0) : vec2(-1.9 * f + 0.6, -1.15 * f + 0.4 * sin(f * 9.0)) * (1.0 + 0.02 * sin(time() * 0.3)));
		float l = dot(q, way), s = dot(q, vec2(-way.y, way.x)), bend = 0.010 * l * l * size, reach = 21.0 * size;
		float along = l > 0.0 ? exp(-l / reach) * smoothstep(-0.2, 0.6, l) : 0.0, fine = 0.65 + 0.6 * noise(vec3(s * 0.12, l * 0.012 - time() * 0.02, 0.4 + f * 0.1)).g;
		c += vec3(0.20, 0.52, 0.85) * along * exp(-sq(s / (0.32 + 0.060 * l))) * fine * 0.75 * size;
		c += vec3(0.75, 0.24, 0.42) * along * exp(-sq((s - bend - 0.05 * l) / (0.25 + 0.090 * l))) * fine * 0.50 * size;
		c += vec3(0.9, 0.97, 1.0) * (1.8 * exp(-dot(q, q) * (i == 0 ? 7.0 : 30.0)) + 0.30 * exp(-length(q) * (i == 0 ? 1.1 : 4.0))) * (1.0 + 0.6 * pulse.w);
	}
	// long clouds, lit from under
	float band = noise(vec3(p.x * 0.010 + time() * 0.0015, p.y * 0.085, 0.55)).g, below = noise(vec3(p.x * 0.010 + time() * 0.0015, p.y * 0.085 - 0.05, 0.55)).g;
	c = mix(c, mix(vec3(0.075, 0.035, 0.105), vec3(0.52, 0.175, 0.130), cut(0.0, band - below, 0.02)), cut(0.57, band, 0.03) * smoothstep(0.80, 0.50, up) * 0.85);
	// mountains around a lake, the town's lights on its shore
	const float lake = 0.165;
	float x = p.x, y = up > lake ? up : 2.0 * lake - up + (noise(vec3(x * 0.06, up * 6.0, time() * 0.04)).r - 0.5) * 0.02;
	float hill = 0.300 + (noise(vec3(x * 0.014, 0.1, 0.8)).r - 0.5) * 0.24 + (noise(vec3(x * 0.055, 0.5, 0.2)).g - 0.5) * 0.035, front = 0.215 + (noise(vec3(x * 0.021, 0.7, 0.4)).r - 0.5) * 0.11;
	vec3 land = mix(c, vec3(0.034, 0.018, 0.062), 1.0 - cut(hill, y, 0.003));
	land = mix(land, vec3(0.010, 0.0075, 0.028), 1.0 - cut(front, y, 0.003));
	vec2 town = vec2(x * 1.3, y * 95.0);
	float lit = step(0.70, hash(floor(town) + 1.0)) * smoothstep(front - 0.005, front - 0.03, y) * step(y, front) * exp(-dot(fract(town) - 0.5, fract(town) - 0.5) * 14.0);
	land += vec3(0.95, 0.55, 0.22) * lit * 0.75;
	if (up < lake) {
		float glint = cut(0.60, noise(vec3(x * 0.035, up * 11.0, time() * 0.05)).a, 0.03);
		land = land * vec3(0.55, 0.60, 0.80) + vec3(0.110, 0.040, 0.055) * (0.35 + 0.65 * glint) * smoothstep(0.0, lake, up);
		land = rings(land, ground(up, lake, 9.0));
	}
	return land * 0.85;
}

vec3 dusk(vec2 p, float up)
{
	vec3 c = mix(vec3(0.300, 0.150, 0.130), vec3(0.085, 0.105, 0.210), smoothstep(0.36, 0.68, up));
	c = mix(c, vec3(0.020, 0.045, 0.130), smoothstep(0.62, 1.0, up)) + stars(p, 0.20, 2.0) * 0.30 * smoothstep(0.6, 0.95, up);
	vec2 go = p + vec2(time() * 0.06, 0.0);
	c = cumulus(c, go + 13.0, 0.36, 0.34, 0.62, vec3(0.42, 0.235, 0.205), vec3(0.105, 0.095, 0.185));
	return cumulus(c, go * 1.05 + 71.0, 0.34, 0.17, 0.21, vec3(0.36, 0.20, 0.19), vec3(0.085, 0.085, 0.165));
}
vec3 tide(vec2 p, float up)
{
	const float sea = 0.355;
	float away = max(sea - up, 0.0), ripple = (noise(vec3(p.x * 0.030 / (0.12 + away), up * 5.0, time() * 0.035)).r - 0.5);
	float y = up > sea ? up : 2.0 * sea - up + ripple * 0.05 * smoothstep(0.0, 0.1, away);
	vec3 c = dusk(vec2(p.x + (up > sea ? 0.0 : ripple * 1.6), y * mood.y), y);
	// a little train that goes by, far, its windows lit; the poles along its line
	float at = mod(time() * 1.25, 120.0) - 34.0, x = p.x - at, car = floor(x / 7.6), s = fract(x / 7.6) * 7.6, high = (y - sea) * mood.y;
	float body = step(0.0, x) * step(car, 1.5) * step(0.25, s) * step(high, 2.05 - 0.10 * step(7.1, s) - 0.10 * step(s, 0.65)) * step(0.35, high);
	c = mix(c, vec3(0.050, 0.020, 0.035), body);
	c = mix(c, vec3(1.0, 0.62, 0.26) * 0.85, body * step(0.95, high) * step(high, 1.62) * step(0.16, abs(fract((s - 0.25) / 1.21) - 0.5) * -1.0 + 0.5) * step(0.6, s) * step(s, 7.0));
	float pole = abs(mod(p.x, 9.5) - 4.75), wire = high - 3.5 - 0.035 * sq(pole - 4.75) + 0.8;
	c = mix(c, vec3(0.030, 0.022, 0.050), max(step(pole, 0.055) * step(high, 3.7), step(pole, 0.55) * step(abs(high - 3.4), 0.05)) * 0.85);
	c = mix(c, vec3(0.030, 0.022, 0.050), step(abs(high - 0.30), 0.055) * 0.8); // the rails, just over the water
	if (up < sea) {
		c = mix(c * vec3(0.72, 0.80, 0.92), vec3(0.020, 0.050, 0.110), smoothstep(0.0, sea, away) * 0.65);
		c += vec3(0.36, 0.25, 0.23) * cut(0.64, noise(vec3(p.x * 0.012 / (0.10 + away), up * 14.0, time() * 0.045)).a, 0.02) * 0.30 * smoothstep(0.0, 0.03, away);
		c = rings(c, ground(up, sea, 11.0));
	}
	c += vec3(0.30, 0.16, 0.13) * exp(-abs(up - sea) * 90.0) * 0.35;
	return c * 0.72;
}

float line(float d, float w) { return exp(-abs(d) / w); }
vec3 circle(vec2 p, float up)
{
	vec3 c = mix(vec3(0.165, 0.050, 0.120), vec3(0.030, 0.022, 0.110), smoothstep(0.05, 0.85, up));
	c = mix(c, c * 1.5 + vec3(0.030, 0.010, 0.030), cut(0.56, noise(vec3(p.x * 0.012 + time() * 0.002, p.y * 0.030, 0.2)).g, 0.12) * 0.6);
	c += stars(p, 0.40, 1.9) * 0.45;
	for (int i = 0; i < 2; i++) { // large stars that twinkle, four rays
		float size = 6.5 - 2.4 * float(i);
		vec2 q = p / size + float(i) * 4.7, id = floor(q);
		float h = hash(id + 2.0), beat = pow(0.5 + 0.5 * sin(time() * (0.6 + h) + h * 50.0), 4.0);
		vec2 a = abs(fract(q) - 0.5 - 0.5 * (vec2(fract(h * 71.0), fract(h * 113.0)) - 0.5));
		c += mix(vec3(1.0, 0.75, 0.90), vec3(0.70, 0.90, 1.0), fract(h * 9.0)) * step(0.58, h) * beat * (exp(-a.x * 60.0 - a.y * 9.0) + exp(-a.y * 60.0 - a.x * 9.0)) * 0.8;
	}
	vec2 m = p - vec2(44.0, 0.66 * mood.y); // the crescent
	float moon = (1.0 - cut(1.0, length(m) / 2.3, 0.02)) * cut(1.0, length(m - vec2(1.0, 0.45)) / 2.05, 0.02);
	c = mix(c, vec3(0.95, 0.78, 0.50), moon * 0.85);
	c += vec3(0.20, 0.12, 0.09) * exp(-length(m) * 0.45) * 0.5;
	// the circle: rings, two triangles, a star that turns the other way, signs around
	vec2 q = (p - vec2(26.0, 0.43 * mood.y)) / (0.34 * mood.y);
	float l = length(q), a = atan(q.y, q.x) + time() * 0.10, w = 0.0050, on = 0.0;
	on += line(l - 1.0, w) + line(l - 0.93, w * 0.7) + line(l - 0.62, w * 0.7) + 0.7 * line(l - 0.30, w * 0.7);
	for (int k = 0; k < 2; k++) {
		vec2 r = turn(time() * 0.10 + 3.14159 * float(k)) * q;
		float three = max(-r.y, max(0.866 * r.x + 0.5 * r.y, -0.866 * r.x + 0.5 * r.y));
		on += line(three - 0.465, w * 0.8) * step(l, 0.95);
	}
	vec2 r5 = turn(-time() * 0.17) * q;
	float k5 = 1.2566, a5 = abs(mod(atan(r5.x, r5.y) + 0.5 * k5, k5) - 0.5 * k5);
	on += line(l * (cos(a5) + 1.38 * sin(a5)) - 0.60, w * 0.8) * step(l, 0.61);
	float sign_ = a / 6.2832 * 36.0, id = floor(sign_);
	vec2 g = vec2(fract(sign_) - 0.5, (l - 0.965) / 0.030);
	on += step(abs(g.y), 0.8) * step(abs(g.x), 0.30) * step(0.45, hash(floor(vec2(g.x * 6.0 + 9.0, g.y * 2.5 + 9.0)) + id)) * 0.7;
	c += (vec3(0.85, 0.38, 0.72) * 0.20 + pulse.rgb * 0.55 + vec3(0.20) * pulse.w) * on * (0.85 + 0.15 * sin(time() * 2.0));
	c += (vec3(0.10, 0.03, 0.08) + pulse.rgb * 0.10) * exp(-l * l * 1.6);
	c = cumulus(c, p + vec2(time() * 0.12, 0.0), 0.00, 0.15, 0.44, vec3(0.42, 0.20, 0.32), vec3(0.150, 0.065, 0.175));
	return c * 0.80;
}

vec3 battle(vec2 p, float up)
{
	float t = onTwos();
	vec2 q = (p - vec2(26.0, 0.10 * mood.y)) / mood.y;
	float l = length(q), a = atan(q.y, q.x);
	vec3 c = mix(vec3(0.034, 0.012, 0.040), vec3(0.0040, 0.0045, 0.0170), smoothstep(0.10, 0.90, up));
	// clouds of dust that turn around the place, in tones
	float storm_ = noise(vec3(p.x * 0.013 + time() * 0.010, p.y * 0.030 - time() * 0.004, time() * 0.008)).g;
	c = mix(c, vec3(0.060, 0.024, 0.056) + pulse.rgb * 0.05, cut(0.52, storm_, 0.02));
	c = mix(c, vec3(0.105, 0.045, 0.075) + pulse.rgb * 0.12, cut(0.64, storm_, 0.015));
	// the lines of speed: from the edges to what happens, at each blow
	float ray = noise(vec3(a * 2.3 + floor(t * 12.0) * 0.37, 0.4, 0.1)).a * 0.6 + hash(vec2(floor(a * 70.0), floor(t * 12.0))) * 0.55;
	float speed = cut(0.80 - 0.10 * pulse.w, ray, 0.02) * smoothstep(0.42, 0.95, l);
	c += (pulse.rgb * 0.45 + vec3(0.22) * pulse.w) * speed + vec3(0.016, 0.014, 0.030) * speed;
	c += (pulse.rgb * 0.30 + vec3(0.050, 0.018, 0.055)) * exp(-l * 3.6);
	// rocks: a jagged land, and pieces of it that have left the ground
	for (int i = 0; i < 3; i++) {
		float f = float(i), x = p.x * (0.18 + 0.09 * f) + f * 7.3, k = floor(x), s = fract(x), h0 = hash(vec2(k, f)), h1 = hash(vec2(k + 1.0, f));
		float ridge = 0.24 - 0.065 * f + 0.14 * mix(h0, h1, s) + 0.045 * abs(fract(x * 2.7) - 0.5) - 0.05;
		vec3 rock = mix(vec3(0.030, 0.014, 0.034), vec3(0.0060, 0.0035, 0.0100), f * 0.5);
		rock += (pulse.rgb * 0.10 + vec3(0.012, 0.005, 0.012)) * step(0.5, fract(x * 1.35 + up * 3.0)) * (1.0 - 0.3 * f);
		c = mix(c, rock, 1.0 - cut(ridge, up, 0.002));
	}
	for (int i = 0; i < 9; i++) {
		float f = float(i), h = hash(vec2(f, 3.0)), h2 = fract(h * 17.0);
		vec2 at = vec2(3.0 + 5.8 * f, mood.y * (0.30 + 0.34 * h2) + 0.35 * sin(time() * (0.5 + 0.4 * h) + f) + 0.8 * pulse.w);
		vec2 r = turn(0.5 * sin(time() * 0.25 + f) + h * 6.0) * (p - at);
		float d = max(max(abs(r.x), abs(r.y) * 1.35), (abs(r.x) + abs(r.y)) * 0.80 + 0.12 * r.x) - (0.35 + 0.75 * h);
		vec3 rock = mix(vec3(0.014, 0.008, 0.020), vec3(0.070, 0.034, 0.060) + pulse.rgb * 0.16, step(r.x * 0.7, r.y - 0.08));
		c = mix(c, rock, 1.0 - cut(0.0, d, 0.04));
	}
	return c;
}

vec3 concert(vec2 p, float up)
{
	vec3 c = vec3(0.0030, 0.0028, 0.0060);
	float x = p.x - 26.0, haze = 0.45 + 1.0 * noise(vec3(p.x * 0.020 + time() * 0.012, p.y * 0.030, time() * 0.014)).g;
	// the wall of screens: bars that jump with what is played
	float wall = step(abs(x), 17.5) * step(0.255, up) * step(up, 0.765);
	vec2 cell = vec2(p.x * 1.1, up * 62.0), id = floor(cell);
	float beat = 0.30 + 0.45 * noise(vec3(id.x * 0.061, time() * 0.23, 0.2)).r + 0.25 * sin(id.x * 0.7 + time() * 2.1) * 0.5 + 0.30 * pulse.w * hash(vec2(id.x, floor(time() * 9.0)));
	float bar = step((up - 0.255) / 0.51, beat * 0.80), led = step(0.16, fract(cell.x)) * step(0.22, fract(cell.y));
	vec3 hue = 0.5 + 0.5 * cos(6.2832 * (vec3(0.0, 0.33, 0.67) + 0.012 * p.x + 0.55 * up - time() * 0.05));
	c += wall * led * (hue * hue * (0.018 + 0.150 * bar) + pulse.rgb * 0.035);
	c += vec3(0.05, 0.05, 0.08) * step(abs(abs(x) - 17.8), 0.16) * step(0.255, up) * step(up, 0.78);
	// the beams: from the rig, sweeping; two colours that answer
	for (int i = 0; i < 8; i++) {
		float f = float(i), from = -23.0 + 6.57 * f, swing = 0.55 * sin(time() * (0.42 + 0.05 * f) + f * 1.3) - from * 0.012;
		vec2 q = vec2(x - from, (0.955 - up) * mood.y);
		float s = q.x - q.y * tan(swing), wide = 0.10 + 0.075 * q.y, on = 0.45 + 0.55 * sin(time() * 1.1 + f * 2.4);
		vec3 tint = mod(f, 2.0) < 0.5 ? mix(vec3(0.10, 0.45, 1.0), pulse.rgb, 0.35) : mix(vec3(1.0, 0.12, 0.55), pulse.rgb, 0.35);
		c += tint * step(0.0, q.y) * exp(-sq(s / wide)) * exp(-q.y * 0.050) * haze * (0.045 + 0.20 * max(on, 0.0) + 0.22 * pulse.w);
		c += (tint + 0.5) * exp(-dot(q, q) * 6.0) * 0.9;
	}
	float truss = step(abs(up - 0.962), 0.014) * (0.35 + 0.65 * step(0.5, fract(p.x * 0.5 + (up - 0.948) * 18.0)));
	c = mix(c, vec3(0.016, 0.016, 0.024), truss);
	// the public: heads, arms up, sticks of light that go with the music
	for (int i = 0; i < 3; i++) {
		float f = float(i), size = 1.15 + 0.45 * f, k = p.x / size + f * 0.37, who = floor(k), h = hash(vec2(who, f + 11.0)), s = (fract(k) - 0.5) * size;
		float jump = 0.016 * abs(sin(time() * 3.1 + h * 1.2)) * (0.5 + pulse.w), row = 0.205 - 0.062 * f + 0.020 * h + jump, y = (up - row) * mood.y;
		float arm = sin(time() * 1.55 + 0.5 * h) * 0.28;
		vec2 stick = vec2(s - 0.30 * size + arm * (y - 0.4), y);
		vec3 tint = fract(h * 7.0) < 0.5 ? vec3(0.15, 0.65, 1.0) : fract(h * 7.0) < 0.75 ? vec3(1.0, 0.22, 0.60) : vec3(0.65, 1.0, 0.25);
		c += tint * step(0.42, h) * exp(-abs(stick.x) * 11.0) * step(0.7, y) * step(y, 1.9 + 0.3 * f) * (0.75 + 0.6 * pulse.w) * (0.6 + 0.2 * f);
		float head = length(vec2(s, y)) - 0.34 * size, body = max(abs(s) - 0.52 * size + 0.10 * max(y + 0.9, 0.0), y + 0.42);
		c = mix(c, vec3(0.0030, 0.0026, 0.0055) * (1.6 - 0.4 * f) + (hue * 0.004 + pulse.rgb * 0.010) * exp(-max(-head, 0.0) * 9.0), 1.0 - cut(0.0, min(head, body), 0.03));
	}
	return c;
}

void main()
{
	vec3 v = normalize(world - eye.xyz);
	float f = min((0.045 + 0.955 * pow(1.0 - abs(v.z), 5.0)) * 2.4, 1.0) * look.x;
	vec2 at = gl_FragCoord.xy / misc.yz, p = world.xy + (world.xy - eye.xy) * 0.35; // further away than the panel
	float up = max(world.y, 0.0);
	int kind = int(mood.x + 0.5);
	before = eye.xy + (world.xy - eye.xy) * ((kNotes - eye.z) / (world.z - eye.z)); // (it is seen through the waves)
	p -= airAt(air, before).xy * (kind == 13 ? 0.0 : kind == 15 ? 1.3 : 0.6);
	float height = clamp((world.y - (kind == 13 ? 0.0 : airAt(air, before).y * 0.6)) / mood.y, 0.0, 1.0);
	vec3 c = kind == 10 ? summer(p, height) : kind == 11 ? festival(p, height) : kind == 12 ? nightfall(p, height) : kind == 13 ? tide(p, height)
	       : kind == 14 ? circle(p, height) : kind == 15 ? battle(p, height) : concert(p, height);
	c = max(c, vec3(0.0)) + (notesAt(notesPicture, world.xy, 4.0).rgb * 0.045 + notesAt(notesPicture, world.xy, 11.0).rgb * 0.075) * (kind == 10 ? 0.4 : 1.0);
	c += pulse.rgb * 0.012 * exp(-height * 2.5);
	c += textureLod(keysMirrored, at, 2.0 + min(up * 0.5, 3.0)).rgb * exp(-up * 0.55) * f * 0.5;
	colour = vec4(c, 1.0);
}
