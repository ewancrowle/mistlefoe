$input v_color0, v_mat, v_fx, v_wpos, v_normal
#include "common.sh"
#include "lighting.sh"

void main()
{
	float threshold = bayer4(gl_FragCoord.xy);
	if (v_fx.y < threshold) discard;

	// Whatever stands between the camera and the player dissolves around them.
	if (v_fx.z > 0.5 && u_focus.w > 0.0)
	{
		vec3 d = v_wpos - (u_focus.xyz + vec3(0.0, 0.7, 0.0));
		float along = dot(d, u_viewDir.xyz);
		float side = length(d - u_viewDir.xyz * along);
		if (along < -0.9 && v_wpos.y > u_focus.y + 0.25 && smoothstep(u_focus.w * 0.62, u_focus.w, side) < threshold) discard;
	}

	vec3 n = normalize(v_normal);
	n *= dot(n, u_viewDir.xyz) > 0.05 ? -1.0 : 1.0; // cloth and leaves are two-sided
	vec3 albedo = v_color0.rgb;
	float foliage = v_mat.y;
	float frost = v_fx.x;
	albedo = mix(albedo, vec3(0.62, 0.84, 1.0), frost * 0.75);

	vec3 lit = lightSurface(albedo, n, v_wpos, foliage * 0.35);
	// Lamps and windows warm up as the light goes.
	float glow = v_mat.x * mix(0.35, 1.0, u_time.w);
	vec3 color = mix(lit, v_color0.rgb * 1.25, glow);
	color += v_fx.w * vec3(1.0, 0.95, 0.85);

	gl_FragData[0] = vec4(color, 1.0);
	gl_FragData[1] = vec4(mix(n, vec3(0.0, 1.0, 0.0), step(0.5, foliage)) * 0.5 + 0.5, glow);
}
