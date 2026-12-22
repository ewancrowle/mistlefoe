$input v_texcoord0
#include "common.sh"

SAMPLER2D(s_color, 0);
uniform vec4 u_blur; // xy step, z 1 = first pass, which also keeps only what glows

void main()
{
	vec4 sum = vec4(0.0, 0.0, 0.0, 0.0);
	for (int i = -4; i <= 4; i++)
	{
		float w = exp(-float(i * i) / 7.0);
		vec4 c = texture2D(s_color, v_texcoord0 + u_blur.xy * float(i));
		if (u_blur.z > 0.5) c.rgb *= c.a;
		sum += vec4(c.rgb, 1.0) * w;
	}
	gl_FragColor = vec4(sum.rgb / sum.w, 1.0);
}
