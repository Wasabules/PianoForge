// SPDX-License-Identifier: AGPL-3.0-or-later
// One's own picture, or video, as the place behind the piano: a camera held by hand wanders before it (as much as the mood says),
// comes a little nearer and sees it a little brighter while it is played hard. Not at all, when it does not wander: a clip is then
// what it is.
vec3 place()
{
	float lives = energy() * min(framing.w, 1.0), free = 0.05 * framing.w, near_ = 1.0 - free - 0.015 * lives;
	vec2 sway = vec2(0.7 * sin(0.083 * time()) + 0.3 * sin(0.19 * time() + 1.0), 0.6 * sin(0.061 * time() + 2.0) + 0.4 * sin(0.137 * time()));
	return pictureAt(vec2(q.x, q.y - 0.5) * near_ + vec2(0.0, 0.5) + 0.5 * free * sway) * (1.0 + 0.22 * lives);
}
