$input v_texcoord0
#include "common.sh"

SAMPLER2D(s_color, 0);
SAMPLER2D(s_bloom, 1);
uniform vec4 u_present; // xy sub-pixel scroll, z bloom, w vignette
uniform vec4 u_scale;   // xy visible part of the low-res image
uniform vec4 u_screen;  // rgb wash, a amount

void main()
{
	vec2 uv = v_texcoord0 * u_scale.xy + u_present.xy;
	vec3 color = texture2D(s_color, uv).rgb;
	color += texture2D(s_bloom, uv).rgb * u_present.z;
	vec2 c = v_texcoord0 - 0.5;
	color *= 1.0 - dot(c, c) * u_present.w;
	color = mix(color, u_screen.rgb, u_screen.a);
	gl_FragColor = vec4(color, 1.0);
}
