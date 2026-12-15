#version 450
// Test 124b: the game picture, FILTER NEAREST / BILINEAR (the C side picks the sampler), then SCREEN COLOR.
// Test 125: a menu pixel (alpha 0, marked by sm_draw) is the plain centre sample, no colour, filter or outline.
// Test 126: BILINEAR made from 4 point taps (look.t.w = 1.0), so menu texels (alpha 0) stay plain.
// Test 179: OUTLINE is outline.frag now (no Sobel here).
// No ifs (xsdk turns them into selects, every arm runs): the colour mode is a 3x4 matrix (rows r, g, b times
// (R, G, B, 1)). t.xy = one texel.
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_texture;
layout(push_constant) uniform Look {
	vec4 r;
	vec4 g;
	vec4 b;
	vec4 t;
	vec4 s; // test 179: unused here (outline.frag's screen pixel)
	vec4 a; // test 181: a.x = the GAMMA exponent (100 / gamma percent; 1.0 = none), applied after the matrix
} look;

#define TAP(PX, PY) texture(u_texture, vec2(PX, PY)).rgb

void main()
{
	vec4 p = texture(u_texture, v_uv);
	/* test 126: a 4-tap bilinear from point taps (bicubic.frag's texel maths), blended by look.t.w */
	vec2 q = v_uv / look.t.xy - 0.5;
	vec2 i = floor(q);
	vec2 f = q - i;
	vec4 u = vec4(i.x + 0.5, i.x + 1.5, i.x + 0.5, i.x + 1.5) * look.t.x;
	vec4 v = vec4(i.y + 0.5, i.y + 0.5, i.y + 1.5, i.y + 1.5) * look.t.y;
	vec3 bil = TAP(u.x, v.x) * (1.0 - f.x) * (1.0 - f.y) + TAP(u.y, v.y) * f.x * (1.0 - f.y) +
	          TAP(u.z, v.z) * (1.0 - f.x) * f.y + TAP(u.w, v.w) * f.x * f.y;
	vec3 c = mix(p.rgb, bil, look.t.w);
	vec4 x = vec4(c, 1.0);
	vec3 m = vec3(dot(look.r, x), dot(look.g, x), dot(look.b, x));
	o_color = vec4(mix(p.rgb, pow(clamp(m, 0.0, 1.0), vec3(look.a.x)), p.a), 1.0); // test 181: GAMMA
}
