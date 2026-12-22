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
		vec2 d = both(bone(p, hands[h].fingers[i + 1], hands[h].fingers[i + 2], 0.045), bone(p, hands[h].fingers[i + 2], hands[h].fingers[i + 3], 0.0), 0.22);
		if (f > 0) d = both(d, bone(p, hands[h].fingers[i], hands[h].fingers[i + 1], 0.05), 0.24);
		all = vec2(min(all.x, melt(body.x, d.x, 0.34)), min(all.y, d.y)); // (melted with the palm, not with its neighbours)
	}
	return all;
}
