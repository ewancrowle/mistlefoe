$input a_position, a_normal, a_color0, a_color1, i_data0, i_data1, i_data2, i_data3
$output v_color0, v_mat, v_fx, v_wpos, v_normal
#include "common.sh"
#include "instance.sh"

void main()
{
	vec3 n = a_normal.xyz * 2.0 - 1.0;
	vec3 wpos = instancePosition(a_position, a_color1.y, i_data0, i_data1);
	gl_Position = mul(u_viewProj, vec4(wpos, 1.0));
	v_color0 = vec4(mix(a_color0.rgb, i_data2.rgb, a_color1.z), 1.0);
	// x glow, y foliage (no inner outlines), z tint mask, w sway
	v_mat = vec4(max(a_color1.x, i_data3.w), a_color1.w, a_color1.z, a_color1.y);
	v_fx = vec4(i_data3.x, i_data3.y, i_data3.z, i_data2.w);
	v_wpos = wpos;
	v_normal = instanceRotate(n, i_data1);
}
