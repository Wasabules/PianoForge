// SPDX-License-Identifier: AGPL-3.0-or-later
// What is behind the plain tiles: a dark sheet with a lane for each key, those of the black keys deeper, a line between two
// octaves and a fainter one in their middle, between the E and the F, where a player's eye looks for its bearings. The sheet
// hangs a little behind the notes, which cast a shadow and some of their colour on it: that is all the depth there is.
in vec3 world;
uniform sampler2D notesPicture;
uniform sampler2D keysMirrored;
out vec4 colour;

float between(float x, float at, float half_, float px) { return 1.0 - smoothstep(half_ - 0.5 * px, half_ + 0.5 * px, abs(x - at)); }

void main()
{
	// The lanes are those of the notes' plane, where the eye sees it: on the sheet itself they would part from the keys toward the
	// ends of the keyboard, as it is farther.
	vec3 v = normalize(world - eye.xyz);
	vec2 p = eye.xy + v.xy * ((kNotes - eye.z) / v.z);
	float px = max(fwidth(p.x), 1e-4), x = p.x + 5.0, octave = floor(x / 7.0) * 7.0; // (C-1's octave starts at a multiple of 7)
	float inside = smoothstep(-px, px, p.x) * smoothstep(-px, px, 52.0 - p.x), up = max(p.y - kStrikeLine, 0.0);
	const float at[5] = float[5](0.88, 2.12, 3.85, 5.0, 6.15);
	float black = 0.0;
	for (int i = 0; i < 5; i++)
		black = max(black, between(x, octave + at[i], 0.285, px));
	vec3 c = mix(vec3(0.0215, 0.0230, 0.0285), vec3(0.0140, 0.0148, 0.0190), black);
	float thin = max(0.014, 0.6 * px), soft = min(0.014 / (0.6 * px), 1.0); // (never less than a pixel wide: fainter instead)
	float c_ = max(between(x, octave, thin, px), between(x, octave + 7.0, thin, px)), f = between(x, octave + 3.0, thin, px);
	c += vec3(0.052, 0.055, 0.064) * c_ * soft + vec3(0.020, 0.021, 0.025) * f * soft * (1.0 - black);
	c = mix(vec3(0.0065, 0.0070, 0.0090), c, inside) * (0.72 + 0.42 * exp(-up * 0.16)); // (lighter toward the keys)

	// What the notes do to it: their shade, down and to the right as the lamp has it, sharp near them, and their colour about them.
	float shade = notesAt(notesPicture, p + vec2(-0.13, 0.17), 0.10).a * 0.55 + notesAt(notesPicture, p + vec2(-0.20, 0.28), 0.42).a * 0.30;
	c *= 1.0 - shade;
	c += (notesAt(notesPicture, p, 1.1).rgb * 0.020 + notesAt(notesPicture, p, 3.5).rgb * 0.045 + notesAt(notesPicture, p, 10.0).rgb * 0.060) * look.w;

	// And the keys in it, hardly, as polished as was asked.
	vec3 seen = textureLod(keysMirrored, gl_FragCoord.xy / misc.yz, 1.5 + min(up * 0.6, 3.0)).rgb;
	colour = vec4(c + seen * exp(-up * 0.45) * 0.055 * look.x, 1.0);
}
