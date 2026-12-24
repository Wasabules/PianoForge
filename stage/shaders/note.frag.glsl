// SPDX-License-Identifier: AGPL-3.0-or-later
// A note: a bar of tinted glass with a light in it. The ray goes in, bends, meets the light or comes out behind,
// where it finds what is already drawn.
in vec3 world;
in vec3 n;
flat in vec4 boxCentre, boxHalf, boxColour, boxExtra;
uniform sampler2D notesPicture;
uniform sampler2D behind;
out vec4 colour;

vec3 normalAt(vec3 p, vec3 h, float r)
{
	vec2 e = vec2(0.002, 0.0);
	vec3 g = vec3(roundedBox(p + e.xyy, h, r) - roundedBox(p - e.xyy, h, r), roundedBox(p + e.yxy, h, r) - roundedBox(p - e.yxy, h, r),
	              roundedBox(p + e.yyx, h, r) - roundedBox(p - e.yyx, h, r));
	float l = length(g); // nothing halfway between two faces, where a ray right ahead of the camera may stop
	return l > 1e-6 ? g / l : vec3(0.0, 0.0, -1.0);
}
vec3 beyond(vec3 p, vec3 d)
{
	if (d.z > -0.05) return vec3(0.004, 0.005, 0.008);
	vec3 h = p + d * min((kPanel - p.z) / d.z, 6.0);
	vec4 s = viewProjection * vec4(h, 1.0);
	return textureLod(behind, clamp(s.xy / s.w * 0.5 + 0.5, vec2(0.002), vec2(0.998)), 0.0).rgb;
}

void main()
{
	vec3 v = normalize(world - eye.xyz), m = normalize(n), h = boxHalf.xyz;
	float r = boxHalf.w, f = fresnel(-dot(v, m), 0.04);
	vec3 tint = boxColour.rgb, light = boxColour.rgb * boxColour.w;
	vec3 seen = mirrored(notesPicture, world + m * 0.05, reflect(v, m), 0.02);

	vec3 core = vec3(h.x * 0.36, max(h.y - 0.17, 0.04), 0.075);
	float coreRadius = min(0.07, core.y);
	vec3 p = world - boxCentre.xyz - m * 0.003, d = refract(v, m, 1.0 / 1.45);
	float t = 0.0, nearest = 1e3;
	bool hit = false;
	for (int i = 0; i < 22; i++) {
		vec3 q = p + d * t;
		float in_ = -roundedBox(q, h, r), to = roundedBox(q, core, coreRadius);
		nearest = min(nearest, to);
		if (to < 0.004) { hit = true; break; }
		if (in_ < 0.003 && i > 0) break;
		t += max(min(in_, to), 0.006);
	}
	vec3 q = p + d * t, c;
	float strike = boxExtra.x < 0.0 ? 0.0 : exp(-boxExtra.x / 0.25);
	if (hit) {
		// The light: white-hot in its middle, a slow shimmer running along it, faster when struck.
		float facing = clamp(dot(-d, normalAt(q, core, coreRadius)), 0.0, 1.0);
		float along = world.y * 1.7 - misc.x * (boxExtra.x < 0.0 ? 0.6 : 3.0) + boxExtra.y * 40.0;
		float shimmer = 0.90 + 0.10 * sin(along) * sin(along * 0.37 + 1.3);
		c = (light * 3.0 + vec3(boxColour.w) * (0.22 + 0.9 * facing * facing * (0.35 + strike))) * shimmer;
	} else {
		vec3 back = normalAt(q, h, r);
		vec3 out_ = refract(d, -back, 1.45);
		if (dot(out_, out_) < 0.1) out_ = reflect(d, -back);
		c = beyond(q + boxCentre.xyz, out_) * exp(-(1.0 - tint) * t * 1.6);
		// the light spreading in the thickness of the glass from the core
		c += light * (0.035 + 0.55 * exp(-nearest * 11.0));
	}
	// where it meets the keys' line it burns
	if (boxExtra.w > 0.5)
		c += (light + vec3(0.25 * boxColour.w)) * exp(-(world.y - 0.35) * 5.0) * (0.35 + 1.4 * strike);
	// The edges, where the light led along the glass comes out: a bright line on the round of the bar, a second and
	// thinner one inside it, stronger toward the top and the left as under the lamp.
	float in_ = -roundedBox(vec3(world.xy - boxCentre.xy, 0.0), vec3(h.xy, 1.0), r);
	vec2 where = (world.xy - boxCentre.xy) / h.xy;
	float lean = 0.70 + 0.30 * clamp(where.y - where.x * 0.6, -1.0, 1.0);
	float round_ = 1.0 - abs(m.z);
	float line = smoothstep(0.10, 0.75, round_) * 0.85 + 0.55 * exp(-sq((in_ - r * 0.62) / 0.018));
	c += (light * 1.25 + vec3(0.10 * boxColour.w)) * line * lean;
	colour = vec4(mix(c, seen * 1.3, f), 1.0);
	if (look.y > 0.5) colour.a = clamp(max(f, hit ? 1.0 : 0.55 + 0.45 * exp(-nearest * 6.0)), 0.0, 1.0), colour *= appearing(world.y);
}
