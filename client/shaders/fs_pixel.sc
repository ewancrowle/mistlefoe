$input v_texcoord0
// Outline pass after three.js RenderPixelatedPass: the scene is rendered small,
// then depth steps darken the outer edge and normal steps brighten the inner one.
#include "common.sh"

SAMPLER2D(s_color, 0);
SAMPLER2D(s_normal, 1);
SAMPLER2D(s_depth, 2);
uniform vec4 u_res;    // width, height, 1/width, 1/height
uniform vec4 u_edge;   // normal strength, depth strength, depth range in metres, light shafts
uniform vec4 u_grade;  // rgb tint, a saturation
uniform vec4 u_origin; // xy world-anchored pixel offset

float depthAt(vec2 uv, vec2 o) { return texture2D(s_depth, uv + o * u_res.zw).r * u_edge.z; }
vec3 normalAt(vec2 uv, vec2 o) { return texture2D(s_normal, uv + o * u_res.zw).rgb * 2.0 - 1.0; }

float normalEdge(vec2 uv, vec2 o, float depth, vec3 normal)
{
	float dd = depthAt(uv, o) - depth;
	vec3 nn = normalAt(uv, o);
	// Of the two pixels on an edge, only the one facing the bias lights up.
	float side = clamp(smoothstep(-0.01, 0.01, dot(normal - nn, vec3(1.0, 1.0, 1.0))), 0.0, 1.0);
	float shallow = clamp(sign(dd * 0.25 + 0.03), 0.0, 1.0);
	return (1.0 - dot(normal, nn)) * shallow * side;
}

void main()
{
	vec2 uv = v_texcoord0;
	vec3 color = texture2D(s_color, uv).rgb;
	vec4 ng = texture2D(s_normal, uv);
	vec3 normal = ng.rgb * 2.0 - 1.0;
	float depth = depthAt(uv, vec2(0.0, 0.0));

	float dd = clamp(depthAt(uv, vec2(1.0, 0.0)) - depth, 0.0, 1.0)
		+ clamp(depthAt(uv, vec2(-1.0, 0.0)) - depth, 0.0, 1.0)
		+ clamp(depthAt(uv, vec2(0.0, 1.0)) - depth, 0.0, 1.0)
		+ clamp(depthAt(uv, vec2(0.0, -1.0)) - depth, 0.0, 1.0);
	float dei = floor(smoothstep(0.30, 0.55, dd) * 2.0) / 2.0;

	float nei = normalEdge(uv, vec2(0.0, -1.0), depth, normal)
		+ normalEdge(uv, vec2(0.0, 1.0), depth, normal)
		+ normalEdge(uv, vec2(-1.0, 0.0), depth, normal)
		+ normalEdge(uv, vec2(1.0, 0.0), depth, normal);
	nei = step(0.1, nei);

	float lit = 1.0 - ng.a;
	float strength = dei > 0.0 ? 1.0 - u_edge.y * dei * lit : 1.0 + u_edge.x * nei * lit;
	color *= strength;

	// Soft diagonal shafts, anchored to the world so they do not follow the camera.
	vec2 px = uv * u_res.xy + u_origin.xy;
	float beam = noise2(vec2((px.x + px.y * 0.62) * 0.018, u_time.x * 0.05)) * 0.7 + noise2(vec2((px.x + px.y * 0.62) * 0.05, 9.0 + u_time.x * 0.08)) * 0.3;
	color += u_sunColor.rgb * smoothstep(0.52, 0.85, beam) * u_edge.w * (0.35 + 0.65 * uv.y);

	float grey = dot(color, vec3(0.299, 0.587, 0.114));
	color = mix(vec3(grey, grey, grey), color, u_grade.a) * u_grade.rgb;
	// Filmic shoulder keeps snow from clipping to flat white.
	color = color / (1.0 + max(color - 0.72, vec3(0.0, 0.0, 0.0)) * 0.85);
	gl_FragColor = vec4(color, ng.a);
}
