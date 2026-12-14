// One layer of the game as a hologram plane (or the text-window panel, with every effect turned off).
// The game's pixels are sampled as sharp squares (nearest), so the picture keeps the original pixels.
shader_type spatial;
render_mode unshaded, cull_disabled, depth_draw_always, blend_mix, shadows_disabled;   // build 1.7: writes depth, so a controller or hand UNDER the hologram stays hidden

uniform sampler2D tex : source_color, filter_nearest, repeat_disable;
uniform vec4 uv_rect = vec4(0.0, 0.0, 1.0, 1.0);   // the part of the picture shown (x, y, w, h in 0..1)
uniform float opacity = 1.0;                         // whole plane (fades in / out)
uniform float holo = 0.35;                           // 0 = the picture as it is, 1 = see-through glowing hologram
uniform vec4 tint : source_color = vec4(0.45, 0.95, 1.0, 1.0);
uniform float tint_mix = 0.12;                       // how much the hologram colour tints the picture
uniform float scanlines = 0.18;                      // strength of the projector's lines (one per game pixel row)
uniform float edge_fade = 0.08;                      // the outer part (fraction of the size) fades out
uniform float solid_black = 0.0;                     // 1 = black pixels stay solid (back plane in "solid" look)
uniform float keep_black = 0.0;                      // 1 = pure black pixels stay solid with any hologram look (6.1: the
                                                     // game's black shadow shapes, like Snowdin's trees, on the objects layer)
uniform float time_offset = 0.0;

void fragment() {
	vec2 uv = uv_rect.xy + UV * uv_rect.zw;
	vec4 c = texture(tex, uv);
	if (c.a < 0.01) {
		discard;
	}
	vec3 col = c.rgb;
	float lum = dot(col, vec3(0.299, 0.587, 0.114));
	// hologram: dark pixels become see-through, the rest glows a little in the projector's colour
	float shadow = keep_black * (1.0 - step(0.04, lum));   // 1 for a black shadow pixel on a layer that keeps them
	float a = c.a * mix(1.0, clamp(0.25 + lum * 1.6, 0.0, 1.0), holo * (1.0 - solid_black) * (1.0 - shadow));
	col = mix(col, col * 0.6 + tint.rgb * lum * 0.9, tint_mix);
	// scanlines: one dark line per game pixel row (240 rows), plus a slow bright band moving up
	float row = fract(uv.y * 240.0);
	float line = 1.0 - scanlines * smoothstep(0.55, 0.95, row);
	float band = 1.0 + (scanlines > 0.0 ? 0.08 : 0.0) * holo * smoothstep(0.0, 0.03, 0.03 - abs(fract(uv.y - TIME * 0.12 + time_offset) - 0.5) * 0.06);
	col *= line * band;
	// soft edges
	vec2 d = min(UV, 1.0 - UV);
	float e = edge_fade > 0.0 ? smoothstep(0.0, edge_fade, min(d.x, d.y)) : 1.0;
	ALBEDO = col;
	ALPHA = clamp(a * e * opacity, 0.0, 1.0);
}
