// SPDX-License-Identifier: AGPL-3.0-or-later
out vec3 world;
void main()
{
	vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));
	world = vec3(mix(-40.0, 92.0, q.x), mix(-0.4, 120.0, q.y), kPanel);
	gl_Position = viewProjection * vec4(world, 1.0);
}
