// i_data0: position, scale      i_data1: sin yaw, cos yaw, y stretch, lean
// i_data2: tint rgb, flash      i_data3: frost, opacity, see-through, glow
vec3 instanceRotate(vec3 p, vec4 d1)
{
	return vec3(p.x * d1.y + p.z * d1.x, p.y, -p.x * d1.x + p.z * d1.y);
}

vec3 instancePosition(vec3 p, float sway, vec4 d0, vec4 d1)
{
	p *= d0.w;
	p.y *= d1.z;
	p.z += p.y * d1.w;
	vec3 w = instanceRotate(p, d1) + d0.xyz;
	float t = u_time.x * 1.6 + w.x * 0.35 + w.z * 0.5;
	float gust = sin(t) * 0.6 + sin(t * 2.3 + w.x) * 0.4;
	w.x += gust * sway * u_time.y * 0.22;
	w.z += gust * sway * u_time.y * 0.12;
	return w;
}
