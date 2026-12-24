// SPDX-License-Identifier: AGPL-3.0-or-later
// The keyboard: ivory and ebony under a coat of varnish, the lacquer around them, the felt.
in vec3 world;
in vec3 n;
flat in vec4 boxCentre, boxHalf, boxColour, boxExtra;
uniform sampler2D notesPicture;  // the notes' plane
uniform sampler2D lightWhite;    // the notes' light on the white keys (x along, y from the back to the front), shadows in
uniform sampler2D lightBlack;    // the same at the height of the black ones
uniform sampler2D handsWhite;    // the hands over them (handshade.frag.glsl)
uniform sampler2D handsBlack;
uniform int mirror;
uniform sampler3D cloud;
uniform sampler2D air;           // the waves of the strikes, which go over the keys too
uniform sampler2D airLit;
out vec4 colour;

float time_() { return misc.x; }
vec4 noise(vec3 p) { return textureLod(cloud, p, 0.0); }
// What the living moods leave on the keys: the water that wets them, embers in their joints, moss, frost, veins of gold,
// petals. It changes what they are made of, their varnish (how much it mirrors), and may shine by itself.
vec3 dress(int kind, inout vec3 albedo, inout vec3 m, inout float varnish, float top)
{
	int what = int(mood.x + 0.5);
	bool black = kind == 1;
	vec3 shine = vec3(0.0);
	float back = clamp(1.0 - world.z / kKeyLength, 0.0, 1.0), joint = black ? 0.285 - abs(world.x - boxCentre.x) : 0.483 - abs(world.x - boxCentre.x);
	// The flanks of a key: how far under its edge, and how much of the light that comes out of the joint is left there.
	float under = max((black ? 0.52 : 0.0) - world.y - boxExtra.x * clamp(world.z / kKeyLength, 0.0, 1.0), 0.0), edge = mix(under, max(joint, 0.0), smoothstep(0.3, 0.7, top));
	float rising = black ? mix(exp(-max(world.y, 0.0) * 7.0), 1.0, 0.25 * top) : 1.0;
	vec4 a = noise(vec3(world.x * 0.11, world.y * 0.2, world.z * 0.11)), b = noise(vec3(world.x * 0.37, 0.3, world.z * 0.37));
	if (what == 1 || what == 5 || what == 13) { // wet: a film, drops standing on it
		vec2 q = world.xz * 3.1, id = floor(q);
		float h = hash(id), r = 0.10 + 0.26 * fract(h * 17.0);
		vec2 at = fract(q) - 0.5 - 0.2 * vec2(sin(h * 40.0), cos(h * 70.0));
		float l = length(at), drop = step(0.45, h) * smoothstep(r, r * 0.8, l) * top;
		m = normalize(m + vec3(at.x, 0.0, at.y) / max(r, 0.05) * drop * 0.55 + vec3(a.r - 0.5, 0.0, a.a - 0.5) * 0.10 * top);
		varnish = 1.0 + (1.6 * smoothstep(0.35, 0.65, a.g) + 2.2 * drop) * (what == 5 ? 1.0 : 0.8);
		albedo *= 1.0 - 0.12 * smoothstep(0.4, 0.7, a.g);
	} else if (what == 2) { // embers in the joints, ash
		float live = pow(clamp(noise(vec3(world.x * 0.21, time_() * 0.05, world.z * 0.13)).g * 1.5 - 0.35, 0.0, 1.0), 2.0);
		shine = vec3(1.0, 0.19, 0.025) * (smoothstep(0.055, 0.0, joint) * rising * (0.25 + 1.7 * live) + (black ? 1.4 : 0.35) * pow(1.0 - abs(2.0 * b.r - 1.0), 22.0) * live) * (0.45 + 0.8 * pulse.w) * (0.35 + 0.65 * back);
		albedo *= mix(1.0, 0.62, smoothstep(0.45, 0.8, a.g) * back);
	} else if (what == 3) { // moss from the back and the joints
		float moss = smoothstep(0.50, 0.68, a.g * 0.55 + b.a * 0.35 + 0.34 * back * back + 0.16 * smoothstep(0.12, 0.0, joint)) * top;
		albedo = mix(albedo, mix(vec3(0.030, 0.075, 0.012), vec3(0.090, 0.150, 0.020), b.g), moss);
		m = normalize(m + (noise(world * 1.3).rag - 0.5) * 0.9 * moss);
		varnish = 1.0 - moss;
	} else if (what == 4 || what == 12) { // stars in the varnish
		vec2 q = world.xz * 4.0, id = floor(q);
		float h = hash(id);
		vec2 at = fract(q) - 0.5 - 0.6 * (vec2(fract(h * 71.0), fract(h * 113.0)) - 0.5);
		shine = (vec3(0.6, 0.7, 1.0) * step(0.80, h) * exp(-dot(at, at) * 160.0) * pow(0.5 + 0.5 * sin(time_() * (1.0 + 3.0 * h) + h * 80.0), 3.0) * 0.8 + mix(vec3(0.05, 0.01, 0.09), vec3(0.01, 0.04, 0.08), a.r) * smoothstep(0.45, 0.75, a.g) * 0.7) * top * (black ? 1.0 : 0.45);
	} else if (what == 6) { // frost, ferns of it from the edges
		float fern = pow(1.0 - abs(2.0 * noise(vec3(world.x * 0.30 + b.r * 0.2, 0.7, world.z * 0.20)).a - 1.0), 5.0), edge = max(back * back, smoothstep(0.16, 0.0, joint));
		float frost = clamp(smoothstep(0.40, 0.80, a.g * 0.6 + 0.45 * edge) * (0.45 + 0.75 * fern), 0.0, 1.0) * (0.3 + 0.7 * top);
		albedo = mix(albedo, vec3(0.62, 0.76, 0.88), frost * 0.85);
		varnish = 1.0 - 0.6 * frost;
		float h = hash(floor(world.xz * 24.0));
		shine = vec3(0.7, 0.9, 1.1) * step(0.965, h) * frost * pow(0.5 + 0.5 * sin(time_() * 2.0 + h * 900.0), 6.0) * 0.7;
	} else if (what == 7) { // mended with gold
		float vein = smoothstep(0.013, 0.005, abs(noise(vec3(world.x * 0.062, 0.1, world.z * 0.047)).r - 0.5 + 0.05 * (b.r - 0.5)) + 0.004 * b.g) * top, rim = smoothstep(0.034, 0.014, edge) * step(world.z, 4.2);
		float g = max(vein, black ? rim : 0.0);
		albedo = mix(albedo, vec3(0.55, 0.30, 0.055), g);
		varnish = 1.0 + 7.0 * g;
		shine = vec3(0.9, 0.48, 0.10) * g * (0.04 + 0.25 * pulse.w);
	} else if (what == 8 || what == 16) { // light between the keys
		vec3 line = what == 16 ? pulse.rgb * 0.9 + 0.5 + 0.5 * cos(6.2832 * (vec3(0.0, 0.33, 0.67) + world.x * 0.02 - time_() * 0.12)) : mix(vec3(0.05, 0.75, 1.0), vec3(1.0, 0.08, 0.75), 0.5 + 0.5 * sin(world.x * 0.24 + time_() * 0.5));
		shine = line * smoothstep(0.050, 0.0, joint) * rising * (0.16 + 0.8 * pulse.w) * (black ? 1.2 : 0.40) * (0.35 + 0.65 * top);
		varnish = 1.6;
	} else if (what == 9) { // petals fallen there
		for (int i = 0; i < 2; i++) {
			vec2 q = world.xz * (1.15 + 0.5 * float(i)) + float(i) * 7.7, id = floor(q);
			float h = hash(id + float(i)), t = h * 40.0;
			vec2 at = (fract(q) - 0.5 - 0.24 * vec2(sin(h * 50.0), cos(h * 90.0))) * mat2(cos(t), -sin(t), sin(t), cos(t)) / 0.17;
			float y = at.y * 0.5 + 0.5, w = y > 0.0 && y < 1.0 ? sqrt(y) * sqrt(max(1.0 - pow(y, 5.0), 0.0)) * 0.72 - 0.2 * exp(-at.x * at.x * 30.0) * smoothstep(0.8, 1.0, y) : -1.0;
			float petal = smoothstep(0.08, -0.05, abs(at.x) - w) * step(0.52, h) * top;
			albedo = mix(albedo, mix(vec3(0.80, 0.33, 0.45), vec3(0.88, 0.62, 0.68), y), petal);
			varnish *= 1.0 - 0.85 * petal;
		}
	} else if (what == 10) { // the light through the leaves
		shine = albedo * fromPlace(cloud, world) * (0.25 + 0.75 * top);
	} else if (what == 11) { // the lanterns over it
		shine = albedo * fromPlace(cloud, world) * (0.3 + 0.7 * top) + (black ? vec3(0.055, 0.004, 0.003) : vec3(0.0)) * top;
	} else if (what == 14) { // mother-of-pearl, and plum with glitter
		vec3 pearl = 0.5 + 0.5 * cos(6.2832 * (vec3(0.0, 0.33, 0.67) + world.x * 0.045 + world.z * 0.09 + a.r * 0.8 + dot(m, vec3(0.3))));
		albedo = black ? vec3(0.060, 0.010, 0.045) : mix(albedo, albedo * (0.75 + 0.45 * pearl) * vec3(1.0, 0.88, 0.96), 0.75);
		float h = hash(floor(world.xz * 18.0));
		shine = (vec3(1.0, 0.75, 0.9) * step(black ? 0.93 : 0.985, h) * pow(0.5 + 0.5 * sin(time_() * (1.5 + 2.0 * h) + h * 700.0), 8.0) * 0.9) * top;
		varnish = 1.5;
	} else if (what == 15) { // cracks that light up at each blow
		float crack = smoothstep(0.030, 0.010, abs(noise(vec3(world.x * 0.075, 0.6, world.z * 0.060)).r - 0.5 + 0.10 * (b.r - 0.5))) * top;
		albedo *= 1.0 - 0.65 * crack;
		shine = (pulse.rgb * 1.6 + vec3(0.10, 0.03, 0.09)) * crack * (0.25 + 0.75 * back);
	}
	return shine;
}

// How far the nearest black keys hide the room from a white key's top.
float beside(vec3 p)
{
	float x = p.x + 5.0, shade = 1.0; // C-1's octave starts at a multiple of 7
	float octave = floor(x / 7.0) * 7.0;
	const float at[7] = float[7](0.88, 2.12, 3.85, 5.0, 6.15, 7.88, -0.85);
	float past = max(p.z - 4.04, 0.0);
	for (int i = 0; i < 7; i++) {
		float d = max(abs(x - octave - at[i]) - 0.285, 0.0);
		float far = length(vec2(d, past));
		shade *= 1.0 - 0.50 * exp(-far * 5.5) - 0.12 * exp(-far * 1.6);
	}
	return shade;
}

// A lamp's light among the keys, on a white one: the black ones stand in its way (the less of one a ray goes through, the
// paler its shade), and so does the neighbour of a key that is down.
float amongKeys(vec3 p, vec3 to, float wide)
{
	vec2 way = to.xz / max(to.y, 0.08); // along the keyboard and to the player, by how much it goes up
	float low = max(-p.y, 0.0), soft = 0.05 + 0.9 * wide, edge = 0.483 + (way.x < 0.0 ? p.x - boxCentre.x : boxCentre.x - p.x);
	float open = smoothstep(-soft * low, soft * low + 0.02, edge / max(abs(way.x), 0.05) - low);
	vec2 slide = way * (0.50 - p.y) + 1e-4;
	float x = p.x + 5.0, octave = floor(x / 7.0) * 7.0; // (C-1's octave starts at a multiple of 7)
	const float at[9] = float[9](0.88, 2.12, 3.85, 5.0, 6.15, 7.88, 9.12, -0.85, -2.0);
	for (int i = 0; i < 9; i++) {
		float c = octave + at[i];
		if (abs(c - x) > 0.30 + abs(slide.x)) continue;
		vec2 s = (vec2(c - 0.285, -1.0) - vec2(x, p.z)) / slide, t = (vec2(c + 0.285, 4.04) - vec2(x, p.z)) / slide, lo = min(s, t), hi = max(s, t);
		float in_ = min(min(hi.x, hi.y), 1.0) - max(max(lo.x, lo.y), 0.0);
		if (in_ > 0.0) open *= 1.0 - smoothstep(0.0, soft + 0.10, in_ * length(slide));
	}
	return open;
}

// The hands over it (handshade.frag.glsl): what they leave of each lamp, then of the room, or the light of their bones.
vec4 handsOver(vec3 p)
{
	vec2 at = vec2((p.x - area.x) / (area.y - area.x), p.z / 8.0);
	return mix(texture(handsWhite, at), texture(handsBlack, at), clamp(p.y / 0.5, 0.0, 1.0));
}

void main()
{
	vec3 v = normalize(world - eye.xyz);
	vec3 m = normalize(n);
	int kind = int(boxCentre.w + 0.5);
	vec2 at = vec2((world.x - area.x) / (area.y - area.x), clamp(world.z / kKeyLength, 0.0, 1.0));
	float top = max(m.y, 0.0), side = 1.0 - top;
	vec3 albedo, notes;
	float rough = 0.07, sky = 1.0, slit = 1.0, polish = 0.04 + 0.11 * look.x; // (varnish mirrors a twentieth of what is before it: more, as asked)
	if (kind == 0) {
		albedo = vec3(0.80, 0.785, 0.75);
		notes = texture(lightWhite, at).rgb * (top + 0.25 * side * step(m.z, 0.5));
		sky = mix(1.0, beside(world), top) * smoothstep(-1.1, -0.1, world.y);
		if (m.z > 0.5) sky *= 0.55; // the front, over the key slip
		slit = mix(1.0, max(0.10, exp(min(world.y + boxExtra.x * clamp(world.z / kKeyLength, 0.0, 1.0), 0.0) * 9.0)), smoothstep(0.4, 0.9, abs(m.x)));
		sky *= slit; // between two keys, hardly any light goes down
		notes *= slit;
	} else if (kind == 1) {
		albedo = vec3(0.012, 0.012, 0.0135);
		rough = 0.09;
		polish = 0.04 + 0.085 * look.x;
		notes = mix(texture(lightWhite, at).rgb * 0.8, texture(lightBlack, at).rgb, clamp(world.y / 0.5, 0.0, 1.0));
		sky = mix(0.45, 1.0, clamp(world.y / 0.5, 0.0, 1.0));
	} else if (kind == 2) {
		albedo = boxColour.rgb;
		rough = 0.07;
		notes = texture(lightBlack, at).rgb * top;
	} else {
		albedo = boxColour.rgb;
		rough = 1.0;
		notes = texture(lightBlack, vec2(at.x, 0.02)).rgb * 0.6;
	}
	if (placing.x > 0.5) { // over a real piano: the light its keys take, nothing of our own keys
		if (kind > 1) discard;
		float back = 1.0 - clamp(world.z / kKeyLength, 0.0, 1.0), glow = boxColour.w * look.w;
		vec3 r = reflect(v, m), c = notes * (kind == 0 ? 0.62 : 0.10) * mix(1.0, beside(world), kind == 0 ? top : 0.0);
		c += boxColour.rgb * glow * (kind == 0 ? 0.30 + 0.90 * back * back : 0.10 + 0.40 * back * back);
		if (r.z < -0.001) {
			vec3 q = world + r * ((kNotes - world.z) / r.z);
			c += notesAt(notesPicture, q.xy, 0.12 * length(q - world)).rgb * fresnel(-dot(v, m), 0.04) * 0.8;
		}
		colour = vec4(c, 0.0);
		return;
	}
	float varnish = 1.0;
	vec3 shine = kind < 2 && mood.x > 0.5 ? dress(kind, albedo, m, varnish, top) : vec3(0.0);
	if (kind < 3 && mood.x > 0.5 && mirror == 0) { // what the varnish shows sways as a wave passes; on wet keys the water ripples
		bool wet = mood.x == 1.0 || mood.x == 5.0 || mood.x == 13.0;
		vec4 moved = airOver(air, world), front = airOver(airLit, world);
		m = normalize(m + vec3(moved.x, 0.0, moved.y) * top * (wet ? 0.16 : 0.08));
		shine += front.rgb * top * (kind == 0 ? 0.022 : 0.045) * look.w;
		if (wet) shine += (front.rgb * 0.7 + 0.12 * front.a) * sq(max(moved.z, 0.0)) * top * (kind == 0 ? 0.20 : 0.12) * look.w;
	}
	vec4 over = vec4(1.0);
	vec3 glass = vec3(1.0), glow = vec3(0.0); // (a hand of glass lets some of a lamp through, in its colour)
	float air = 1.0;                          // what is left of the room
	if (kind < 3 && mirror == 0) {
		over = handsOver(world);
		if (placing.w > 0.5) air = over.w;
		else {
			vec3 tint = mix(hands[0].tint.rgb, hands[1].tint.rgb, smoothstep(-1.5, 1.5, abs(world.x - hands[0].bounds[5].x) - abs(world.x - hands[1].bounds[5].x)));
			glass = 0.30 + 0.30 * tint;
			glow = tint * over.w * 0.16;
		}
	}
	vec3 light = roomLight.rgb * (0.4 + 0.6 * top + 5.0 * max(m.z, 0.0)) * sky * air, gleam = vec3(0.0); // (the player's side is the room's lighter one)
	for (int i = 0; i < lamps(); i++) {
		vec4 lamp = lampFrom(i, world);
		float facing = dot(m, lamp.xyz), wide = wideFrom(i, lamp);
		if (facing <= 0.0) continue;
		vec3 comes = lampLight[i].rgb * lamp.w * (placing.w > 0.5 ? vec3(over[i]) : mix(glass, vec3(1.0), over[i]));
		if (kind == 0) comes *= slit * amongKeys(world, lamp.xyz, wide);
		light += comes * facing;
		if (kind != 3) { // in the varnish: on the edges that turn to it
			vec3 h = normalize(lamp.xyz - v);
			gleam += comes * varnish * 3.0 * fresnel(dot(lamp.xyz, h), 0.045) * gloss(max(dot(m, h), 0.0), facing, max(-dot(v, m), 0.02), 0.24 + 0.5 * wide);
		}
	}
	vec3 c = albedo * (light + notes * 1.7 * (0.7 + 0.3 * air) + glow * look.w) + shine + gleam;
	if (kind < 2 && boxColour.w > 0.0) { // a key that plays: tinted, and lit from its back
		float back = 1.0 - clamp(world.z / kKeyLength, 0.0, 1.0);
		float lit = boxColour.w * look.w;
		vec3 tinted = mix(c, dot(c, vec3(0.3, 0.6, 0.1)) * (boxColour.rgb * 1.7 + 0.03), 0.94 * min(lit * 1.5, 1.0));
		c = tinted + boxColour.rgb * lit * (kind == 0 ? 0.15 + 0.85 * back * back : 0.05 + 0.30 * back * back);
	}
	if (kind != 3) {
		float f = fresnel(-dot(v, m), polish);
		vec3 r = reflect(v, m);
		vec3 seen = mirrored(notesPicture, world, r, rough);
		if (kind < 2 && mirror == 0 && placing.w > 0.5) // the fingers over it are seen in the varnish too, dark: they hide what is behind them
			for (int h = 0; h < 2; h++) {
				vec3 to = hands[h].bounds[5].xyz - world;
				if (hands[h].tint.w <= 0.0 || abs(to.x) > 7.0) continue;
				seen = mix(seen, skinColour.rgb * (roomLight.rgb * 1.5 + lampLight[0].rgb * 0.22 + notes * 0.5), hands[h].tint.w * handHides(h, world, r, 1e3, 0.05, 63));
			}
		if (kind == 0) seen *= sky * mix(1.0, sky, 0.4);
		c += seen * f * varnish * (placing.w > 0.5 ? 0.35 + 0.65 * air : 1.0) * (mirror == 1 ? 0.5 : 1.0) * (kind == 2 ? 1.6 : 1.0);
	}
	colour = vec4(c, 1.0);
}
