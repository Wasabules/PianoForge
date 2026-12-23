// SPDX-License-Identifier: AGPL-3.0-or-later
// The air of the notes' plane, over the keys (waves.frag.glsl): as much of it as the waves are in.
uniform vec4 reach; // from left to right, from low to high
out vec3 world;
void main()
{
	vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));
	world = vec3(mix(reach.x, reach.y, q.x), mix(reach.z, reach.w, q.y), kNotes);
	gl_Position = viewProjection * vec4(world, 1.0);
}
