// SPDX-License-Identifier: AGPL-3.0-or-later
// What every shader of the scene shares (put before each of them).
layout(std140) uniform FrameBlock {
	mat4 viewProjection;
	mat4 mirrorProjection;  // the scene seen in the panel
	vec4 eye;
	vec4 area;      // the notes' plane as drawn into its own picture: x0, x1, y0, y1
	vec4 misc;      // time, width, height, how many lights
	vec4 look;      // reflection, transparent, texels a key in the notes' picture, the light's power
	vec4 mood;      // which (0 glass, 1 water, 2 fire, 3 nature, 4 cosmos, 5 storm, 6 ice, 7 gold, 8 neon, 9 blossom,
	                // 10 summer, 11 festival, 12 comet, 13 tide, 14 magic, 15 aura, 16 concert, 17 tiles),
	                // then the picture's top on the panel, the skin's colour (0 to 1)
	vec4 pulse;     // what was just struck, as a light on the whole place; w: its force
	vec4 placing;   // x: over a real piano; the heights the notes appear between; w: the hands are of flesh
	vec4 skinColour, palmColour; // that flesh's, on the back of the hands and inside; w: how many keys shine by themselves (LightBlock)
	vec4 lampAt[3];    // toward each lamp (stage_lights.hpp, LitBy)
	vec4 lampLight[3]; // its colour and strength; w: the tangent of the angle half of it is seen under, which makes its shades soft
	vec4 roomLight;    // what comes from everywhere else; w: how many lamps there are
};
const float kNotes = -0.35, kPanel = -1.1, kKeyLength = 6.38;
const vec3 kSwell = vec3(0.42, 0.95, 0.30); // a living note's air around its bar

float sq(float x) { return x * x; }
float fresnel(float c, float f0) { float k = 1.0 - clamp(c, 0.0, 1.0); return f0 + (1.0 - f0) * k * k * k * k * k; }
float hash(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }

// What a film of oil or of varnish sends back of a light, by how rough it is (GGX).
float gloss(float nh, float nl, float nv, float rough)
{
	float a = rough * rough, d = nh * nh * (a * a - 1.0) + 1.0;
	return nl * a * a / (3.1416 * d * d) * 0.5 / max(mix(2.0 * nl * nv, nl + nv, a), 0.05);
}

// The way to a lamp from p, and how much of its light comes there: all of it over the middle of the keyboard, and everywhere
// if it is far away; the nearer it is, the more what is about it takes, and the less the rest.
vec4 lampFrom(int i, vec3 p)
{
	vec3 to = lampAt[i].xyz - p * lampAt[i].w;
	float d2 = dot(to, to);
	return vec4(to * inversesqrt(d2), min(1.0 / d2, 4.0));
}
int lamps() { return int(roomLight.w + 0.5); }
// How soft its shades are there: a lamp twice nearer is seen twice as wide.
float wideFrom(int i, vec4 lamp) { return min(lampLight[i].w * sqrt(lamp.w), 0.6); }

// The room, dark, with a long soft light over the player, as strong as the lamps: what gives the lacquer and the keys their sheen.
vec3 room(vec3 d)
{
	vec3 c = roomLight.rgb * mix(0.27, 1.05, max(d.y, 0.0)) * vec3(0.90, 0.95, 1.15);
	float lamp = smoothstep(0.50, 0.80, d.y) * smoothstep(-0.40, 0.15, d.z) * (1.0 - 0.35 * smoothstep(0.2, 0.9, abs(d.x)));
	return c + (lampLight[0].rgb + lampLight[1].rgb + lampLight[2].rgb) * lamp * 3.4;
}

vec2 notesUv(vec2 p) { return vec2((p.x - area.x) / (area.y - area.x), (p.y - area.z) / (area.w - area.z)); }
// The notes as a picture of their plane (premultiplied), seen as blurred as asked, in keys.
vec4 notesAt(sampler2D notes, vec2 p, float blur)
{
	vec2 uv = notesUv(p);
	float edge = smoothstep(-0.02, 0.0, uv.x) * smoothstep(1.02, 1.0, uv.x) * step(uv.y, 1.0) * step(0.0, uv.y);
	return textureLod(notes, uv, log2(max(blur * look.z, 1.0))) * edge;
}
// What a polished surface sees from p along r, but the keys: the notes in their plane, the panel behind, the room.
vec3 mirrored(sampler2D notes, vec3 p, vec3 r, float rough)
{
	vec3 c = room(r);
	if (r.z < -0.001) {
		float t = (kPanel - p.z) / r.z;
		vec3 h = p + r * t;
		if (h.y > -0.3 && look.y < 0.5)
			c = vec3(0.0035, 0.0042, 0.0065) + notesAt(notes, h.xy, 3.5).rgb * 0.05;
		t = (kNotes - p.z) / r.z;
		if (t > 0.0) {
			vec3 q = p + r * t;
			vec4 n = notesAt(notes, q.xy, rough * t);
			c = c * (1.0 - n.a) + n.rgb;
		}
	}
	return c;
}
// The air the strikes' waves go through, as a picture of the notes' plane from a little under the keys to well over them
// (air.frag.glsl): by how much it is moved there, in keys, how pressed, and where the fronts of several meet. A wave being as
// round as a ball, what it does to the keys at some distance of the notes' plane is what it does as high over them.
const float kAirLow = -1.0, kAirHigh = 15.0, kStrikeLine = 0.35;
vec4 airAt(sampler2D air, vec2 p)
{
	vec2 uv = vec2((p.x - area.x) / (area.y - area.x), (p.y - kAirLow) / (kAirHigh - kAirLow));
	return textureLod(air, uv, 0.0) * smoothstep(1.0, 0.88, uv.y) * step(0.0, uv.y);
}
vec4 airOver(sampler2D air, vec3 p) { return airAt(air, vec2(p.x, kStrikeLine + max(p.z - kNotes, 0.0))); }

// The notes appear in the air, over a real piano.
float appearing(float y) { return smoothstep(placing.z, placing.y, y); }
float roundedBox(vec3 p, vec3 h, float r) { vec3 q = abs(p) - h + r; return length(max(q, vec3(0.0))) + min(max(q.x, max(q.y, q.z)), 0.0) - r; }

// What a place throws on whatever is there, the keys and the hands: the light through leaves that move, lanterns in a row.
vec3 fromPlace(sampler3D cloud, vec3 p)
{
	int what = int(mood.x + 0.5);
	float t = misc.x;
	if (what == 10) {
		float leaf = textureLod(cloud, vec3(p.x * 0.105 + 0.010 * sin(t * 0.9), 0.2, p.z * 0.120 + 0.008 * sin(t * 1.3)), 0.0).b * 0.6 + textureLod(cloud, vec3(p.x * 0.04, 0.6, p.z * 0.05), 0.0).g * 0.4;
		return vec3(0.40, 0.36, 0.25) * smoothstep(0.47, 0.60, leaf);
	}
	if (what == 11) return vec3(0.55, 0.20, 0.055) * exp(-sq((fract(p.x / 6.5 + 0.3) - 0.5) * 3.4)) * (0.92 + 0.08 * sin(t * 7.0 + floor(p.x / 6.5) * 9.0));
	return vec3(0.0);
}
