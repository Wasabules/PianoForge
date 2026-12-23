// SPDX-License-Identifier: AGPL-3.0-or-later
// The panel behind the notes, as a window on the place of the mood (place_common.glsl), whose picture is made. The waves of
// the strikes bend what is seen through them; the notes light it, and the keys are mirrored in its foot.
in vec3 world;
uniform sampler2D notesPicture;
uniform sampler2D keysMirrored;
uniform sampler2D air;
uniform sampler2D placePicture;
uniform float bends; // by how much
uniform float dims;  // how much of its light the place loses there
out vec4 colour;

void main()
{
	vec3 v = normalize(world - eye.xyz);
	float f = min((0.045 + 0.955 * pow(1.0 - abs(v.z), 5.0)) * 2.4, 1.0) * look.x, up = max(world.y, 0.0);
	vec2 at = gl_FragCoord.xy / misc.yz, before = eye.xy + (world.xy - eye.xy) * ((kNotes - eye.z) / (world.z - eye.z));
	float key = abs(dFdx(world.x)) * misc.y; // how many keys the picture is wide, there
	vec2 moved = airAt(air, before).xy, pushed = moved * bends / key;
	vec3 c = texture(placePicture, at - pushed * vec2(1.0, misc.y / misc.z)).rgb;
	// Behind a wave the place is in its shade: over a bright one (a planet, clouds in the sun) its light would not be seen, nor
	// where two of them stand against each other.
	c *= 1.0 - dims * (1.0 - exp(-2.2 * dot(moved, moved))) * smoothstep(0.02, 0.35, dot(c, vec3(0.33)) + 0.10);
	float own = dot(c, vec3(0.33));
	c += (notesAt(notesPicture, world.xy, 4.0).rgb * 0.05 + notesAt(notesPicture, world.xy, 11.0).rgb * 0.08) / (1.0 + 4.0 * own);
	c += textureLod(keysMirrored, at, 2.0 + min(up * 0.5, 3.0)).rgb * exp(-up * 0.55) * f * 0.5;
	colour = vec4(c, 1.0);
}
