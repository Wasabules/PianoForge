// SPDX-License-Identifier: AGPL-3.0-or-later
// The box a hand is looked for in.
layout(location = 0) in vec3 corner;
layout(location = 1) in vec3 normal;
uniform vec4 low, high;
out vec3 world;
void main()
{
	world = mix(low.xyz, high.xyz, corner * 0.5 + 0.5);
	gl_Position = viewProjection * vec4(world, 1.0);
}
