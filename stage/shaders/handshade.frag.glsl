// SPDX-License-Identifier: AGPL-3.0-or-later
// The hands over the keyboard, once a frame, at the height of the white keys and of the black ones: how much they leave
// there of each lamp's light (x, y, z); w: of flesh, how much of the room's; of glass, how near their glow is.
in vec2 uv;
layout(location = 0) out vec4 onWhite;
layout(location = 1) out vec4 onBlack;

vec4 under(vec3 p)
{
	bool flesh = placing.w > 0.5;
	vec4 left_ = vec4(1.0, 1.0, 1.0, flesh ? 1.0 : 0.0);
	for (int h = 0; h < 2; h++) {
		float there = hands[h].tint.w;
		vec3 c = hands[h].bounds[5].xyz - p;
		if (there <= 0.0 || abs(c.x) > 9.0 || c.z > 11.0) continue;
		for (int i = 0; i < lamps(); i++) {
			vec4 lamp = lampFrom(i, p);
			left_[i] *= 1.0 - there * handHides(h, p, lamp.xyz, 1e3, wideFrom(i, lamp), 127);
		}
		if (flesh) left_.w *= 1.0 - min(handCovers(h, p, vec3(0.0, 1.0, 0.0)).x, 0.95) * there;
		else left_.w += exp(-max(handAt(h, p, 63).x, 0.0) * 2.6) * there;
	}
	return left_;
}

void main()
{
	vec3 p = vec3(mix(area.x, area.y, uv.x), 0.04, uv.y * 8.0);
	onWhite = under(p);
	onBlack = under(p + vec3(0.0, 0.50, 0.0));
}
