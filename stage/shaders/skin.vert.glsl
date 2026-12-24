// SPDX-License-Identifier: AGPL-3.0-or-later
// The hand of flesh: the scan bent on its bones (hand_skin.cpp), and what light comes to each of its points: the notes'
// own, the lamps', and how open it is, that the solid of the glass hands tells (hands_common.glsl).
layout(location = 0) in vec4 place;    // / 2048
layout(location = 1) in vec4 normal;   // / 127
layout(location = 2) in vec4 bones;
layout(location = 3) in vec4 weights;  // / 255
layout(location = 4) in vec4 skin;     // / 4096: along the finger, on its back, on its nail
layout(std140) uniform LightBlock { vec4 lights[176]; }; // two a light: x, y0, y1, width; colour; from 128 on, two a key that shines: x, top, half its width, length; colour
layout(std140) uniform SkinBlock { vec4 rows[138]; };    // 23 bones of three rows, the left hand's then the right one's
uniform int which;
uniform int mirror;
uniform sampler2D lightWhite; // the notes' light on the keys (keylight.frag.glsl)
uniform sampler2D handsWhite; // what the hands leave there of each lamp and of the room (handshade.frag.glsl)
out vec3 world, n, own;        // own: where it is on the hand itself, open
out float bent;                // how far the nearest joint of its finger is bent: 0 straight, 1 by a right angle
flat out vec4 raised;          // how far each long finger is up from the palm: its tendon stands out
out vec4 on;                   // skin
out vec3 near, through;        // the light of the notes and of the keys on it, and what of the notes' comes through the flesh
out vec4 open;                 // to each lamp, and to the room

const vec3 kRound = vec3(0.42, 0.20, 0.13); // in flesh the light goes round, the red the furthest
vec3 round_(float facing) { return max((facing + kRound) / (1.0 + kRound), 0.0); }

// The notes' light on a point of skin, the other fingers' shade in it; and what of it comes through a finger before one.
vec3 fromNotes(vec3 p, vec3 m, vec3 v, out vec3 behind)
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
			if (facing > -0.42 && power * max(c.r, max(c.g, c.b)) > 0.004)
				sum += c * power * round_(facing) * (1.0 - handHides(which, p + m * 0.06, to / d, d, 0.10 + 0.20 * tall / d, 63));
			behind += c * power * max(-facing, 0.0) * pow(max(dot(v, to) / d, 0.0), 2.0);
		}
	}
	return sum;
}

// The light of the keys that shine, from below: each seen from three of its places.
vec3 fromKeys(vec3 p, vec3 m)
{
	vec3 sum = vec3(0.0);
	int count = int(palmColour.w + 0.5);
	for (int i = 0; i < count; i++) {
		vec4 key = lights[128 + 2 * i];
		vec3 c = lights[129 + 2 * i].rgb;
		if (abs(p.x - key.x) > 5.0) continue;
		for (int k = 0; k < 3; k++) {
			float z = key.w * (float(k) + 0.5) / 3.0, back = 1.0 - z / kKeyLength, area_ = key.z * 2.0 * key.w / 3.0;
			vec3 to = vec3(clamp(p.x, key.x - key.z, key.x + key.z), key.y, z) - p;
			float d2 = dot(to, to), d = sqrt(d2), facing = dot(m, to) / d;
			if (to.y > 0.0 || facing < -0.42) continue;
			sum += c * (key.z > 0.4 ? 0.15 + 0.85 * back * back : 0.05 + 0.30 * back * back) * area_ * (-to.y / d) / (3.1416 * d2 + area_) * round_(facing) * (1.0 - handHides(which, p + m * 0.06, to / d, d, 0.30, 31));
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
	for (int f = 0; f < 4; f++) raised[f] = smoothstep(-0.40, 0.15, dot(way(4 * f + 4), hands[which].back.xyz));
	world = vec3(dot(x, p), dot(y, p), dot(z, p));
	n = normalize(vec3(dot(x.xyz, m), dot(y.xyz, m), dot(z.xyz, m)));
	gl_Position = (mirror == 1 ? mirrorProjection : viewProjection) * vec4(world, 1.0);

	// (The solid is a little thinner than the scan: looked at from outside both.)
	vec3 from = world + n * 0.06;
	vec2 taken = handCovers(which, from, n);
	int other = 1 - which;
	float there = abs(hands[other].bounds[5].x - world.x) < 9.0 ? hands[other].tint.w : 0.0;
	if (there > 0.0) taken += there * handCovers(other, from, n);
	vec4 shades = vec4(1.0);
	for (int i = 0; i < lamps(); i++) {
		vec4 lamp = lampFrom(i, from);
		float wide = wideFrom(i, lamp);
		if (dot(n, lamp.xyz) < -0.45) continue; // (its other side: nothing comes there)
		shades[i] = 1.0 - handHides(which, from, lamp.xyz, 1e3, wide, 127);
		if (there > 0.0) shades[i] *= 1.0 - there * handHides(other, from, lamp.xyz, 1e3, wide, 127);
	}
	// Of the half of the world it faces, how much is still the room above, and the keys below.
	vec2 half_ = 0.5 + vec2(0.5, -0.5) * n.y, left_ = max(half_ - taken, 0.10 * half_);
	open = vec4(shades.xyz, left_.x / max(half_.x, 0.01));
	// The keys below send back what they get: as much of the lamps as the hands leave there, the notes' light.
	vec2 at = world.xz + n.xz * clamp(world.y, 0.0, 2.0), wide = vec2(1.0 / (area.y - area.x), 1.0 / 8.0), blur = vec2(0.2 + 0.4 * clamp(world.y, 0.0, 3.0));
	vec3 sent = vec3(0.0);
	for (int i = 0; i < 4; i++) {
		vec2 q = at + blur * (vec2(i & 1, i >> 1) * 2.0 - 1.0);
		vec4 leaves = textureLod(handsWhite, (q - vec2(area.x, 0.0)) * wide, 0.0);
		vec3 gets = roomLight.rgb * leaves.w;
		for (int k = 0; k < lamps(); k++) {
			vec4 lamp = lampFrom(k, vec3(q.x, 0.0, q.y));
			gets += lampLight[k].rgb * max(lamp.y, 0.0) * lamp.w * leaves[k];
		}
		sent += (gets + textureLod(lightWhite, vec2((q.x - area.x) * wide.x, q.y / kKeyLength), 0.0).rgb * 1.7) * step(q.y, kKeyLength) * 0.25;
	}
	near = sent * 0.70 * left_.y;
	near += fromNotes(world, n, normalize(world - eye.xyz), through) + fromKeys(world, n) * 2.0 * look.w;
}
