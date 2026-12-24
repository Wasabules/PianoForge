// SPDX-License-Identifier: AGPL-3.0-or-later
// What the places behind the piano share (put before each place_*.frag.glsl, which gives `vec3 place()`): a world seen as
// through a window, by the way that goes into it from where one stands (place.cpp). It is drawn once a picture, apart, then
// seen in the panel (window.frag.glsl), so that it may hold as much as it likes whatever the smoothing.
layout(std140) uniform PlaceBlock {
	vec4 standing;     // where one stands: x to the right, y up, z away, in metres; how much of it is seen, a tangent
	vec4 facing;       // which way (its cosine, its sine), the height of the horizon in the window, how much is being played
	vec4 framing;      // the window's foot in the picture, the picture's shape (wide over tall); of one's own picture, its shape (0: none), how much
	                   // the camera wanders
	vec4 flash;        // what bursts there, as a light on all of it
	vec4 spread;       // what the picture of the far away covers: how wide each way, from where up to where (tangents)
	vec4 happening[16];
};
#if !defined(GROUND) && !defined(FAR)
in vec3 world;
#endif
uniform sampler3D cloud;
uniform sampler2D air;     // the waves of the strikes
uniform sampler2D airLit;
uniform sampler2D distant; // what flies behind all that is solid there
uniform sampler2D map;     // the ground of the places that have one (`mapped`), drawn once
uniform sampler2D farAway; // what is far (`beyond`), drawn a strip at a time
out vec4 colour;

vec3 from, way; // the way from the eye
vec2 q;         // where it goes through the window: 0 to 1 from its foot to its top, x from its middle
float thin;     // how wide a pixel is, a metre away

float time() { return misc.x; }
float energy() { return facing.w; }
vec4 noise(vec3 p) { return textureLod(cloud, p, 0.0); }
float cut(float edge, float x, float soft) { return smoothstep(edge - soft, edge + soft, x); }
mat2 turn(float a) { float c = cos(a), s = sin(a); return mat2(c, -s, s, c); }
vec3 hsvLike(float u) { return 0.5 + 0.5 * cos(6.2832 * (vec3(0.0, 0.33, 0.67) + u)); }
float line(float d, float w) { return exp(-abs(d) / w); }
vec2 hash2(vec2 p) { return fract(sin(vec2(dot(p, vec2(127.1, 311.7)), dot(p, vec2(269.5, 183.3)))) * 43758.5453); }

vec3 wayOf(vec2 at)
{
	vec3 d = vec3(at.x * standing.w, (at.y - facing.z) * standing.w, 1.0);
	d.xz = vec2(facing.x * d.x + facing.y * d.z, facing.x * d.z - facing.y * d.x);
	return normalize(d);
}
vec2 seenAt(vec3 d) // where in the window something is seen that lies that way
{
	vec2 f = vec2(facing.x * d.x - facing.y * d.z, max(facing.y * d.x + facing.x * d.z, 1e-3));
	return vec2(f.x, d.y) / (f.y * standing.w) + vec2(0.0, facing.z);
}
vec4 beyondAt(vec3 d) // what is far that way: its colour, how much it hides of what is behind it
{
	vec2 p = d.xy / max(d.z, 0.05);
	return textureLod(farAway, vec2(p.x / spread.x * 0.5 + 0.5, (p.y - spread.y) / (spread.z - spread.y)), 0.0);
}
vec3 distantAt(vec2 at)
{
	return texture(distant, vec2(at.x * (1.0 - framing.x) / framing.y + 0.5, framing.x + at.y * (1.0 - framing.x))).rgb;
}

// Stars, by where one looks: `size` of the sky each has for itself, a tangent.
vec3 stars(vec3 d, float many, float size)
{
	vec2 p = d.xy / max(d.z, 0.05);
	vec3 c = vec3(0.0);
	for (int i = 0; i < 3; i++) {
		vec2 u = p / (size * (0.55 + 0.55 * float(i))) + float(i) * 9.1, id = floor(u), h = hash2(id), at = fract(u) - 0.5 - 0.7 * (h - 0.5);
		float k = hash(id + 3.7), big = 0.4 + 2.4 * pow(fract(k * 91.0), 6.0), beat = 0.65 + 0.35 * sin(time() * (1.0 + 4.0 * h.x) + h.y * 60.0);
		float wide = max(thin / (size * (0.55 + 0.55 * float(i))) * 0.9, 0.022 * sqrt(big));
		c += mix(vec3(0.60, 0.78, 1.0), vec3(1.0, 0.82, 0.64), fract(k * 19.0)) * step(1.0 - many, k) * beat * big * exp(-dot(at, at) / (wide * wide));
	}
	return c;
}

// Where a way goes into a box and out of it (x above y: it misses it), by which face (n).
vec2 boxWay(vec3 o, vec3 d, vec3 h, out vec3 n)
{
	vec3 m = 1.0 / d, a = -m * o, k = abs(m) * h, t1 = a - k, t2 = a + k;
	n = -sign(d) * step(t1.yzx, t1.xyz) * step(t1.zxy, t1.xyz);
	return vec2(max(t1.x, max(t1.y, t1.z)), min(t2.x, min(t2.y, t2.z)));
}
// The same of a ball.
vec2 ballWay(vec3 o, vec3 d, float r)
{
	float b = dot(o, d), k = b * b - dot(o, o) + r * r;
	if (k < 0.0) return vec2(1e9, -1e9);
	k = sqrt(k);
	return vec2(-b - k, -b + k);
}
// How far a way passes from something that stands upright at p (x, z), and how far along it.
vec2 pastPost(vec3 o, vec3 d, vec2 p)
{
	vec2 to = p - o.xz;
	float l2 = max(dot(d.xz, d.xz), 1e-6), t = dot(to, d.xz) / l2;
	return vec2(abs(to.x * d.z - to.y * d.x) / sqrt(l2), t);
}

// The same, to which side of it (below 0: to its left): what turns its face to us, as a tower or a tree does, is drawn so.
vec2 passes(vec3 o, vec3 d, vec2 p)
{
	vec2 to = p - o.xz;
	float l2 = max(dot(d.xz, d.xz), 1e-6);
	return vec2((d.x * to.y - d.z * to.x) / sqrt(l2), dot(to, d.xz) / l2);
}
// How far a way passes from a line of light that goes from `a` along `b` (a unit), for `far` metres; and how far along each.
vec3 passesRay(vec3 o, vec3 d, vec3 a, vec3 b, float far)
{
	vec3 w = o - a;
	float db = dot(d, b), k = max(1.0 - db * db, 1e-5), s = clamp((dot(w, b) - db * dot(w, d)) / k, 0.0, far), t = max(dot(a + b * s - o, d), 0.0);
	return vec3(length(o + d * t - a - b * s), t, s);
}
// A lamp's ray in the smoke of a hall.
float ray(vec3 o, vec3 d, vec3 a, vec3 b, float far, float wide, float open, float until)
{
	vec3 m = passesRay(o, d, a, b, far);
	if (m.y > until) return 0.0;
	float w = wide + open * m.z;
	return exp(-sq(m.x / w)) * (wide / w) * smoothstep(far, far * 0.3, m.z);
}

// A rock: a box with its corners struck off, in its own turn.
bool rockMet(vec3 o, vec3 d, vec3 at, float size, vec3 h, float turned, out float t, out vec3 n)
{
	vec3 oo = o - at;
	float b = dot(oo, d), k = b * b - dot(oo, oo) + size * size * 1.5;
	if (k < 0.0 || b > 0.0) return false;
	oo.xz *= turn(turned); oo.xy *= turn(turned * 0.7 + h.x * 6.0);
	d.xz *= turn(turned); d.xy *= turn(turned * 0.7 + h.x * 6.0);
	float in_ = -1e9, out_ = 1e9;
	n = vec3(0.0);
	for (int i = 0; i < 9; i++) {
		vec3 m = i < 3 ? vec3(i == 0, i == 1, i == 2) : normalize(vec3(i % 2 == 0 ? 1.0 : -1.0, i % 3 == 0 ? 0.9 : -0.8, i > 5 ? 1.0 : -0.9) + 0.6 * (fract(h * (3.0 + float(i))) - 0.5));
		float w = size * (i < 3 ? mix(0.45, 1.0, fract(h.x * 5.0 + float(i) * 0.37)) : 0.78), dn = dot(d, m), on = dot(oo, m), t1 = (-on - w * sign(dn)) / dn, t2 = (-on + w * sign(dn)) / dn;
		if (t1 > in_) { in_ = t1; n = -m * sign(dn); }
		out_ = min(out_, t2);
	}
	if (in_ > out_ || in_ < 0.0) return false;
	n.xy *= turn(-turned * 0.7 - h.x * 6.0); n.xz *= turn(-turned);
	t = in_;
	return true;
}

// Mountains: crests that carry smaller ones on their sides, each as sharp as the one that it stands on is high. `f`: how
// many of the largest there are to a metre.
float crestsAt(vec2 p, float f)
{
	p += (vec2(noise(vec3(p * f * 1.5, 0.3)).r, noise(vec3(p * f * 1.5, 0.8)).r) - 0.5) * 0.11 / f;
	float sum = 0.0, big = 0.52, on = 1.0;
	for (int i = 0; i < 6; i++) {
		float c = 1.0 - clamp(abs(noise(vec3(p * f, 0.13 + 0.17 * float(i))).r - 0.5) * 3.6, 0.0, 1.0);
		c *= c;
		sum += big * on * c;
		on = clamp(c * 1.7, 0.0, 1.0);
		big *= 0.50;
		f *= 2.07;
		p = mat2(0.80, 0.60, -0.60, 0.80) * p;
	}
	return sum;
}

// Clouds heaped on a floor, with a depth: how far inside one a point is (above 0: in it), in their own puffs.
struct Heap { float base, tall, many, puff, seed, go; };
float heapIn(vec3 p, Heap h)
{
	vec3 u = p / h.puff;
	u.x += h.go;
	float towers = noise(vec3(u.x * 0.040, h.seed, u.z * 0.040)).r, wide = noise(vec3(u.x * 0.013, h.seed + 0.5, u.z * 0.013)).r;
	float y = (p.y - h.base) / h.puff, much = smoothstep(0.80 - 0.55 * h.many, 0.86, wide * 0.55 + towers * 0.60);
	float f = h.tall * much * much - 0.35 - y;
	if (f < -1.3 || y < -0.5) return min(f, -0.3);
	f += (noise(u * 0.105 + h.seed).b - 0.40) * 1.7 + (noise(u * 0.27 + h.seed).b - 0.42) * 0.65;
	return min(f, 0.25 + y * 2.0);
}
// The first of them met from `t0` to `t1`: how far (below 0: none).
float heapMet(vec3 o, vec3 d, float t0, float t1, Heap h, int steps)
{
	float high = h.base + (h.tall + 1.6) * h.puff, low = h.base - 0.5 * h.puff;
	if (d.y > 1e-4) { t0 = max(t0, (low - o.y) / d.y); t1 = min(t1, (high - o.y) / d.y); }
	else if (d.y < -1e-4) { t0 = max(t0, (high - o.y) / d.y); t1 = min(t1, (low - o.y) / d.y); }
	if (t1 <= t0) return -1.0;
	float grow = pow(t1 / max(t0, 1.0), 1.0 / float(steps)) - 1.0, t = max(t0, 1.0), before = t;
	for (int i = 0; i < steps && t < t1; i++) {
		float in_ = heapIn(o + d * t, h);
		if (in_ > 0.0) {
			for (int k = 0; k < 5; k++) { float m = 0.5 * (before + t); if (heapIn(o + d * m, h) > 0.0) t = m; else before = m; }
			return t;
		}
		before = t;
		t += max(t * grow, -(in_ + 1.0) * h.puff * 0.55); // (where the sky is empty, by great strides)
	}
	return -1.0;
}
// How lit it is there, 0 to 1, by a light that way.
float heapLit(vec3 p, vec3 sun, Heap h)
{
	float a = heapIn(p + sun * h.puff * 0.55, h), b = heapIn(p + sun * h.puff * 1.9, h);
	return clamp(0.62 - 0.55 * a - 0.20 * max(b, -0.5), 0.0, 1.0);
}

// The waves of the strikes as they go over a water that lies before us, up to the horizon: from the keys, its near shore.
vec2 before; // where the way from the eye goes through the notes' plane
vec3 ground(float up, float far, float high)
{
	float away = max(far - up, 0.0) / far, deep = 1.0 / max(away, 0.02) - 1.0;
	return vec3((before.x - eye.x) * (1.0 + deep * 0.35) + eye.x, kStrikeLine + deep * high, smoothstep(0.0, 0.12, away) * smoothstep(14.0, 8.0, deep * high));
}
// How a water leans there because of them (x, and away).
vec2 rippled(vec3 g)
{
	const float e = 0.22;
	return vec2(airAt(air, g.xy + vec2(e, 0.0)).z - airAt(air, g.xy - vec2(e, 0.0)).z, airAt(air, g.xy + vec2(0.0, e)).z - airAt(air, g.xy - vec2(0.0, e)).z) * g.z;
}
// Rings on it, drawn: a line of light on the side of a crest that faces the sky, a dark one behind it, foam where two stand.
vec3 rings(vec3 c, vec3 g)
{
	vec2 lean = rippled(g);
	vec4 l = airAt(airLit, g.xy), f = airAt(air, g.xy);
	float slope = -lean.y * 0.8 + lean.x * 0.35, soft = 0.03 + fwidth(slope);
	vec3 tint = l.rgb / max(l.a, 1e-3);
	c = mix(c, c * 0.62, cut(0.16, -slope, soft) * g.z);
	c += (c * 0.6 + tint * 0.30 + 0.07) * cut(0.16, slope, soft) * g.z + (tint * 0.35 + 0.10) * cut(0.50, slope, soft) * g.z;
	float foam = f.w * (0.10 + 1.35 * noise(vec3(g.x * 0.42 + 0.2 * noise(vec3(g.xy * 0.3, 0.8)).r, g.y * 0.20 - time() * 0.30, time() * 0.35)).g);
	return c + (tint * 0.5 + 0.5) * (0.6 * cut(0.62, foam, 0.04) + 0.4 * cut(0.80, foam, 0.04)) * g.z * 0.30;
}

#if defined(GROUND)
vec4 mapped(vec2 at);
void main() { colour = mapped(gl_FragCoord.xy / 1024.0); }
#elif defined(FAR)
vec4 beyond(vec3 d);
void main()
{
	from = standing.xyz;
	thin = 2.0 * spread.x / misc.y;
	vec2 at = gl_FragCoord.xy / misc.yz;
	way = normalize(vec3((at.x * 2.0 - 1.0) * spread.x, mix(spread.y, spread.z, at.y), 1.0));
	q = seenAt(way);
	colour = clamp(beyond(way), vec4(0.0), vec4(24.0));
}
#else
vec3 place();

void main()
{
	before = eye.xy + (world.xy - eye.xy) * ((kNotes - eye.z) / (world.z - eye.z));
	from = standing.xyz;
	thin = standing.w / ((1.0 - framing.x) * misc.z);
	vec2 at = gl_FragCoord.xy / misc.yz;
	q = vec2((at.x - 0.5) * framing.y, at.y - framing.x) / (1.0 - framing.x);
	way = wayOf(q);
	colour = vec4(clamp(place(), vec3(0.0), vec3(24.0)), 1.0);
}
#endif
