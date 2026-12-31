// SPDX-License-Identifier: AGPL-3.0-or-later
in vec2 p;
flat in vec4 boxHalf, boxColour, boxExtra;
out vec4 colour;
void main()
{
	float d = roundedBox(vec3(p, 0.0), vec3(boxHalf.xy, 1.0), boxHalf.w);
	vec2 h = vec2(boxHalf.x * 0.36, max(boxHalf.y - 0.17, 0.04));
	float core = roundedBox(vec3(p, 0.0), vec3(h, 1.0), min(0.09, h.y));
	if (mood.x > 16.5) { // a tile: all of it, of one colour
		float whole = smoothstep(0.03, -0.03, d);
		colour = vec4(boxColour.rgb * (0.30 + 0.85 * boxColour.w) * (boxHalf.x < 0.33 ? 0.55 : 0.85), 1.0) * whole;
		return;
	}
	float cover = smoothstep(0.03, -0.03, d), inner = smoothstep(0.03, -0.03, core);
	float glow = exp(-max(core, 0.0) * 7.0);
	vec3 c = boxColour.rgb * boxColour.w * (0.22 * glow + 2.6 * inner + 0.7 * smoothstep(0.07, 0.0, abs(d + 0.03))) + vec3(0.35) * inner * boxColour.w;
	colour = vec4(c * cover, cover * mix(0.45, 1.0, inner));
}
