// SPDX-License-Identifier: AGPL-3.0-or-later
// The notes' light on the keyboard, once a frame, at the keys' height: each note a line of light, seen from four of its
// points, the black keys casting their shadows on the white ones: the less of a key a ray goes through, the paler, as a
// light with some width has it (points drawn at random on it left specks on the ivory).
in vec2 uv;
layout(std140) uniform LightBlock { vec4 lights[176]; }; // two a light: x, y0, y1, width; colour
uniform sampler2D airLit; // the fronts of the strikes' waves (air.frag.glsl)
layout(location = 0) out vec4 onWhite;
layout(location = 1) out vec4 onBlack;

float shown(vec3 p, vec3 to)
{
	float all = 1.0, d = length(to);
	const float at[5] = float[5](0.88, 2.12, 3.85, 5.0, 6.15);
	float x = p.x + 5.0;
	for (int o = -1; o <= 1; o++)
		for (int i = 0; i < 5; i++) {
			float c = (floor(x / 7.0) + float(o)) * 7.0 + at[i];
			if (abs(c - x) > 2.6) continue;
			// the way to the light through the key's box (its top at 0.52, its front at 4.04)
			vec3 a = vec3(c - 0.285, -1.0, 0.0), b = vec3(c + 0.285, 0.50, 4.04), q = vec3(x, p.yz);
			vec3 inv = 1.0 / to, s = (a - q) * inv, t = (b - q) * inv, lo = min(s, t), hi = max(s, t);
			float enter = max(lo.x, max(lo.y, lo.z)), leave = min(hi.x, min(hi.y, hi.z));
			float in_ = min(leave, 1.0) - max(enter, 0.0);
			if (in_ > 0.0) all *= 1.0 - smoothstep(0.0, 0.34, in_ * d);
		}
	return all;
}

void main()
{
	vec3 low = vec3(mix(area.x, area.y, uv.x), 0.001, uv.y * kKeyLength), high = low + vec3(0.0, 0.52, 0.0);
	vec3 a = vec3(0.0), b = vec3(0.0);
	int count = int(misc.w + 0.5);
	for (int i = 0; i < count; i++) {
		vec4 l = lights[2 * i];
		vec3 c = lights[2 * i + 1].rgb;
		float dx = low.x - l.x, tall = min(l.z - l.y, 6.0);
		if (dx * dx + l.y * l.y > 150.0 || l.y > 9.0) continue;
		vec2 left_ = vec2(1.0); // what the hands leave of it, there and at the black keys' height: from its middle, as tall as it is
		for (int h = 0; h < 2; h++) {
			if (hands[h].tint.w <= 0.0 || abs(hands[h].bounds[5].x - low.x) > 14.0) continue;
			vec3 to = vec3(l.x, l.y + 0.5 * tall, kNotes) - low;
			float d = length(to), solid = hands[h].tint.w * (placing.w > 0.5 ? 1.0 : 0.6);
			left_.x *= 1.0 - solid * handHides(h, low, to / d, d, 0.10 + 0.25 * tall / d, 63);
			to = vec3(l.x, l.y + 0.5 * tall, kNotes) - high; d = length(to);
			left_.y *= 1.0 - solid * handHides(h, high, to / d, d, 0.10 + 0.25 * tall / d, 63);
		}
		for (int k = 0; k < 4; k++) {
			vec3 s = vec3(l.x, l.y + tall * (float(k) + 0.5) / 4.0, kNotes);
			vec3 to = s - low;
			float d2 = dot(to, to), d = sqrt(d2);
			float power = l.w * tall * 0.25 * 2.1 * (0.35 + 0.65 * abs(to.z) / d) / (d2 + 0.12);
			a += c * power * max(to.y / d, 0.0) * shown(low, to) * left_.x;
			to = s - high; d2 = dot(to, to); d = sqrt(d2);
			b += left_.y * c * l.w * tall * 0.25 * 2.1 * (0.35 + 0.65 * abs(to.z) / d) / (d2 + 0.12) * max(to.y / d, 0.05);
		}
	}
	// The waves of the strikes: what of them stands over the back of the keys, and the front that goes over the keys themselves.
	if (mood.x > 0.5) {
		vec3 over = vec3(0.0);
		for (int k = 0; k < 5; k++) {
			float up = 0.9 + 1.1 * float(k), d2 = up * up + sq(low.z - kNotes);
			over += (airAt(airLit, vec2(low.x - 0.8 * float(k), kStrikeLine + up)).rgb + airAt(airLit, vec2(low.x + 0.8 * float(k), kStrikeLine + up)).rgb) * up / (d2 * sqrt(d2) + 0.6);
		}
		over = over * 0.30 + airOver(airLit, low).rgb * 0.10;
		a += over * look.w;
		b += over * look.w;
	}
	onWhite = vec4(a, 1.0);
	onBlack = vec4(b, 1.0);
}
