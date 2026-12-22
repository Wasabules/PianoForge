// SPDX-License-Identifier: AGPL-3.0-or-later
// The light to a picture: the bloom over it, a film's curve that lets the brightest go to white, and a grain finer than
// a level, so that the dark panel shows no bands.
in vec2 uv; // (upside down: the rows go out from the top)
uniform sampler2D image;
uniform sampler2D bloom;
uniform vec4 grade; // x: the bloom
out vec4 colour;
vec3 film(vec3 x) { return clamp(x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
void main()
{
	vec2 at = vec2(uv.x, 1.0 - uv.y);
	vec4 c = textureLod(image, at, 0.0), b = textureLod(bloom, at, 0.0);
	vec3 l = c.rgb + b.rgb * grade.x;
	l *= 1.0 - 0.22 * dot(uv - 0.5, uv - 0.5) * (1.0 - look.y);
	// a colour past white pales instead of turning into its neighbour (blue to cyan, orange to yellow)
	float peak = max(l.r, max(l.g, l.b));
	l = mix(l, vec3(peak), 0.60 * smoothstep(1.2, 9.0, peak));
	vec3 o = pow(film(l * 1.05), vec3(1.0 / 2.2));
	o += (hash(gl_FragCoord.xy + fract(misc.x) * 61.0) - 0.5) / 255.0;
	float a = look.y > 0.5 ? clamp(max(c.a, max(o.r, max(o.g, o.b))), 0.0, 1.0) : 1.0;
	colour = vec4(clamp(o, 0.0, a), a); // premultiplied
}
