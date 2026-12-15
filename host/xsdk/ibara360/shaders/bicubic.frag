#version 450
// Test 179: FILTER BICUBIC (Catmull-Rom) along ONE axis, as the two passes of the game picture (main.c):
// pass 1 along u (the game texture, 320 texels across) into the eDRAM target, resolved to itex; pass 2 along v
// (itex's 240 rows) onto the screen. s.xy = the filter axis: (1, 0) pass 1, (0, 1) pass 2. t.xy = one input texel in
// uv, t.z = the scale of v_uv.x into the input's u (1.0 pass 1, Nu / 1280 pass 2). s.z = 1 on pass 1: the alpha
// passes through (the menu mark, sm_draw); 0 on pass 2: alpha 1.0. The centre texel is the point's own, so a menu
// pixel (alpha 0) stays plain (test 125). The weights are per tap set, as the 2D version; no ifs (xsdk runs every
// arm) and no functions (xsdk refuses them: macros instead).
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

/* the tap at offset K (-1..2) from the texel left of (above) the point, along the axis */
#define TAP(K) texture(u_texture, across + look.s.xy * ((i + (K) + 0.5) * ts)).rgb

void main()
{
	/* test 180: the offsets t.w (along u) and s.w (along v) move the sample onto the centre of the input's column / row
	 * (D3D samples the pixel's whole coordinate, so the uv of a texel boundary picked the column to its left / right) */
	vec2 uv = vec2(v_uv.x * look.t.z + look.t.w, v_uv.y + look.s.w);
	vec2 across = uv * (vec2(1.0) - look.s.xy);
	float ts = dot(look.t.xy, look.s.xy); /* one input texel along the axis */
	float q = dot(uv, look.s.xy) / ts - 0.5;
	float i = floor(q);
	float f = q - i;
	float f2 = f * f;
	float f3 = f2 * f;
	/* Catmull-Rom for the taps at -1, 0, 1, 2; they add up to 1 */
	vec4 w = vec4(-0.5 * f3 + f2 - 0.5 * f, 1.5 * f3 - 2.5 * f2 + 1.0,
	              -1.5 * f3 + 2.0 * f2 + 0.5 * f, 0.5 * f3 - 0.5 * f2);
	vec3 s = TAP(-1.0) * w.x + TAP(0.0) * w.y + TAP(1.0) * w.z + TAP(2.0) * w.w;
	vec3 c = clamp(s, 0.0, 1.0);
	vec4 p = texture(u_texture, uv);
	vec4 x = vec4(c, 1.0);
	vec3 m = vec3(dot(look.r, x), dot(look.g, x), dot(look.b, x));
	o_color = vec4(mix(p.rgb, pow(clamp(m, 0.0, 1.0), vec3(look.a.x)), p.a), mix(1.0, p.a, look.s.z)); // test 181: GAMMA
}
