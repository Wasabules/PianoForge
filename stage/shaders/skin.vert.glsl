// SPDX-License-Identifier: AGPL-3.0-or-later
// The hand of flesh: the scan bent on its bones (hand_skin.cpp), and what light comes to each of its points: the notes'
// own, the lamp's, and how open it is, that the solid of the glass hands tells (hands_common.glsl).
layout(location = 0) in vec4 place;    // / 2048
layout(location = 1) in vec4 normal;   // / 127
layout(location = 2) in vec4 bones;
layout(location = 3) in vec4 weights;  // / 255
layout(location = 4) in vec4 skin;     // / 4096: along the finger, on its back, on its nail
layout(std140) uniform LightBlock { vec4 lights[128]; }; // two a light: x, y0, y1, width; colour
layout(std140) uniform SkinBlock { vec4 rows[138]; };    // 23 bones of three rows, the left hand's then the right one's
uniform int which;
uniform int mirror;
out vec3 world, n, own;        // own: where it is on the hand itself, open
out float bent;                // how far the nearest joint of its finger is bent: 0 straight, 1 by a right angle
out float slender;             // on a long finger (1), on the thumb or the palm (0)
flat out vec4 raised;          // how far each long finger is up from the palm: its tendon stands out
out vec4 on;                   // skin
out vec3 near, through;        // the notes' light on it, and what of it comes through the flesh
out vec3 open;                 // to the room, to the lamp; how near it is to a tip that plays

vec3 lit(vec3 p, vec3 m, vec3 v, out vec3 behind)
{
	vec3 sum = vec3(0.0);
	behind = vec3(0.0);
	int count = int(misc.w + 0.5);
	for (int i = 0; i < count; i++) {
		vec4 l = lights[2 * i];
		vec3 c = lights[2 * i + 1].rgb;
		float dx = p.x - l.x, tall = min(l.z - l.y, 6.0);
		if (dx * dx + l.y * l.y > 170.0 || l.y > 9.0) continue;
		for (int k = 0; k < 2; k++) {
			vec3 to = vec3(l.x, l.y + tall * (0.25 + 0.5 * float(k)), kNotes) - p;
			float d2 = dot(to, to), d = sqrt(d2), power = l.w * tall * 0.5 * 2.1 / (d2 + 0.6), facing = dot(m, to) / d;
			// flesh: the light goes round, the red the furthest
			sum += c * power * max((facing + vec3(0.42, 0.20, 0.13)) / (1.0 + vec3(0.42, 0.20, 0.13)), 0.0);
			behind += c * power * max(-facing, 0.0) * pow(max(dot(v, to) / d, 0.0), 2.0);
		}
	}
	return sum;
}

vec3 way(int point) { return normalize(hands[which].fingers[point + 1].xyz - hands[which].fingers[point].xyz); }

void main()
{
	vec4 p = vec4(place.xyz / 2048.0, 1.0);
	vec3 m = normal.xyz / 127.0;
	vec4 x = vec4(0.0), y = vec4(0.0), z = vec4(0.0);
	for (int i = 0; i < 4; i++) {
		int b = 69 * which + 3 * int(bones[i] + 0.5);
		float w = weights[i] / 255.0;
		x += rows[b] * w; y += rows[b + 1] * w; z += rows[b + 2] * w;
	}
	own = p.xyz;
	on = skin / 4096.0;
	int b = int(bones[0] + 0.5), f0 = b >= 6 && b < 21 ? 4 * ((b - 6) / 3) : 4;
	bent = 1.0 - clamp(on.x < 1.5 ? dot(way(f0), way(f0 + 1)) : dot(way(f0 + 1), way(f0 + 2)), 0.0, 1.0);
	slender = b >= 9 && b < 21 ? 1.0 : 0.0;
	for (int f = 0; f < 4; f++) raised[f] = smoothstep(-0.40, 0.15, dot(way(4 * f + 4), hands[which].back.xyz));
	world = vec3(dot(x, p), dot(y, p), dot(z, p));
	n = normalize(vec3(dot(x.xyz, m), dot(y.xyz, m), dot(z.xyz, m)));
	gl_Position = (mirror == 1 ? mirrorProjection : viewProjection) * vec4(world, 1.0);

	// The solid is a little thinner than the scan: looked at from outside both.
	vec3 up = normalize(vec3(-0.35, 1.0, 0.30));
	float air = clamp(handAt(which, world + n * 0.42, 127).x / 0.36, 0.0, 1.0) * 0.6 + clamp(handAt(which, world + n * 0.95, 127).x / 0.85, 0.0, 1.0) * 0.4, lamp = 1.0;
	for (int i = 0; i < 3; i++) {
		float s = 0.45 + 0.55 * float(i);
		lamp = min(lamp, clamp(0.25 + handAt(which, world + n * 0.12 + up * s, 127).x / (0.35 * s), 0.0, 1.0));
	}
	// In a fold, the skin lights the skin before it: never black there, but red (skin.frag.glsl).
	air = 0.26 + 0.74 * air;
	lamp = 0.14 + 0.86 * lamp;
	// The keys under it hide the room below, and send back some of the lamp (skin.frag.glsl).
	float below = max(-n.y, 0.0) * step(world.z, kKeyLength);
	open = vec3(air * mix(1.0, smoothstep(-0.1, 1.6, world.y), below), lamp, 0.0);
	near = lit(world, n, normalize(world - eye.xyz), through) * (0.35 + 0.65 * air);
	for (int f = 0; f < 5; f++) {
		vec3 d = world - hands[which].fingers[4 * f + 3].xyz;
		open.z += hands[which].light[f].x * exp(-dot(d, d) * 5.0);
	}
}
