#version 450
// Test 124b: the game picture, FILTER BICUBIC (Catmull-Rom, 4x4 point-sampled taps), then SCREEN COLOR as game.frag.
// Test 125: a menu pixel (alpha 0, marked by sm_draw) is the plain centre sample, no colour, filter or outline.
// Test 179: the one-pass fallback (main.c's tp_frame: no room in eDRAM for pass 1). OUTLINE is outline.frag now.
// The weights are worked out once per axis (4 each), not per tap; no ifs (xsdk runs every arm) and no functions
// (xsdk refuses them: macros instead).
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_texture;
layout(push_constant) uniform Look {
	vec4 r;
	vec4 g;
	vec4 b;
	vec4 t;
	vec4 s; // unused here (outline.frag's screen pixel)
	vec4 a; // test 181: a.x = the GAMMA exponent (100 / gamma percent; 1.0 = none), applied after the matrix
} look;

#define TAP(PX, PY) texture(u_texture, vec2(PX, PY)).rgb
#define ROW(PY) (TAP(u.x, PY) * wx.x + TAP(u.y, PY) * wx.y + TAP(u.z, PY) * wx.z + TAP(u.w, PY) * wx.w)

void main()
{
	vec4 p = texture(u_texture, v_uv);
	vec2 q = v_uv / look.t.xy - 0.5;
	vec2 i = floor(q);
	vec2 f = q - i;
	vec2 f2 = f * f;
	vec2 f3 = f2 * f;
	/* Catmull-Rom for the taps at -1, 0, 1, 2 from the texel left of (above) the point; they add up to 1 */
	vec4 wx = vec4(-0.5 * f3.x + f2.x - 0.5 * f.x, 1.5 * f3.x - 2.5 * f2.x + 1.0,
	               -1.5 * f3.x + 2.0 * f2.x + 0.5 * f.x, 0.5 * f3.x - 0.5 * f2.x);
	vec4 wy = vec4(-0.5 * f3.y + f2.y - 0.5 * f.y, 1.5 * f3.y - 2.5 * f2.y + 1.0,
	               -1.5 * f3.y + 2.0 * f2.y + 0.5 * f.y, 0.5 * f3.y - 0.5 * f2.y);
	vec4 u = vec4(i.x - 0.5, i.x + 0.5, i.x + 1.5, i.x + 2.5) * look.t.x;
	vec4 v = vec4(i.y - 0.5, i.y + 0.5, i.y + 1.5, i.y + 2.5) * look.t.y;
	vec3 s = ROW(v.x) * wy.x + ROW(v.y) * wy.y + ROW(v.z) * wy.z + ROW(v.w) * wy.w;
	vec3 c = clamp(s, 0.0, 1.0);
	vec4 x = vec4(c, 1.0);
	vec3 m = vec3(dot(look.r, x), dot(look.g, x), dot(look.b, x));
	o_color = vec4(mix(p.rgb, pow(clamp(m, 0.0, 1.0), vec3(look.a.x)), p.a), 1.0); // test 181: GAMMA
}
