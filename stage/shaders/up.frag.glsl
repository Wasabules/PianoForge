// SPDX-License-Identifier: AGPL-3.0-or-later
// The bloom's way up: a soft tent, added to the size above.
in vec2 uv;
uniform sampler2D image;
uniform vec4 texel; // xy: a step; z: how much
out vec4 colour;
void main()
{
	vec4 c = textureLod(image, uv, 0.0) * 4.0;
	for (int i = 0; i < 4; i++) {
		float s = i < 2 ? -1.0 : 1.0, t = (i & 1) == 0 ? -1.0 : 1.0;
		c += textureLod(image, uv + texel.xy * vec2(s, t), 0.0);
		c += textureLod(image, uv + texel.xy * (i < 2 ? vec2(t, 0.0) : vec2(0.0, t)), 0.0) * 2.0;
	}
	colour = c / 16.0 * texel.z;
}
