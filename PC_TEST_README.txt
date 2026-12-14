UNDERTALE VR - PC VERSION (no headset)
THIS IS THE RELEASE (Undertale VR Release) - the full history is in CHANGELOG.md in the repository.
  Cheats are OFF by default: turn on "Allow Cheats" in the Save / Load window, then ` opens the console.
  Quest limits: double-click "Quest limits.bat" (next to the exe) to run it with about the Quest 3's load and a meter
  (top left) against the headset's 72 fps budget. Red = too heavy for the headset there; green is not a promise.

The same app as the Quest version, on your PC screen, for quick testing. Keep both files in the same folder:
  UndertaleAR_PC_Test.exe
  libundertale_host.windows.template_release.x86_64.dll

START
  Double-click UndertaleAR_PC_Test.exe. It finds Undertale where Steam (any Steam library) or GOG installed it and
  reads the game from there (nothing is copied). If it can't find it, it asks you for the folder that has data.win,
  once. Then press Z or Enter to start.
  Windows may warn that the program is from an unknown publisher (it is not signed): "More info" -> "Run anyway".

CONTROLS
  Right mouse button held + move mouse   turn around the hologram
  Mouse wheel                            closer / farther
  Left click                             press buttons and sliders in the windows (click empty space to let go
                                         of a window, so the keys go back to the game)
  Arrow keys, Z / Enter, X / Shift, C / Ctrl   the game's own keys
  Esc                                    short press = menu (like C); hold 5 seconds = close the game
  ` (the key left of 1)                  cheats console, when Allow Cheats is ON in the Save / Load window
                                         (type, Enter to run, ` or Esc to close)
  F1                                     hide / show the windows
  F4                                     full screen on / off
  F6 / F9                                quick save / quick load (when unlocked in the Save / Load window)

LEVEL EDITOR (F2) - the game pauses and is muted; F2 again goes back to playing in the room you looked at
  The automatic 3D walls are OFF: the game is flat until you build it. Characters and objects still pop out.
  View: 2D map (one camera view at a time, the game's 3D beside it) or 3D room (the whole room as one model).
  Find a room by name in the list. Move: WASD / arrow keys (Shift = faster); in 3D they slide the camera.
  Mouse: LEFT = draw with the tool.  RIGHT on a character / object = Pop out / Flat / On the wall.
         MIDDLE drag = turn the 3D (on the 2D map: move the view).  Wheel = closer / farther.
  Join walls: LEFT-click one Stand up wall, then another - the gap between them becomes wall (same top and bottom,
  the left wall's bricks carried on, their pattern lined up).
  Tools: Stand up (a wall front), Raise (a box at "Height"), Lower (down by "Height": water, pits), Upper (Lower the other way: up by "Height"), Black (recolours the picture black,
  stays flat), Flat, Erase, Texture (LEFT-drag over a picture takes it, RIGHT-drag an area places it there).
  See-through: area (LEFT-drag a rectangle, or Brush), See-through: pixel (LEFT-drag: every pixel you touch disappears) and See-through: fill (LEFT-click: the whole
  patch of that one colour disappears, like a paint bucket). Floor, walls and background there are gone - in VR
  your real room shows through. Erase takes see-through back.
  Pop out: paint over part of the picture (Brush is easiest) - it stands up as a voxel figure like the characters
  (touching strokes = one figure, standing on its lowest row).
  2D map zoom: mouse wheel over the map (zooms where the mouse points).
  In the 3D room every tool you drag with also works ON wall fronts, box tops and Pop out figures (on their own
  picture). TEXTURING IN 3D (Texture tool): LEFT-drag over any picture takes a texture, then
    - wall fronts, Raise / Upper tops, a Lower's bottom (look into it): RIGHT-drag = place it there
    - sides (wall ends and backs, Raise / Upper sides, a Lower's inner walls): RIGHT-click = all its sides get it
  Turn the camera (middle mouse) until the face you want is the nearest one.
  Rectangle or Brush. Ctrl+Z = undo.
  MOVE a shape: hold RIGHT on it - WASD moves it around (Shift = 8 px), Up / Down arrows move it up / down
  (a Lower area: deeper / shallower; a Raise box or Upper area: higher / lower). Let go of the right button when done.
  A moved shape takes its picture along with it.
  RESIZE: the selected shape (the one you just drew, or right-clicked) has white handles on its corners and
  edges - LEFT-drag one, like a text box.
  SAVING: automatic. Every change goes at once into UndertaleAR/layout.json next to the program ("Open the file's
  folder" in the editor). Send that file; it goes into the next build and the game uses it exactly as it is.

CHEATS (` key, when Allow Cheats is ON): god, ghost (walk through everything, no talking / cutscenes / battles, doors still work),
  encounters on/off, checkpoint <number> / next / pre
  map <room>  - go to a room (full name or part of it, e.g. map sanscorridor)

FILES
  Saves, quick saves and reports go to the UndertaleAR folder next to the program.
  Your real PC Undertale progress (%LOCALAPPDATA%\UNDERTALE) is never touched.
