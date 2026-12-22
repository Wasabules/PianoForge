// SPDX-License-Identifier: AGPL-3.0-or-later
// A rounded box: a unit one (which corner a point belongs to, and its normal there) made to the instance's size.
layout(location = 0) in vec3 corner;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec4 centre;  // w: the kind
layout(location = 3) in vec4 half_;   // w: the radius
layout(location = 4) in vec4 colour;  // w: how lit
layout(location = 5) in vec4 extra;
uniform int mirror;
uniform int keys;   // 1: keys; 2: a living note, in the box of its air
out vec3 world;
out vec3 n;
flat out vec4 boxCentre, boxHalf, boxColour, boxExtra;
void main()
{
	vec3 p = corner * (half_.xyz - half_.w) + normal * half_.w + centre.xyz;
	n = normal;
	if (keys == 2) p = centre.xyz + corner * (half_.xyz + kSwell);
	if (keys == 1 && centre.w < 1.5) { // a key turns about its back
		float slope = extra.x / kKeyLength;
		p.y -= slope * p.z;
		n = normalize(vec3(n.x, n.y, n.z + slope * n.y));
	}
	world = p;
	boxCentre = centre; boxHalf = half_; boxColour = colour; boxExtra = extra;
	gl_Position = (mirror == 1 ? mirrorProjection : viewProjection) * vec4(p, 1.0);
}
