$input a_position
$output v_wpos
#include "common.sh"

void main()
{
	v_wpos = a_position;
	gl_Position = mul(u_viewProj, vec4(a_position, 1.0));
}
