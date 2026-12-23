// SPDX-License-Identifier: AGPL-3.0-or-later
// What a place that somebody programmed has besides place_common.glsl (moods/README.md tells of both). Put between that one and
// the text of place.glsl, whose lines are counted from 1 again.
uniform sampler2D picture; // the picture the mood brings, if it does

struct Strike { float x, age, force, lot; vec3 colour; };
const int kStrikes = 8;

/// The last strikes, the newest first: `x` where in the window (as q.x), `age` seconds since, `force` about 1 for a hard one (0: there
/// is none), its note's `colour`, and a number drawn by `lot` between 0 and 1, the same for as long as it is there.
Strike strike(int i)
{
	vec4 a = happening[2 * i], b = happening[2 * i + 1];
	return Strike(a.x * 0.5 * framing.y / (1.0 - framing.x), a.y, a.z * a.w, b.w, b.rgb);
}
/// How much is being played: 0 nothing, 1 as hard as can be. It rises at once and falls in a few seconds.
float played() { return energy(); }
/// How wide the window is, its height being 1: q.x goes from -0.5 to 0.5 of it.
float wide() { return framing.y / (1.0 - framing.x); }

/// The light that the film's curve (final.frag.glsl) makes this colour of.
vec3 lightOf(vec3 c)
{
	c = min(c, vec3(0.92));
	vec3 a = 2.51 - 2.43 * c, b = 0.03 - 0.59 * c;
	return (sqrt(b * b + 4.0 * a * 0.14 * c) - b) / (2.1 * a);
}
/// The picture the mood brings, covering the window whatever its shape, at a place of the window (as q).
vec3 pictureAt(vec2 at)
{
	if (framing.z <= 0.0) return vec3(0.0);
	float tall = max(wide() / framing.z, 1.0);
	return lightOf(texture(picture, vec2(at.x / (framing.z * tall) + 0.5, 0.5 - (at.y - 0.5) / tall)).rgb);
}
