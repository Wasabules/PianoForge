// SPDX-License-Identifier: AGPL-3.0-or-later
// What is behind the notes in the sober glass: a panel of black lacquer. It shows the notes again a little apart, softer the
// farther, the keyboard from the other side, and takes some of the notes' light. (Every other mood has a place there, seen
// as through a window: window.frag.glsl, place_*.frag.glsl.)
in vec3 world;
uniform sampler2D notesPicture;
uniform sampler2D keysMirrored;
out vec4 colour;

void main()
{
	vec3 v = normalize(world - eye.xyz);
	vec3 r = reflect(v, vec3(0.0, 0.0, 1.0));
	float f = min((0.045 + 0.955 * pow(1.0 - abs(v.z), 5.0)) * 2.4, 1.0) * look.x;
	vec2 at = gl_FragCoord.xy / misc.yz;
	float up = max(world.y, 0.0);
	vec3 lit = notesAt(notesPicture, world.xy, 1.2).rgb * 0.035 + notesAt(notesPicture, world.xy, 4.0).rgb * 0.075 + notesAt(notesPicture, world.xy, 11.0).rgb * 0.120;
	vec3 seen = textureLod(keysMirrored, at, 1.0 + min(up * 0.35, 3.5)).rgb * exp(-up * 0.10);
	float t = (kNotes - world.z) / r.z;
	vec3 q = world + r * t;
	vec4 near = notesAt(notesPicture, q.xy, 0.05);
	seen = seen * (1.0 - near.a) + near.rgb * 0.8;
	vec3 base = vec3(0.0010, 0.0013, 0.0024) * (1.0 + 0.8 * exp(-up * 0.25));
	colour = vec4(base + lit + seen * f, 1.0);
}
