$input v_wpos
#include "common.sh"
#include "lighting.sh"

SAMPLER2D(s_mask, 1); // r stone path, g dirt path, b pond, a trampled/bare
uniform vec4 u_ground; // x half extent of the mask, y flash pulse radius
uniform vec4 u_pulse;  // xz centre, y radius, w strength
uniform vec4 u_pulseColor;

// Distance to the nearest cell border, plus the cell's id.
vec3 cells(vec2 p)
{
	vec2 ip = floor(p);
	vec2 f = fract(p);
	float d1 = 8.0;
	float d2 = 8.0;
	vec2 id = vec2(0.0, 0.0);
	for (int j = -1; j <= 1; j++)
	for (int i = -1; i <= 1; i++)
	{
		vec2 g = vec2(float(i), float(j));
		vec2 o = hash22(ip + g) * 0.72 + 0.14;
		vec2 r = g + o - f;
		float d = dot(r, r);
		if (d < d1) { d2 = d1; d1 = d; id = ip + g; }
		else if (d < d2) { d2 = d; }
	}
	return vec3(sqrt(d2) - sqrt(d1), id);
}

void main()
{
	vec2 p = v_wpos.xz;
	vec2 uv = p / (u_ground.x * 2.0) + 0.5;
	vec4 mask = texture2D(s_mask, uv);
	float wob = noise2(p * 1.7) * 0.5 + noise2(p * 4.1) * 0.3 + noise2(p * 9.0) * 0.2 - 0.5;

	// Snow: broad drifts of tone, with a few crisp darker licks.
	float drift = noise2(p * 0.22 + 7.0) * 0.6 + noise2(p * 0.7) * 0.4;
	vec3 col = mix(vec3(0.83, 0.86, 0.93), vec3(0.96, 0.95, 0.94), smoothstep(0.35, 0.65, drift));
	float lick = noise2(p * vec2(0.9, 2.4) + wob);
	col = mix(col, vec3(0.78, 0.82, 0.92), step(0.76, lick) * 0.6);
	vec3 n = normalize(vec3((noise2(p * 0.8) - noise2(p * 0.8 + vec2(0.4, 0.0))) * 0.7, 1.0, (noise2(p * 0.8 + 9.0) - noise2(p * 0.8 + vec2(9.0, 9.4))) * 0.7));

	// Winter grass showing through.
	float bare = mask.a + wob * 0.9;
	float grass = step(0.62, bare);
	vec3 turf = mix(vec3(0.52, 0.56, 0.30), vec3(0.66, 0.64, 0.36), noise2(p * 3.0));
	turf = mix(turf, vec3(0.40, 0.47, 0.27), step(0.6, noise2(p * vec2(9.0, 3.5))));
	col = mix(col, turf, grass);

	// Trodden earth.
	float dirt = step(0.5, mask.g + wob * 0.55);
	vec3 earth = mix(vec3(0.62, 0.47, 0.37), vec3(0.74, 0.58, 0.45), noise2(p * 1.3));
	earth = mix(earth, vec3(0.84, 0.80, 0.80), step(0.63, noise2(p * 1.9 + 3.0)));
	col = mix(col, earth, dirt);

	// Cobbles: each stone its own shade, pale mortar, snow caught in patches.
	float stone = step(0.5, mask.r + wob * 0.5);
	if (stone > 0.5)
	{
		vec3 c = cells(p * vec2(1.75, 1.95));
		float h = hash21(c.yz + 3.0);
		vec3 s = mix(vec3(0.60, 0.48, 0.44), vec3(0.80, 0.64, 0.53), h);
		s = mix(s, vec3(0.86, 0.60, 0.44), step(0.86, h));
		s = mix(s, vec3(0.56, 0.52, 0.58), step(h, 0.16));
		s *= 0.93 + 0.12 * noise2(p * 7.0);
		s = mix(vec3(0.90, 0.80, 0.72), s, step(0.085, c.x));
		float cover = noise2(p * 0.55 + 20.0) * 0.6 + noise2(p * 2.6) * 0.4 + (0.62 - mask.r) * 0.55;
		s = mix(s, vec3(0.93, 0.93, 0.96), step(0.62, cover));
		col = s;
		n = normalize(vec3((h - 0.5) * 0.16, 1.0, (fract(h * 7.0) - 0.5) * 0.16));
	}

	// Pond ice with skate marks.
	float ice = step(0.5, mask.b + wob * 0.12);
	float shore = step(0.40, mask.b + wob * 0.12) - ice;
	vec3 frozen = mix(vec3(0.50, 0.70, 0.84), vec3(0.66, 0.82, 0.90), noise2(p * 0.8));
	float s1 = abs(sin(length(p - vec2(26.0, 1.0)) * 5.0 + noise2(p) * 3.0));
	float s2 = abs(sin(length(p - vec2(31.0, 4.5)) * 4.1 + noise2(p * 1.2) * 2.0));
	frozen = mix(frozen, vec3(0.88, 0.95, 1.0), max(step(s1, 0.05), step(s2, 0.05)));
	frozen = mix(frozen, vec3(0.94, 0.95, 0.98), step(0.66, noise2(p * 0.9 + 40.0)));
	col = mix(col, frozen, ice);
	col = mix(col, vec3(0.98, 0.98, 1.0), shore);

	// Fallen needles, berries and paper stars.
	vec2 cp = p * 2.6;
	vec2 cell = floor(cp);
	float pick = hash21(cell + 11.0);
	vec2 at = hash22(cell) * 0.6 + 0.2;
	if (pick > 0.86 && ice < 0.5 && length((fract(cp) - at) * vec2(1.0, 1.5)) < 0.12)
		col = pick > 0.965 ? vec3(0.80, 0.22, 0.20) : (pick > 0.93 ? vec3(0.38, 0.50, 0.32) : vec3(0.78, 0.60, 0.42));

	vec3 lit = lightSurface(col, n, v_wpos, 0.0);

	// Snow glints in the sun.
	float glint = step(0.993, hash21(floor(p * 14.0))) * step(0.72, noise2(p * 2.0 + u_time.x * 0.35));
	lit += glint * (1.0 - stone) * (1.0 - dirt) * u_sunColor.rgb * 0.35;

	// Ability rings travel over the ground.
	float ring = abs(length(p - u_pulse.xz) - u_pulse.y);
	lit = mix(lit, u_pulseColor.rgb, step(ring, 0.16) * u_pulse.w);
	lit += u_pulseColor.rgb * (1.0 - smoothstep(0.0, 1.6, ring)) * 0.25 * u_pulse.w * step(length(p - u_pulse.xz), u_pulse.y);

	gl_FragData[0] = vec4(lit, 1.0);
	gl_FragData[1] = vec4(0.5, 1.0, 0.5, step(ring, 0.16) * u_pulse.w * 0.6);
}
