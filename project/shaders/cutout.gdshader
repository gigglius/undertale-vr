// Passthrough cutout (AR build 1.7): wherever this shape is drawn IN FRONT of the hologram, it clears the app's picture
// to fully see-through (colour 0, alpha 0), so the headset's camera view - your real hands, your real controller -
// shows there. It is depth-tested: behind or under the hologram nothing is cut, so the hologram stays in front.
// (multiply blend with 0 = clear: colour = src * dst = 0, alpha = srcA * dstA = 0)
shader_type spatial;
render_mode unshaded, blend_mul, depth_draw_always, cull_back, shadows_disabled;

void fragment() {
	ALBEDO = vec3(0.0);
	ALPHA = 0.0;
}
