// SPDX-License-Identifier: AGPL-3.0-or-later
// The notes drawn flat into the picture of their plane.
layout(location = 0) in vec3 corner;
layout(location = 2) in vec4 centre;
layout(location = 3) in vec4 half_;
layout(location = 4) in vec4 colour;
layout(location = 5) in vec4 extra;
out vec2 p;
flat out vec4 boxHalf, boxColour, boxExtra;
void main()
{
	vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)) * 2.0 - 1.0;
	p = q * (half_.xy + 0.06);
	boxHalf = half_; boxColour = colour; boxExtra = extra;
	gl_Position = vec4(notesUv(centre.xy + p) * 2.0 - 1.0, 0.0, 1.0);
}
