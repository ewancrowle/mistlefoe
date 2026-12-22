$input a_position, a_color1, i_data0, i_data1
#include "common.sh"
#include "instance.sh"

void main()
{
	gl_Position = mul(u_viewProj, vec4(instancePosition(a_position, a_color1.y, i_data0, i_data1), 1.0));
}
