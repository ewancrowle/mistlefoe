#include <bgfx_shader.sh>

uniform vec4 u_time;       // x seconds, y wind, z snow amount, w lamps 0..1
uniform vec4 u_sunDir;     // xyz towards the light, w strength
uniform vec4 u_sunColor;
uniform vec4 u_skyColor;
uniform vec4 u_groundColor;
uniform vec4 u_focus;      // xyz player, w see-through radius
uniform vec4 u_viewDir;    // camera forward
uniform mat4 u_shadowMtx;
uniform vec4 u_lightPos[16];   // xyz, w radius
uniform vec4 u_lightColor[16];
uniform vec4 u_lightCount;

float hash21(vec2 p)
{
	vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	return fract((p3.x + p3.y) * p3.z);
}

vec2 hash22(vec2 p)
{
	vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
	p3 += dot(p3, p3.yzx + 33.33);
	return fract((p3.xx + p3.yz) * p3.zy);
}

float noise2(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash21(i), hash21(i + vec2(1.0, 0.0)), f.x),
		mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), f.x), f.y);
}

float bayer4(vec2 p)
{
	vec2 a = mod(floor(p), 2.0);
	vec2 b = mod(floor(p * 0.5), 2.0);
	float fine = a.x * 2.0 + a.y * 3.0 - a.x * a.y * 4.0;
	float coarse = b.x * 2.0 + b.y * 3.0 - b.x * b.y * 4.0;
	return (fine * 4.0 + coarse + 0.5) / 16.0;
}
