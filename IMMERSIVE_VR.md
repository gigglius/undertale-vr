# Immersive VR implementation notes

## First increment: opaque XR presentation

The `vr/immersive-underground` branch adds an opt-in **Immersive VR (experimental)** setting for an active OpenXR headset.

- Turning it on switches OpenXR from alpha-blended passthrough to opaque composition.
- The existing layered/voxel/wall presentation is placed farther in front of the headset and enlarged to the current renderer's supported 1.2 m board width.
- Turning it off restores the original passthrough tabletop placement and the saved board-size setting.
- The setting defaults to off, so existing mixed-reality behavior is unchanged.
- The Undertale C runner, saves, battle state, gamepad mapping, and Quest Touch mappings are not replaced.

## Important scope boundary

This is an immersive presentation milestone, **not yet a complete first-person, walkable 3D remake**. The game runner still produces Undertale's original 2D game state and the existing Godot renderer presents its layers, voxel figures, and generated walls. Room-scale locomotion, per-room walkable geometry, player collision/navigation, and first-person camera-relative battle presentation remain follow-up work. They need a deliberate mapping from the runner's room/player coordinates into the 3D scene rather than pretending a large tabletop is already a full 3D Underground.

## Quest 3 verification checklist

1. Build and install the APK from this branch with the existing GitHub Actions workflow.
2. Confirm default launch still uses passthrough and the original tabletop layout.
3. In Settings, enable **Immersive VR (experimental)**; confirm passthrough disappears and the enlarged board remains stereo-rendered.
4. Start a game with both triggers; check map, battle, menu, and text-window transitions.
5. Disable immersive mode; confirm passthrough and the original board placement/size return.
6. Re-launch and confirm the saved mode is restored.
7. Run the existing headless core, PC app, and Quest controller tests; then perform headset-only XR verification.
