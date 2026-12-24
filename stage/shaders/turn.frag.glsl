// SPDX-License-Identifier: AGPL-3.0-or-later
// From a mood to the next: the new one rises from the keys over the old one, its edge torn as a flame's, a light along it.
in vec2 uv;
uniform sampler2D before;
uniform sampler2D after;
uniform sampler3D cloud;
uniform vec4 turned; // x: how far, 0 to 1
out vec4 colour;
void main()
{
	float wide = misc.y / misc.z;
	float torn = (textureLod(cloud, vec3(uv.x * wide * 0.55, uv.y * 0.55 - turned.x * 0.35, 0.3), 0.0).g - 0.5) * 0.55 + (textureLod(cloud, vec3(uv.x * wide * 1.7, uv.y * 1.7 - turned.x * 0.8, 0.7), 0.0).r - 0.5) * 0.12;
	float edge = mix(-0.35, 1.35, turned.x * turned.x * (3.0 - 2.0 * turned.x)) - uv.y + torn;
	vec4 c = mix(textureLod(before, uv, 0.0), textureLod(after, uv, 0.0), smoothstep(-0.02, 0.04, edge));
	float rim = exp(-abs(edge) * 42.0) + 0.25 * exp(-abs(edge) * 9.0);
	c.rgb += (vec3(0.80, 0.85, 1.0) * 0.22 + pulse.rgb * 0.5) * rim * (look.y > 0.5 ? 0.30 : 1.0);
	colour = c;
}
