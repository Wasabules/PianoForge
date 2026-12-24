// SPDX-License-Identifier: AGPL-3.0-or-later
// The hands as a solid (put after common.glsl, before the shaders that see them): bones with their flesh, round cones
// melted together where a hand is one, kept apart where its fingers are.
struct Hand {
	vec4 fingers[20];  // four points a finger, the thumb first: where, and the flesh's radius
	vec4 palm[4];      // where the palm's bones leave the wrist
	vec4 arm[4];       // the forearm's two bones, at the wrist then at the elbow
	vec4 tint;         // w: how much of the hand is there
	vec4 light[5];     // a finger's: strength, seconds since its strike, how pressed
	vec4 back;         // which way the back of the hand faces; w: 1 a right hand, -1 a left one
	vec4 bounds[6];    // a sphere about each finger, and about the palm
};
layout(std140) uniform HandBlock { Hand hands[2]; };

float melt(float a, float b, float k) { float h = max(k - abs(a - b), 0.0) / k; return min(a, b) - h * h * k * 0.25; }
// A bone from a to b: how far its flesh is, a little thinner between the joints; y: how far the bone itself.
vec2 bone(vec3 p, vec4 a, vec4 b, float slim)
{
	vec3 pa = p - a.xyz, ba = b.xyz - a.xyz;
	float t = clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0), d = length(pa - ba * t);
	return vec2(d - mix(a.w, b.w, t) * (1.0 - slim * 4.0 * t * (1.0 - t)), d);
}
vec2 both(vec2 a, vec2 b, float k) { return vec2(melt(a.x, b.x, k), min(a.y, b.y)); }

// --- What a hand hides, each of its bones in closed form (against rays drawn at random: within 3 %, the most often) ---
// Of a round light 2 wide, how much is before x.
float before(float x) { x = clamp(x, -1.0, 1.0); return 0.5 + x * (0.75 - 0.25 * x * x); }
// How much a bone hides from p of a round light toward `way`, as far as `far`, half of it seen under the tangent `wide`.
float hides(vec3 p, vec3 way, float far, float wide, vec4 a, vec4 b)
{
	vec3 u = b.xyz - a.xyz, w = p - a.xyz;
	float c = dot(u, u), k = dot(way, u), t = clamp((dot(u, w) - k * dot(way, w)) / max(c - k * k, 0.001 * c), 0.0, 1.0);
	vec3 q = a.xyz + u * t - p; // to where the bone is the nearest to the light's way
	float s = dot(q, way), r = mix(a.w, b.w, t);
	if (s <= 0.0 || s > far) return 0.0;
	float off = length(q - way * s), soft = 0.04 + wide * s;
	return (before((off + r) / soft) - before((off - r) / soft)) * smoothstep(0.0, 0.35, s);
}
bool near_(vec4 ball, vec3 p, vec3 way, float far, float wide) // does the light's way pass by this sphere
{
	vec3 c = ball.xyz - p;
	float s = clamp(dot(c, way), 0.0, far), r = ball.w + 0.05 + wide * s;
	c -= way * s;
	return dot(c, c) < r * r;
}
// The same of a whole hand (`parts`: as below). A finger's bones follow each other: the one that hides the most tells; the
// palm's are side by side: together.
float handHides(int h, vec3 p, vec3 way, float far, float wide, int parts)
{
	float open = 1.0;
	if ((parts & 32) != 0 && near_(hands[h].bounds[5], p, way, far, wide)) {
		float palm = hides(p, way, far, wide, hands[h].fingers[0], hands[h].fingers[1]);
		for (int i = 0; i < 4; i++) palm += hides(p, way, far, wide, hands[h].palm[i], hands[h].fingers[4 * i + 4]);
		open *= 1.0 - min(palm, 1.0);
	}
	if ((parts & 64) != 0) open *= 1.0 - min(hides(p, way, far, wide, hands[h].arm[0], hands[h].arm[2]) + hides(p, way, far, wide, hands[h].arm[1], hands[h].arm[3]), 1.0);
	for (int f = 0; f < 5; f++) {
		if ((parts & (1 << f)) == 0 || !near_(hands[h].bounds[f], p, way, far, wide)) continue;
		int i = 4 * f;
		float most = max(hides(p, way, far, wide, hands[h].fingers[i + 1], hands[h].fingers[i + 2]), hides(p, way, far, wide, hands[h].fingers[i + 2], hands[h].fingers[i + 3]));
		if (f > 0) most = max(most, hides(p, way, far, wide, hands[h].fingers[i], hands[h].fingers[i + 1]));
		open *= 1.0 - most;
	}
	return 1.0 - open;
}
// How much a bone takes of all that a surface at p sees (n its normal), of what is above (x) and of what is below (y): as
// much as an endless one, r / d, for the part of it that is there, and its ends.
vec2 covers(vec3 p, vec3 n, vec4 a, vec4 b)
{
	vec3 u = b.xyz - a.xyz, w = a.xyz - p;
	float l = length(u);
	u /= l;
	float x = dot(w, u), t = clamp(-x, 0.0, l);
	vec3 q = w + u * t;
	float d = max(length(q), 1e-4), r = mix(a.w, b.w, t / l), near = min(r / d, 1.0);
	float line = max(dot(w, w) - x * x, 0.25 * r * r), s0 = x / sqrt(x * x + line), s1 = (x + l) / sqrt((x + l) * (x + l) + line);
	float part = (asin(s1) - asin(s0) + s1 * sqrt(max(1.0 - s1 * s1, 0.0)) - s0 * sqrt(max(1.0 - s0 * s0, 0.0))) / 3.1416;
	q /= d;
	float taken = near * min(1.1 * part + 0.6 * near, 1.0) * max((dot(n, q) + 0.5 * near) / (1.0 + 0.5 * near), 0.0), up = clamp(0.5 + 0.9 * q.y, 0.0, 1.0);
	return vec2(taken * up, taken * (1.0 - up));
}
vec2 handCovers(int h, vec3 p, vec3 n)
{
	vec2 sum = covers(p, n, hands[h].fingers[0], hands[h].fingers[1]) + covers(p, n, hands[h].arm[0], hands[h].arm[2]) + covers(p, n, hands[h].arm[1], hands[h].arm[3]);
	for (int i = 0; i < 4; i++) sum += covers(p, n, hands[h].palm[i], hands[h].fingers[4 * i + 4]);
	for (int f = 0; f < 5; f++) {
		int i = 4 * f;
		sum += covers(p, n, hands[h].fingers[i + 1], hands[h].fingers[i + 2]) + covers(p, n, hands[h].fingers[i + 2], hands[h].fingers[i + 3]);
		if (f > 0) sum += covers(p, n, hands[h].fingers[i], hands[h].fingers[i + 1]);
	}
	return sum;
}

// How far p is from the hand's skin (x), and from its nearest bone (y). `parts`: a bit a finger, then the palm's, the
// forearm's: those worth looking at.
vec2 handAt(int h, vec3 p, int parts)
{
	vec2 body = vec2(1e3);
	if ((parts & 32) != 0) {
		for (int i = 0; i < 4; i++) body = both(body, bone(p, hands[h].palm[i], hands[h].fingers[4 * i + 4], 0.03), 0.55);
		body = both(body, bone(p, hands[h].fingers[0], hands[h].fingers[1], 0.0), 0.60);                   // the ball of the thumb
		vec4 web = mix(hands[h].palm[0], hands[h].fingers[4], 0.62); web.w = 0.34;
		body = both(body, bone(p, vec4(mix(hands[h].fingers[0].xyz, hands[h].fingers[1].xyz, 0.80), 0.30), web, 0.12), 0.60); // and its web
	}
	if ((parts & 64) != 0) {
		vec2 arm = both(bone(p, hands[h].arm[0], hands[h].arm[2], 0.0), bone(p, hands[h].arm[1], hands[h].arm[3], 0.0), 0.70);
		body = both(body, arm, 0.80);
	}
	vec2 all = body;
	for (int f = 0; f < 5; f++) {
		if ((parts & (1 << f)) == 0) continue;
		int i = 4 * f;
		vec2 d = both(bone(p, hands[h].fingers[i + 1], hands[h].fingers[i + 2], 0.02), bone(p, hands[h].fingers[i + 2], hands[h].fingers[i + 3], 0.0), 0.10);
		if (f > 0) d = both(d, bone(p, hands[h].fingers[i], hands[h].fingers[i + 1], 0.03), 0.12);
		all = vec2(min(all.x, melt(body.x, d.x, 0.34)), min(all.y, d.y)); // (melted with the palm, not with its neighbours)
	}
	return all;
}
