// SPDX-License-Identifier: AGPL-3.0-or-later
// The samples of a pixel into one, each weighed by how dark it is: a bright edge stays smooth.
#ifdef GL_ES // (a browser gives no shader such a picture: its points come here as one already)
uniform sampler2D samples;
uniform int count;
out vec4 colour;
void main()
{
	vec4 s = texelFetch(samples, ivec2(gl_FragCoord.xy), 0);
	colour = any(isnan(s)) || any(isinf(s)) ? vec4(0.0, 0.0, 0.0, 1.0) : s;
}
#else
uniform sampler2DMS samples;
uniform int count;
out vec4 colour;
void main()
{
	ivec2 p = ivec2(gl_FragCoord.xy);
	vec4 sum = vec4(0.0);
	float all = 0.0;
	for (int i = 0; i < count; i++) {
		vec4 s = texelFetch(samples, p, i);
		if (any(isnan(s)) || any(isinf(s))) continue; // (one such pixel, and the bloom would spread it over the picture)
		float w = 1.0 / (1.0 + max(s.r, max(s.g, s.b)));
		sum += s * w;
		all += w;
	}
	colour = all > 0.0 ? sum / all : vec4(0.0, 0.0, 0.0, 1.0);
}
#endif
