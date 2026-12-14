// Voxel blocks (figures, walls, pop-out text): the pixel's own colour, shaded per face so the blocks look solid.
// Unshaded + multiplied: black stays black (Build 5 - lit black blocks looked like grey rectangles).
shader_type spatial;
render_mode unshaded, cull_back, shadows_disabled;

varying float shade;

void vertex() {
	vec3 n = NORMAL;
	// the face toward you keeps the exact colour (white stays white); top a little darker, sides / bottom darker
	shade = n.z > 0.5 ? 1.0 : (n.y > 0.5 ? 0.9 : (n.y < -0.5 ? 0.55 : (n.z < -0.5 ? 0.7 : 0.78)));
}

void fragment() {
	ALBEDO = COLOR.rgb * shade;
}
