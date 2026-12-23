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
uniform vec4 grade;  // as its mood is tuned: how bright it is, how much colour it has, by how much its colours are turned (radians); 1: any of it, 2: of a picture or a video
uniform float blur;  // how far from sharp, in heights of the picture
uniform sampler2D placeSoft; // the same at half its size, and halves of that
out vec4 colour;

// A picture, or a video, is there as the light that the film's curve makes it of (place_own.glsl): the whites of it are several times
// as strong as its greys, and a third of that is white still. It is darkened as a picture is, under the curve, and put back.
vec3 dimmed(vec3 c, float by)
{
	c *= 1.05; // (as final.frag.glsl has it)
	vec3 seen = min(by * c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14), vec3(0.92)), a = 2.51 - 2.43 * seen, b = 0.03 - 0.59 * seen;
	return (sqrt(b * b + 0.56 * a * seen) - b) / (2.1 * a);
}
vec3 graded(vec3 c)
{
	bool picture = grade.w > 1.5 && grade.x < 1.0;
	c = max(mix(vec3(dot(c, vec3(0.2126, 0.7152, 0.0722))), c, grade.y), 0.0) * (picture ? 1.0 : grade.x);
	if (picture) c = dimmed(c, grade.x);
	float s = sin(grade.z), k = cos(grade.z), third = (1.0 - k) / 3.0, half_ = s * 0.57735;
	return max(mat3(k + third, third + half_, third - half_, third - half_, k + third, third + half_, third + half_, third - half_, k + third) * c, 0.0); // about the greys
}
vec3 softly(vec2 at) // a lens open wide: many points of a disc, each of them soft already
{
	float turned = 6.2832 * hash(gl_FragCoord.xy), size = blur * misc.z, lod = max(log2(size * 0.22), 0.0);
	vec3 sum = vec3(0.0);
	for (int i = 0; i < 16; i++) {
		float a = 2.39996 * float(i) + turned, r = sqrt((float(i) + 0.5) / 16.0) * size;
		sum += min(textureLod(placeSoft, at + vec2(cos(a), sin(a)) * r / misc.yz, lod).rgb, vec3(12.0));
	}
	return sum / 16.0;
}

void main()
{
	vec3 v = normalize(world - eye.xyz);
	float f = min((0.045 + 0.955 * pow(1.0 - abs(v.z), 5.0)) * 2.4, 1.0) * look.x, up = max(world.y, 0.0);
	vec2 at = gl_FragCoord.xy / misc.yz, before = eye.xy + (world.xy - eye.xy) * ((kNotes - eye.z) / (world.z - eye.z));
	float key = abs(dFdx(world.x)) * misc.y; // how many keys the picture is wide, there
	vec2 moved = airAt(air, before).xy, pushed = moved * bends / key;
	vec3 c = blur > 0.0 ? softly(at - pushed * vec2(1.0, misc.y / misc.z)) : texture(placePicture, at - pushed * vec2(1.0, misc.y / misc.z)).rgb;
	if (grade.w > 0.5) c = graded(c);
	// Behind a wave the place is in its shade: over a bright one (a planet, clouds in the sun) its light would not be seen, nor
	// where two of them stand against each other.
	c *= 1.0 - dims * (1.0 - exp(-2.2 * dot(moved, moved))) * smoothstep(0.02, 0.35, dot(c, vec3(0.33)) + 0.10);
	float own = dot(c, vec3(0.33));
	c += (notesAt(notesPicture, world.xy, 4.0).rgb * 0.05 + notesAt(notesPicture, world.xy, 11.0).rgb * 0.08) / (1.0 + 4.0 * own);
	c += textureLod(keysMirrored, at, 2.0 + min(up * 0.5, 3.0)).rgb * exp(-up * 0.55) * f * 0.5;
	colour = vec4(c, 1.0);
}
