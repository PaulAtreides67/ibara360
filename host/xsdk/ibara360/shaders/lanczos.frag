#version 450
// Test 124b: the game picture, FILTER LANCZOS, then SCREEN COLOR as game.frag.
// Test 178 (user: "is there an actual difference between bicubic and lanczos?"): this was Lanczos-2 (4x4 taps),
// within 1.4% of bicubic. Now Lanczos-3: 6x6 point-sampled taps at texel offsets k = -2..3 from i = floor(q).
// L(x) = sin(pi x) sin(pi x / 3) / (pi x)^2 for x = k - f (the constant 1 / pi^2 cancels in the normalising).
// sin(pi (k - f)) = (-1)^(k+1) sin(pi f), so one sin per axis (SG = the sign, SP = sin(pi f)); sin(pi x / 3) is
// taken directly (its argument stays in -pi..pi for k = -2..3: xsdk's sin is only good there). The weights are
// divided by their sum. f kept off 0 and 1 (x = 0 there).
// Test 125: a menu pixel (alpha 0, marked by sm_draw) is the plain centre sample, no colour, filter or outline.
// Test 130: OUTLINE = a per-screen-pixel Sobel, white edges on black.
// No ifs (xsdk runs every arm) and no functions (xsdk refuses them: macros instead).
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_texture;
layout(push_constant) uniform Look {
	vec4 r;
	vec4 g;
	vec4 b;
	vec4 t;
	vec4 s; // test 130: s.xy = one screen pixel in uv (OUTLINE)
} look;

#define TAP(PX, PY) texture(u_texture, vec2(PX, PY)).rgb
/* test 178: six taps per row, k = -2..3 (u0 = k -2..1, u1 = k 2..3; wx0 / wx1 the weights of those) */
#define ROW(PY) (TAP(u0.x, PY) * wx0.x + TAP(u0.y, PY) * wx0.y + TAP(u0.z, PY) * wx0.z + TAP(u0.w, PY) * wx0.w + TAP(u1.x, PY) * wx1.x + TAP(u1.y, PY) * wx1.y)
/* test 178: Lanczos-3 weight of tap K (SG = (-1)^(K+1), SP = sin(pi f)) at distance x = K - F; PI is set in main */
#define LW(K, SG, F, SP) ((SG) * (SP) * sin(PI * ((K) - (F)) / 3.0) / (((K) - (F)) * ((K) - (F))))

void main()
{
	const vec3 Y = vec3(0.299, 0.587, 0.114);
	const float PI = 3.14159265;
	vec4 p = texture(u_texture, v_uv);
	vec2 q = v_uv / look.t.xy - 0.5;
	vec2 i = floor(q);
	vec2 f = clamp(q - i, 0.001, 0.999);
	vec2 sp = sin(PI * f); /* test 178: sin(pi f) per axis */
	vec4 wx0 = vec4(LW(-2.0, -1.0, f.x, sp.x), LW(-1.0, 1.0, f.x, sp.x), LW(0.0, -1.0, f.x, sp.x), LW(1.0, 1.0, f.x, sp.x));
	vec2 wx1 = vec2(LW(2.0, -1.0, f.x, sp.x), LW(3.0, 1.0, f.x, sp.x));
	vec4 wy0 = vec4(LW(-2.0, -1.0, f.y, sp.y), LW(-1.0, 1.0, f.y, sp.y), LW(0.0, -1.0, f.y, sp.y), LW(1.0, 1.0, f.y, sp.y));
	vec2 wy1 = vec2(LW(2.0, -1.0, f.y, sp.y), LW(3.0, 1.0, f.y, sp.y));
	float nx = dot(wx0, vec4(1.0)) + dot(wx1, vec2(1.0)); /* test 178: weights divided by their sum */
	float ny = dot(wy0, vec4(1.0)) + dot(wy1, vec2(1.0));
	wx0 = wx0 / nx;
	wx1 = wx1 / nx;
	wy0 = wy0 / ny;
	wy1 = wy1 / ny;
	vec4 u0 = vec4(i.x - 1.5, i.x - 0.5, i.x + 0.5, i.x + 1.5) * look.t.x; /* texel centres (i + k + 0.5) */
	vec2 u1 = vec2(i.x + 2.5, i.x + 3.5) * look.t.x;
	vec4 v0 = vec4(i.y - 1.5, i.y - 0.5, i.y + 0.5, i.y + 1.5) * look.t.y;
	vec2 v1 = vec2(i.y + 2.5, i.y + 3.5) * look.t.y;
	vec3 sum = ROW(v0.x) * wy0.x + ROW(v0.y) * wy0.y + ROW(v0.z) * wy0.z + ROW(v0.w) * wy0.w + ROW(v1.x) * wy1.x + ROW(v1.y) * wy1.y;
	vec3 c = clamp(sum, 0.0, 1.0);
	/* test 130: OUTLINE = a per-screen-pixel Sobel, white edges on black; s = one screen pixel in uv */
	float dx = look.s.x, dy = look.s.y; // test 130 review: not const (a push constant is not a constant expression)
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
	vec4 x = vec4(c, 1.0);
	vec3 m = vec3(dot(look.r, x), dot(look.g, x), dot(look.b, x));
	m = mix(m, vec3(smoothstep(0.10, 0.45, mag)), look.t.z);
	o_color = vec4(mix(p.rgb, clamp(m, 0.0, 1.0), p.a), 1.0);
}
