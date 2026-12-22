$input v_texcoord0, v_color0
#include "common.sh"

SAMPLER2D(s_color, 0);

void main()
{
	gl_FragColor = vec4(v_color0.rgb, v_color0.a * texture2D(s_color, v_texcoord0).r);
}
