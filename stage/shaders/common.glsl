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
	                // 10 summer, 11 festival, 12 comet, 13 tide, 14 magic, 15 aura, 16 concert),
	                // then the picture's top on the panel, the skin's colour (0 to 1)
	vec4 pulse;     // what was just struck, as a light on the whole place; w: its force
	vec4 placing;   // x: over a real piano; the heights the notes appear between; w: the hands are of flesh
	vec4 skinColour, palmColour; // that flesh's, on the back of the hands and inside
};
const float kNotes = -0.35, kPanel = -1.1, kKeyLength = 6.38;
const vec3 kSwell = vec3(0.42, 0.95, 0.30); // a living note's air around its bar

float sq(float x) { return x * x; }
float fresnel(float c, float f0) { float k = 1.0 - clamp(c, 0.0, 1.0); return f0 + (1.0 - f0) * k * k * k * k * k; }
float hash(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }

// The room, dark, with a long soft lamp over the player: what gives the lacquer and the keys their sheen.
vec3 room(vec3 d)
{
	vec3 c = mix(vec3(0.0045, 0.006, 0.011), vec3(0.018, 0.023, 0.040), max(d.y, 0.0));
	float lamp = smoothstep(0.50, 0.80, d.y) * smoothstep(-0.40, 0.15, d.z) * (1.0 - 0.35 * smoothstep(0.2, 0.9, abs(d.x)));
	return c + vec3(0.90, 0.97, 1.12) * lamp * 1.05;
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
// The notes appear in the air, over a real piano.
float appearing(float y) { return smoothstep(placing.z, placing.y, y); }
float roundedBox(vec3 p, vec3 h, float r) { vec3 q = abs(p) - h + r; return length(max(q, vec3(0.0))) + min(max(q.x, max(q.y, q.z)), 0.0) - r; }
