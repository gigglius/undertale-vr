// Pop-out letters / small sprites of the windows: like voxel.gdshader, but drawn after the window panels (which are
// always on top) and without a depth test, so text shows over everything, 3D walls included (Itamar's note, Build 6).
// The host sends the blocks in painter's order (outside of the box first, its middle last).
shader_type spatial;
render_mode unshaded, cull_back, shadows_disabled, blend_mix, depth_draw_never, depth_test_disabled;   // text: over everything, walls included (painter order from the host)

varying float shade;

void vertex() {
	vec3 n = NORMAL;
	shade = n.z > 0.5 ? 1.0 : (n.y > 0.5 ? 0.9 : (n.y < -0.5 ? 0.55 : (n.z < -0.5 ? 0.7 : 0.78)));
}

void fragment() {
	ALBEDO = COLOR.rgb * shade;
	ALPHA = 1.0;
}
