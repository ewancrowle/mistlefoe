$input a_position
$output v_texcoord0
#include "common.sh"

void main()
{
	gl_Position = vec4(a_position.xy, 0.0, 1.0);
	v_texcoord0 = a_position.xy * 0.5 + 0.5;
#if !BGFX_SHADER_LANGUAGE_GLSL
	v_texcoord0.y = 1.0 - v_texcoord0.y;
#endif
}
