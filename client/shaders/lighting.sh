// Shared by the scene and ground shaders.
SAMPLER2DSHADOW(s_shadow, 0);

float sunVisibility(vec3 wpos, vec3 n)
{
	vec4 sc = mul(u_shadowMtx, vec4(wpos + n * 0.05, 1.0));
	vec3 c = sc.xyz / sc.w;
	if (c.x < 0.002 || c.y < 0.002 || c.x > 0.998 || c.y > 0.998 || c.z > 1.0) return 1.0;
	return shadow2D(s_shadow, vec3(c.xy, c.z - 0.0006));
}

// Slow cloud shadows with a crisp edge, like the canopy shade in the references.
float cloudShade(vec3 wpos)
{
	vec2 p = wpos.xz * 0.045 + u_time.x * vec2(0.012, 0.007);
	float n = noise2(p) * 0.65 + noise2(p * 2.7) * 0.35;
	return 1.0 - 0.55 * smoothstep(0.60, 0.63, n);
}

vec3 lightSurface(vec3 albedo, vec3 n, vec3 wpos, float wrap)
{
	float ndl = dot(n, u_sunDir.xyz);
	ndl = clamp((ndl + wrap) / (1.0 + wrap), 0.0, 1.0);
	float sun = ndl * sunVisibility(wpos, n) * cloudShade(wpos);
	vec3 light = mix(u_groundColor.rgb, u_skyColor.rgb, n.y * 0.5 + 0.5);
	light += u_sunColor.rgb * u_sunDir.w * sun;
	int count = int(u_lightCount.x);
	for (int i = 0; i < 16; i++)
	{
		if (i >= count) break;
		vec3 d = u_lightPos[i].xyz - wpos;
		float r = u_lightPos[i].w;
		float at = clamp(1.0 - dot(d, d) / (r * r), 0.0, 1.0);
		float nl = clamp(dot(n, normalize(d)) * 0.75 + 0.25, 0.0, 1.0);
		light += u_lightColor[i].rgb * at * at * nl;
	}
	return albedo * light;
}
