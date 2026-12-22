// SPDX-License-Identifier: AGPL-3.0-or-later
// Lights: they hide nothing. Over a camera (a transparent picture) their own brightness is what covers it, in final.frag:
// a mote that nothing lights is not seen, instead of a black dot.
in vec2 q;
flat in vec4 colour;
flat in float kind;
flat in vec2 extra;
uniform sampler3D cloud;
out vec4 light;
void main()
{
	float r2 = dot(q, q), k;
	if (kind > 0.5 && kind < 1.5) { // a flare: a hot point, a halo, a streak along the keys, thin rays
		float a = atan(q.y * 2.0, q.x);
		float rays = pow(0.5 + 0.5 * sin(a * 7.0 + colour.w * 6.28 + misc.x * 0.7) * sin(a * 11.0 - colour.w * 9.0 - misc.x * 0.4), 3.0);
		vec2 p = q * vec2(1.0, 1.6);
		float d2 = dot(p, p);
		k = 1.6 * exp(-d2 * 60.0) + 0.42 * exp(-d2 * 9.0) + 0.55 * exp(-abs(q.x) * 4.0 - q.y * q.y * 900.0) + 0.30 * rays * exp(-sqrt(d2) * 5.0);
		k *= max(1.0 - r2, 0.0);
		light = vec4((colour.rgb + dot(colour.rgb, vec3(0.33)) * exp(-d2 * 40.0)) * k, 0.0);
		return;
	}
	if (kind > 3.5) {
		float r = sqrt(r2);
		vec3 c = colour.rgb;
		float seed = colour.w, a = 0.0;
		if (kind > 11.5 && kind < 12.5) { // lightning: a broken line from the sky to the key, thinner ones leaving it
			float up = q.y * 0.5 + 0.5, spread_ = smoothstep(0.0, 0.12, up), x = q.x * 1.6;
			float jag = (textureLod(cloud, vec3(up * 0.55, seed, 0.3), 0.0).r - 0.5) * 1.5 + (textureLod(cloud, vec3(up * 1.9, seed, 0.6), 0.0).a - 0.5) * 0.7 + (abs(fract(up * 13.0 + seed * 9.0) - 0.5) - 0.25) * 0.17;
			float main_ = abs(x - jag * spread_), l = 0.010 / (main_ + 0.006) + 0.022 * exp(-main_ * 7.0) / (main_ + 0.05);
			for (int i = 0; i < 3; i++) {
				float from = 0.25 + 0.22 * float(i), side = fract(seed * 7.0 + float(i) * 0.37) > 0.5 ? 1.0 : -1.0, down = from - up;
				if (down < 0.0 || down > 0.24) continue;
				float at = (textureLod(cloud, vec3(from * 0.55, seed, 0.3), 0.0).r - 0.5) * 1.5 + side * down * 2.4 + (textureLod(cloud, vec3(up * 2.3, seed + 0.31 * float(i), 0.9), 0.0).a - 0.5) * 0.8 * smoothstep(0.0, 0.05, down);
				l += 0.005 / (abs(x - at) + 0.006) * (1.0 - down / 0.24);
			}
			light = vec4((c + dot(c, vec3(0.33)) * min(l * 0.25, 2.0)) * l * smoothstep(1.0, 0.75, abs(q.x)) * smoothstep(1.0, 0.92, up), 0.0);
			return;
		}
		if (r > 1.0) discard;
		if (kind < 4.5) { // a drop of water: dark in its middle, its rim bright, the lamp in it
			c = c * (0.18 + 1.1 * smoothstep(0.45, 0.95, r)) + (c + 0.35 * dot(c, vec3(0.33))) * 2.2 * exp(-dot(q - vec2(-0.25, 0.35), q - vec2(-0.25, 0.35)) * 16.0);
			c *= smoothstep(1.0, 0.85, r);
			a = 0.35 * smoothstep(1.0, 0.85, r) * min(dot(c, vec3(1.0)) + 0.2, 1.0);
		} else if (kind < 5.5) { // a bubble
			c *= 0.9 * smoothstep(0.16, 0.0, abs(r - 0.84)) * (0.55 + 0.45 * q.y) + 0.07 + 2.4 * exp(-dot(q - vec2(-0.35, 0.42), q - vec2(-0.35, 0.42)) * 40.0) + 0.7 * exp(-dot(q - vec2(0.38, -0.42), q - vec2(0.38, -0.42)) * 30.0);
			c *= smoothstep(1.0, 0.94, r);
		} else if (kind < 7.5) { // a petal (wide, a notch at its tip), a leaf (pointed, its vein)
			float t = q.y * 0.5 + 0.5;
			float w = kind < 6.5 ? sqrt(max(t, 0.0)) * sqrt(max(1.0 - pow(t, 5.0), 0.0)) - 0.22 * exp(-q.x * q.x * 30.0) * smoothstep(0.8, 1.0, t) : pow(max(sin(3.14159 * pow(t, 0.8)), 0.0), 0.9);
			float edge = abs(q.x) - w * 0.92;
			float cover = smoothstep(0.06, -0.06, edge);
			float vein = kind < 6.5 ? 0.12 * sin(q.x * 14.0) * (1.0 - t) : 0.55 * exp(-abs(q.x) * 22.0) + 0.18 * smoothstep(0.12, 0.0, abs(fract(t * 5.0 - abs(q.x) * 0.9) - 0.5));
			c = c * (0.55 + 0.55 * t + vein) * cover;
			a = cover * clamp(dot(colour.rgb, vec3(3.0)), 0.0, 1.0);
		} else if (kind < 8.5) { // a ring
			float w = extra.y + 0.02;
			c *= exp(-sq((r - 0.90) / w)) + 0.25 * exp(-sq((r - 0.70) / (w * 1.6))) + 0.05 * (1.0 - r);
			c *= smoothstep(1.0, 0.96, r) * (0.75 + 0.25 * sin(atan(q.y, q.x) * 9.0 + seed + misc.x * 3.0));
		} else if (kind < 9.5) { // smoke
			float curl = textureLod(cloud, vec3(q * 0.16 + seed, misc.x * 0.05 + seed), 0.0).g; // torn by the air
			c *= smoothstep(0.42, 0.80, curl + 0.28 - 0.35 * r) * (1.0 - r2) * 1.4;
		} else if (kind < 10.5) { // a star
			vec2 s = abs(q);
			c *= (0.030 / (s.x * 9.0 * (1.0 + 14.0 * s.y) + 0.028) * exp(-s.y * 3.4) + 0.030 / (s.y * 9.0 * (1.0 + 14.0 * s.x) + 0.028) * exp(-s.x * 3.4)) * 0.6 + 2.5 * exp(-r2 * 90.0);
			c *= sq(1.0 - r2);
		} else if (kind > 18.5) { // a piece of coloured paper
			float cover = smoothstep(1.0, 0.92, abs(q.x) * 1.45) * smoothstep(1.0, 0.92, abs(q.y) * 1.25);
			c *= cover * (0.7 + 0.3 * step(0.0, q.x + q.y));
			a = cover * clamp(dot(colour.rgb, vec3(3.0)), 0.0, 1.0);
		} else if (kind > 17.5) { // a blow: a star of uneven points, white, then its colour
			float turn_ = atan(q.y, q.x) / 6.28318 * 11.0, id = floor(turn_), long_ = 0.45 + 0.55 * hash(vec2(id, seed));
			float edge = 0.20 + (long_ - 0.20) * pow(1.0 - abs(fract(turn_) - 0.5) * 2.0, 1.6), cover = 1.0 - smoothstep(edge - 0.02, edge + 0.02, r);
			c = mix(c * 1.1, vec3(dot(c, vec3(0.5))) + c, 1.0 - smoothstep(edge * 0.55, edge * 0.62, r)) * cover + c * 0.10 * exp(-r * 4.0) * (1.0 - r);
			a = cover * clamp(dot(colour.rgb, vec3(1.0)), 0.0, 1.0);
		} else if (kind > 16.5) { // a magic circle: rings, a star of six, signs
			float w = 0.012 + fwidth(r), turn_ = extra.y, on = smoothstep(w, 0.0, abs(r - 0.92)) + smoothstep(w, 0.0, abs(r - 0.80)) + 0.7 * smoothstep(w, 0.0, abs(r - 0.36));
			for (int i = 0; i < 2; i++) {
				float t = turn_ + 3.14159 * float(i);
				vec2 s = mat2(cos(t), -sin(t), sin(t), cos(t)) * q;
				on += smoothstep(w, 0.0, abs(max(-s.y, max(0.866 * s.x + 0.5 * s.y, -0.866 * s.x + 0.5 * s.y)) - 0.40)) * step(r, 0.81);
			}
			float sign_ = (atan(q.y, q.x) - turn_) / 6.28318 * 24.0;
			on += smoothstep(0.05, 0.03, abs(r - 0.86)) * step(0.3, abs(fract(sign_) - 0.5) * 2.0) * step(0.4, hash(vec2(floor(sign_ * 3.0), 5.0))) * 0.8;
			c = c * (on + 0.10 * (1.0 - r));
		} else if (kind > 14.5 && kind < 15.5) { // a heart
			vec2 p = vec2(abs(q.x), q.y + 0.72) * 0.72;
			float d = p.y + p.x > 1.0 ? length(p - vec2(0.25, 0.75)) - 0.3536 : sqrt(min(dot(p - vec2(0.0, 1.0), p - vec2(0.0, 1.0)), dot(p - 0.5 * max(p.x + p.y, 0.0), p - 0.5 * max(p.x + p.y, 0.0)))) * sign(p.x - p.y);
			float cover = 1.0 - smoothstep(-0.02, 0.03, d);
			c = c * cover * (0.70 + 0.5 * step(0.05, q.y - q.x * 0.5)) + vec3(dot(c, vec3(0.4))) * exp(-dot(q - vec2(-0.35, 0.30), q - vec2(-0.35, 0.30)) * 40.0) + c * 0.12 * exp(-max(d, 0.0) * 8.0) * (1.0 - r);
			a = cover * clamp(dot(colour.rgb, vec3(2.0)), 0.0, 1.0);
		} else if (kind > 15.5) { // a seed on its parachute
			float turn_ = atan(q.x, q.y + 0.1), hair = smoothstep(0.25, 0.0, abs(fract(turn_ * 3.2) - 0.5)) * step(abs(turn_), 1.25), l = length(q + vec2(0.0, 0.1));
			float on = hair * smoothstep(0.95, 0.75, l) * step(-0.1, q.y) * 0.75 + exp(-sq((l - 0.88) / 0.10)) * step(abs(turn_), 1.25) * 0.6;
			on += smoothstep(0.05, 0.02, abs(q.x)) * step(-0.85, q.y) * step(q.y, -0.05) * 0.8 + smoothstep(0.20, 0.10, length((q + vec2(0.0, 0.85)) * vec2(1.6, 0.8)));
			c *= on;
			a = 0.6 * clamp(on, 0.0, 1.0) * clamp(dot(colour.rgb, vec3(2.0)), 0.0, 1.0);
		} else if (kind > 13.5) { // a snowflake: six arms and their barbs; a far one is a soft dot
			float turn_ = atan(q.y, q.x), sixth = abs(mod(turn_ + 0.5236, 1.0472) - 0.5236);
			vec2 s = r * vec2(cos(sixth), sin(sixth));
			float w = 0.035 + fwidth(r) * 0.8, arm = smoothstep(w, 0.0, s.y) * step(s.x, 0.92);
			for (int i = 0; i < 3; i++) {
				float from = 0.32 + 0.22 * float(i), long_ = 0.26 - 0.055 * float(i) + 0.05 * sin(seed * 9.0);
				vec2 b = s - vec2(from, 0.0);
				float down = dot(b, vec2(0.5, 0.866));
				arm = max(arm, smoothstep(w, 0.0, abs(dot(b, vec2(-0.866, 0.5)))) * step(0.0, down) * step(down, long_));
			}
			float soft = exp(-r2 * 7.0) * (1.0 - r2);
			c *= mix(arm * 1.4 + 0.18 * soft, soft * 1.1, smoothstep(0.05, 0.16, fwidth(r)));
		} else if (kind > 12.5) { // a splinter of ice: a long triangle, one face in the light
			float t = q.y * 0.5 + 0.5, w = min(t * 3.5, (1.0 - t) * 1.25), edge = abs(q.x) - w;
			float cover = smoothstep(0.05, -0.05, edge);
			c = c * (q.x > 0.15 * (0.5 - t) ? 1.25 : 0.35) * cover + c * 1.6 * smoothstep(0.10, 0.0, abs(edge)) * cover;
			a = 0.5 * cover * clamp(dot(colour.rgb, vec3(2.0)), 0.0, 1.0);
		} else { // a glow
			c *= 3.0 * exp(-r2 * 40.0) + 0.5 * exp(-r2 * 6.0) * (1.0 - r2);
		}
		light = vec4(c, a);
		return;
	}
	if (kind > 2.5) { // a shaft: soft at its sides, fading as it rises, a little uneven
		float up = q.y * 0.5 + 0.5, wide = 0.35 + 0.65 * up;
		float s = q.x / wide;
		float veil = 0.80 + 0.20 * sin(q.x * 9.0 + colour.w * 20.0 + misc.x * 0.6) * sin(up * 5.0 - misc.x * 0.9 + colour.w * 9.0);
		k = exp(-s * s * 5.0) * (1.0 - smoothstep(0.75, 1.0, abs(q.x))) * exp(-up * 3.2) * (1.0 - up) * smoothstep(0.0, 0.03, up) * veil;
		light = vec4(colour.rgb * k, 0.0);
		return;
	}
	k = (exp(-r2 * 9.0) + 0.12 * exp(-r2 * 2.5)) * max(1.0 - r2, 0.0);
	light = vec4(colour.rgb * k, 0.0);
}
