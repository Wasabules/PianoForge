// SPDX-License-Identifier: AGPL-3.0-or-later
// The bloom's way down: half the size, thirteen taps; the first one holds single bright pixels back (they would blink).
in vec2 uv;
uniform sampler2D image;
uniform vec4 texel; // xy: a step; z: 1 at the first
out vec4 colour;
vec4 at(float x, float y) { return textureLod(image, uv + texel.xy * vec2(x, y), 0.0); }
vec4 held(vec4 c) { return texel.z > 0.5 ? c / (1.0 + 0.25 * max(c.r, max(c.g, c.b))) : c; }
void main()
{
	vec4 a = at(-1.0, -1.0), b = at(1.0, -1.0), c = at(-1.0, 1.0), d = at(1.0, 1.0);
	vec4 e = at(-2.0, -2.0), f = at(0.0, -2.0), g = at(2.0, -2.0), h = at(-2.0, 0.0), i = at(0.0, 0.0), j = at(2.0, 0.0), k = at(-2.0, 2.0), l = at(0.0, 2.0), m = at(2.0, 2.0);
	colour = held((a + b + c + d) * 0.25) * 0.5 + held((e + f + h + i) * 0.25) * 0.125 + held((f + g + i + j) * 0.25) * 0.125
	       + held((h + i + k + l) * 0.25) * 0.125 + held((i + j + l + m) * 0.25) * 0.125;
}
