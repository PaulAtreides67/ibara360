#version 450
// Test 179: FILTER LANCZOS-3 (6 taps, k = -2..3) along ONE axis, as the two passes of the game picture (main.c):
// pass 1 along u (the game texture) into the eDRAM target, resolved to itex; pass 2 along v (itex's 240 rows) onto
// the screen. s.xy = the filter axis: (1, 0) pass 1, (0, 1) pass 2. t.xy = one input texel in uv, t.z = the scale
// of v_uv.x into the input's u (1.0 pass 1, Nu / 1280 pass 2). s.z = 1 on pass 1: the alpha passes through (the
// menu mark); 0 on pass 2: alpha 1.0. The centre texel is the point's own (test 125: menu pixels stay plain).
// L(x) = sin(pi x) sin(pi x / 3) / (pi x)^2 for x = k - f (the constant 1 / pi^2 cancels in the normalising).
// sin(pi (k - f)) = (-1)^(k+1) sin(pi f) = SG sp, sp = sin(pi f) = sa (3 - 4 sa^2) with sa = sin(pi f / 3), and
// sin(pi (k - f) / 3) = S_k ca - C_k sa with (S_k, C_k) = (sin, cos)(pi k / 3), ca = cos(pi f / 3). The weights are
// divided by their sum; f kept off 0 and 1 (x = 0 there). No ifs (xsdk runs every arm) and no functions (xsdk
// refuses them: macros instead).
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_texture;
layout(push_constant) uniform Look {
	vec4 r;
	vec4 g;
	vec4 b;
	vec4 t;
	vec4 s;
	vec4 a; // test 181: a.x = the GAMMA exponent (100 / gamma percent; 1.0 = none), applied after the matrix
} look;

/* the tap at offset K (-2..3) from the texel left of (above) the point, along the axis */
#define TAP(K) texture(u_texture, across + look.s.xy * ((i + (K) + 0.5) * ts)).rgb
/* Lanczos-3 weight of the tap at K: SG = (-1)^(K+1), (S, C) = (sin, cos)(pi K / 3), at distance K - f */
#define LW(SG, S, C, K) ((SG) * sp * ((S) * ca - (C) * sa) / (((K) - ff) * ((K) - ff)))

void main()
{
	const float PI = 3.14159265;
	/* test 180: the offsets t.w (along u) and s.w (along v) move the sample onto the centre of the input's column / row
	 * (D3D samples the pixel's whole coordinate, so the uv of a texel boundary picked the column to its left / right) */
	vec2 uv = vec2(v_uv.x * look.t.z + look.t.w, v_uv.y + look.s.w);
	vec2 across = uv * (vec2(1.0) - look.s.xy);
	float ts = dot(look.t.xy, look.s.xy); /* one input texel along the axis */
	float q = dot(uv, look.s.xy) / ts - 0.5;
	float i = floor(q);
	float ff = clamp(q - i, 0.001, 0.999);
	float a = PI * ff / 3.0;
	float sa = sin(a);
	float ca = cos(a);
	float sp = sa * (3.0 - 4.0 * sa * sa); /* sin(pi f) */
	float w0 = LW(-1.0, -0.8660254, -0.5, -2.0);
	float w1 = LW(1.0, -0.8660254, 0.5, -1.0);
	float w2 = LW(-1.0, 0.0, 1.0, 0.0);
	float w3 = LW(1.0, 0.8660254, 0.5, 1.0);
	float w4 = LW(-1.0, 0.8660254, -0.5, 2.0);
	float w5 = LW(1.0, 0.0, -1.0, 3.0);
	float wsum = w0 + w1 + w2 + w3 + w4 + w5;
	vec3 s = (TAP(-2.0) * w0 + TAP(-1.0) * w1 + TAP(0.0) * w2 + TAP(1.0) * w3 + TAP(2.0) * w4 + TAP(3.0) * w5) / wsum;
	vec3 c = clamp(s, 0.0, 1.0);
	vec4 p = texture(u_texture, uv);
	vec4 x = vec4(c, 1.0);
	vec3 m = vec3(dot(look.r, x), dot(look.g, x), dot(look.b, x));
	o_color = vec4(mix(p.rgb, pow(clamp(m, 0.0, 1.0), vec3(look.a.x)), p.a), mix(1.0, p.a, look.s.z)); // test 181: GAMMA
}
