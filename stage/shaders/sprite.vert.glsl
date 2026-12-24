// SPDX-License-Identifier: AGPL-3.0-or-later
// Sparks (0), the strikes' flares (1), motes (2) and shafts of light (3): squares facing the camera, a spark drawn out
// along its way, a shaft standing on the keys' line. From 4 on, what the living moods throw up (scene.hpp, SpriteKind).
layout(location = 0) in vec4 place;   // w: its size
layout(location = 1) in vec4 way;     // w: its kind
layout(location = 2) in vec4 tint;    // w: its phase
uniform sampler2D notesPicture;
uniform sampler2D air;
out vec2 q;
flat out vec4 colour;
flat out float kind;
flat out vec2 extra;
void main()
{
	q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)) * 2.0 - 1.0;
	kind = way.w;
	colour = tint;
	bool room = place.w < 0.0; // in the whole room, over a real piano
	float large = abs(place.w);
	vec3 at = place.xyz;
	if (!room && kind != 1.0 && kind != 3.0 && kind != 12.0 && kind != 17.0 && kind != 18.0) // the waves of the strikes push what flies
		at.xy += airAt(air, at.xy).xy * 0.9;
	vec4 c = viewProjection * vec4(at, 1.0);
	vec4 e = viewProjection * vec4(at + vec3(1.0, 0.0, 0.0), 1.0);
	float key = length((e.xy / e.w - c.xy / c.w) * misc.yz) * 0.5; // a key's width here, in pixels
	vec2 across = vec2(1.0, 0.0), along = vec2(0.0, 1.0), size = vec2(large * key) * 3.0;
	if (kind < 0.5) {
		vec4 a = viewProjection * vec4(at - way.xyz, 1.0);
		vec2 d = (c.xy / c.w - a.xy / a.w) * misc.yz * 0.5;
		float l = length(d);
		if (l > 0.01) { along = d / l; across = vec2(along.y, -along.x); }
		size = max(size, vec2(1.6));
		colour.rgb *= min(1.0, sq(large * key * 3.0 / size.x)) + 0.15;
		size.y += l * 0.9;
	} else if (kind < 1.5) {
		size = vec2(large * key) * vec2(3.4, 1.7);
	} else if (kind > 3.5) {
		size = vec2(large * key);
		if (kind > 19.5) { // what lives in the places: upright, but for a fish, which goes its way
			if (kind < 20.5) { along = vec2(-sin(way.y), cos(way.y)); across = vec2(along.y, -along.x); }
			else if (kind < 21.5) { along = vec2(-sin(way.y), cos(way.y)); across = vec2(along.y, -along.x) * way.z; }
			else if (kind < 23.5) { along = vec2(sin(way.x * (kind < 22.5 ? 1.0 : 0.0)), 1.0); across = vec2(along.y, -along.x); }
		} else if (kind < 4.5) { // a drop, longer the faster
			vec4 a = viewProjection * vec4(at - way.xyz, 1.0);
			vec2 d = (c.xy / c.w - a.xy / a.w) * misc.yz * 0.5;
			float l = length(d);
			if (l > 0.01) { along = d / l; across = vec2(along.y, -along.x); }
			size.y += l * 0.6;
		} else if ((kind > 5.5 && kind < 7.5) || (kind > 12.5 && kind < 13.5)) { // a petal, a leaf, a splinter: turned, seen more or less from its edge
			along = vec2(cos(way.x), sin(way.x)); across = vec2(along.y, -along.x);
			size *= vec2(max(abs(way.y), 0.12) * (kind < 6.5 ? 0.72 : kind < 7.5 ? 0.45 : 0.38), 1.0);
			colour.rgb *= 0.55 + 0.45 * abs(way.y);
		} else if (kind > 7.5 && kind < 8.5) {
			size.y *= way.x;
		}
		else if (kind > 16.5 && kind < 17.5) size.y *= way.x; // a magic circle
		else if (kind > 17.5 && kind < 18.5) { along = vec2(cos(way.x), sin(way.x)); across = vec2(along.y, -along.x); }
		else if (kind > 13.5) { // a snowflake, a heart, a seed, a piece of paper: turning
			along = vec2(cos(way.x), sin(way.x)); across = vec2(along.y, -along.x);
			size.x *= max(abs(way.y), 0.25);
		} else if (kind > 11.5) { // lightning, standing on the keys
			vec4 a = viewProjection * vec4(at + vec3(0.0, way.y, 0.0), 1.0);
			vec2 d = (a.xy / a.w - c.xy / c.w) * misc.yz * 0.5;
			size.y = max(length(d) * 0.5, 1.0);
			along = d / (2.0 * size.y); across = vec2(along.y, -along.x);
			c.xy += d * 0.5 / (misc.yz * 0.5) * c.w;
		}
		size = max(size, vec2(1.3));
	} else if (kind > 2.5) {
		vec4 a = viewProjection * vec4(at + vec3(0.0, way.y, 0.0), 1.0);
		vec2 d = (a.xy / a.w - c.xy / c.w) * misc.yz * 0.5;
		size = vec2(large * key, length(d) * 0.5);
		along = d / (2.0 * size.y); across = vec2(along.y, -along.x);
		c.xy += d * 0.5 / (misc.yz * 0.5) * c.w;
	} else {
		size = max(size, vec2(1.3));
		colour.rgb = notesAt(notesPicture, place.xy, 5.0).rgb * 0.55 * (0.6 + 0.4 * sin(misc.x * 0.8 + tint.w)) + vec3(0.004);
	}
	vec2 pixels = across * q.x * size.x + along * q.y * size.y;
	gl_Position = c + vec4(pixels / (misc.yz * 0.5) * c.w, 0.0, 0.0);
	if (((kind > 7.5 && kind < 11.5) || (kind > 16.5 && kind < 18.5)) && !((kind < 8.5 || (kind > 16.5 && kind < 17.5)) && way.x < 0.3)) { // the large ones stand upright: facing the camera, their tops went into the panel
		vec4 u = viewProjection * vec4(at + vec3(0.0, q.y * size.y / max(key, 1e-3), 0.0), 1.0);
		gl_Position.z = u.z / u.w * gl_Position.w;
	}
	extra = way.xy;
	if (room) gl_Position.z = -0.97 * gl_Position.w;
	else colour.rgb *= appearing(place.y);
	if ((kind > 2.5 && kind < 3.5) || (kind > 11.5 && kind < 12.5)) gl_Position.z = -0.98 * gl_Position.w; // (flat, it would sink into the panel as it rises)
}
