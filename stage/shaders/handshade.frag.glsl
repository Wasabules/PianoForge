// SPDX-License-Identifier: AGPL-3.0-or-later
// The hands over the keyboard, once a frame, at the height of the white keys and of the black ones: how much of the
// lamp each hand takes there (left, right), and how near its glow is (left, right).
in vec2 uv;
layout(location = 0) out vec4 onWhite;
layout(location = 1) out vec4 onBlack;

vec4 under(vec3 p)
{
	vec2 shade = vec2(0.0), glow = vec2(0.0);
	for (int h = 0; h < 2; h++) {
		float there = hands[h].tint.w;
		vec3 c = hands[h].bounds[5].xyz - p;
		if (there <= 0.0 || abs(c.x) > 6.5 || c.z > 9.0) continue;
		vec3 up = normalize(vec3(-0.10, 1.0, 0.22));
		float open = 1.0;
		for (int i = 0; i < 4; i++) {
			float s = 0.22 + 0.62 * float(i);
			open = min(open, clamp(0.5 + handAt(h, p + up * s, 63).x / (0.30 * s + 0.10), 0.0, 1.0));
		}
		shade[h] = (1.0 - open * open * (3.0 - 2.0 * open)) * there;
		glow[h] = exp(-max(handAt(h, p, 63).x, 0.0) * 2.6) * there;
	}
	return vec4(shade, glow);
}

void main()
{
	vec3 p = vec3(mix(area.x, area.y, uv.x), 0.04, uv.y * 8.0);
	onWhite = under(p);
	onBlack = under(p + vec3(0.0, 0.50, 0.0));
}
