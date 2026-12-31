// SPDX-License-Identifier: AGPL-3.0-or-later
// A note of the plainest mood: a tile, as the falling notes of a piano lesson are. Nothing is seen through it: one colour, a
// lamp over its left shoulder, and its own thickness, which the camera shows of itself: the sides toward the middle of the
// keyboard are seen, and those of the black keys' are narrower and much darker, so that they are told apart at a glance.
in vec3 world;
in vec3 n;
flat in vec4 boxCentre, boxHalf, boxColour, boxExtra; // extra: since the strike (-1: to come), its phase, how hard, on the line
out vec4 colour;

void main()
{
	vec3 v = normalize(world - eye.xyz), m = normalize(n), h = boxHalf.xyz;
	float strike = boxExtra.x < 0.0 ? 0.0 : exp(-boxExtra.x / 0.20);
	bool black = h.x < 0.33;
	vec3 tint = boxColour.rgb, albedo = black ? tint * 0.145 + 0.004 : tint * 0.66 + 0.030;

	// The front: a little lighter at its top, whatever its length, and a line of light just inside its edge.
	vec2 at = world.xy - boxCentre.xy;
	float front = smoothstep(0.80, 0.98, m.z), d = roundedBox(vec3(at, 0.0), vec3(h.xy, 1.0), boxHalf.w), px = max(fwidth(d), 0.004);
	float up = smoothstep(-min(h.y, 1.6), min(h.y, 1.6), at.y - (h.y - min(h.y, 1.6)));
	float line = (1.0 - smoothstep(0.012, 0.012 + 1.5 * px, abs(d + 0.075))) * front;

	// One light that is always there, so that the notes are read whatever the lamps, and those of the place on the edges.
	float lit = 0.50 + 0.85 * sq(max(dot(m, normalize(vec3(-0.30, 0.88, 0.36))), 0.0)) - 0.30 * max(-m.y, 0.0) - 0.26 * max(m.x, 0.0);
	vec3 gleam = vec3(0.0);
	for (int i = 0; i < lamps(); i++) {
		vec4 lamp = lampFrom(i, world);
		vec3 half_ = normalize(lamp.xyz - v);
		gleam += lampLight[i].rgb * lamp.w * fresnel(dot(lamp.xyz, half_), 0.05) * gloss(max(dot(m, half_), 0.0), max(dot(m, lamp.xyz), 0.0), max(-dot(v, m), 0.02), 0.34);
	}
	vec3 c = albedo * lit * (1.0 + 0.22 * up * front) * (0.40 + 0.95 * boxColour.w) + gleam * 1.6;
	c += (tint * 0.55 + 0.12) * line * (black ? 0.24 : 0.50) * (0.5 + boxColour.w);

	// Struck, it lights up whole, then keeps a light where it goes down into its key.
	c += (tint * 0.75 + 0.20) * strike * (0.35 + 0.65 * boxExtra.z) * boxColour.w * 0.55;
	if (boxExtra.w > 0.5)
		c += (tint * boxColour.w + vec3(0.22 * boxColour.w)) * exp(-max(world.y - kStrikeLine, 0.0) * 3.2) * (0.30 + 0.9 * strike);
	colour = vec4(c, 1.0) * (look.y > 0.5 ? appearing(world.y) : 1.0);
}
