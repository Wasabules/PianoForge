// SPDX-License-Identifier: AGPL-3.0-or-later
// The outlines of a place, smoothed in the picture itself (after Lottes' FXAA): where the light changes abruptly, a pixel
// takes from its neighbours along the edge that goes by. Drawing the place again with more points there gave no better a
// picture and cost 3 to 4 ms, its outlines being everywhere; this costs a tenth of one.
uniform sampler2D once; // the place, a point a pixel
out vec4 colour;

float light(vec3 c) { c = min(c, vec3(6.0)); return dot(c / (0.35 + c), vec3(0.30, 0.55, 0.15)); }
void main()
{
	ivec2 p = ivec2(gl_FragCoord.xy), most = textureSize(once, 0) - 1;
	vec2 one = 1.0 / vec2(most + 1), at = gl_FragCoord.xy * one;
	vec3 c = texelFetch(once, p, 0).rgb;
	float m = light(c);
	float a = light(texelFetch(once, clamp(p + ivec2(-1, -1), ivec2(0), most), 0).rgb), b = light(texelFetch(once, clamp(p + ivec2(1, -1), ivec2(0), most), 0).rgb);
	float d = light(texelFetch(once, clamp(p + ivec2(-1, 1), ivec2(0), most), 0).rgb), e = light(texelFetch(once, clamp(p + ivec2(1, 1), ivec2(0), most), 0).rgb);
	float low = min(m, min(min(a, b), min(d, e))), high = max(m, max(max(a, b), max(d, e)));
	colour = vec4(c, 1.0);
	if (high - low < max(0.022, 0.10 * high)) return;
	vec2 way = vec2((d + e) - (a + b), (a + d) - (b + e)); // along the edge
	float least = 1.0 / (min(abs(way.x), abs(way.y)) + max((a + b + d + e) * 0.03, 0.004));
	way = clamp(way * least, vec2(-8.0), vec2(8.0)) * one;
	vec3 near_ = 0.5 * (min(texture(once, at - way / 6.0).rgb, vec3(6.0)) + min(texture(once, at + way / 6.0).rgb, vec3(6.0)));
	vec3 wide = 0.5 * near_ + 0.25 * (min(texture(once, at - way * 0.5).rgb, vec3(6.0)) + min(texture(once, at + way * 0.5).rgb, vec3(6.0)));
	float k = light(wide);
	colour.rgb = k < low || k > high ? near_ : wide; // (too far along: another edge)
}
