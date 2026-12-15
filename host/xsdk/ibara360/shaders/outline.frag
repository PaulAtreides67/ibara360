#version 450
// Test 179: SCREEN COLOR OUTLINE on its own shader (the FILTER is ignored here, as before: the outline replaces the
// colour). The centre texel p, then a per-screen-pixel Sobel, white edges on black (test 130). Same push block as
// game.frag; t.xy = one texel (unused), s.xy = one screen pixel in uv.
// No ifs (xsdk runs every arm) and no functions (xsdk refuses them: macros instead).
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_texture;
layout(push_constant) uniform Look {
	vec4 r;
	vec4 g;
	vec4 b;
	vec4 t;
	vec4 s; // s.xy = one screen pixel in uv
	vec4 a; // test 181: the block's 6th vec4 (a.x = GAMMA); outline.frag's maths does not use the matrix, so unused
} look;

void main()
{
	const vec3 Y = vec3(0.299, 0.587, 0.114);
	vec4 p = texture(u_texture, v_uv);
	float dx = look.s.x, dy = look.s.y; // not const (a push constant is not a constant expression)
	float tl = dot(texture(u_texture, v_uv + vec2(-dx, -dy)).rgb, Y);
	float t = dot(texture(u_texture, v_uv + vec2(0.0, -dy)).rgb, Y);
	float tr = dot(texture(u_texture, v_uv + vec2(dx, -dy)).rgb, Y);
	float l = dot(texture(u_texture, v_uv + vec2(-dx, 0.0)).rgb, Y);
	float r = dot(texture(u_texture, v_uv + vec2(dx, 0.0)).rgb, Y);
	float bl = dot(texture(u_texture, v_uv + vec2(-dx, dy)).rgb, Y);
	float b = dot(texture(u_texture, v_uv + vec2(0.0, dy)).rgb, Y);
	float br = dot(texture(u_texture, v_uv + vec2(dx, dy)).rgb, Y);
	float sx = (tr + 2.0 * r + br) - (tl + 2.0 * l + bl);
	float sy = (bl + 2.0 * b + br) - (tl + 2.0 * t + tr);
	float mag = sqrt(sx * sx + sy * sy) / 4.0;
	vec3 m = vec3(smoothstep(0.10, 0.45, mag));
	o_color = vec4(mix(p.rgb, m, p.a), 1.0);
}
