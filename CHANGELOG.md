# Changelog

## Release Build 4 (version code 59)
- **Quest controller support:** both triggers start the game; left stick moves, A = confirm, B = cancel, Y = menu,
  X held 5 seconds closes the game.
- Both controllers have lasers for the windows: the trigger clicks, the trigger or grip drags a window by its white dot.
- The left controller's menu button shows / hides the windows.
- Grip the projector to move it: hold a controller over it and press the grip (both grips: resize). The projector and
  its blue dot show before the game starts, and during the game only when a controller comes close to it.
- Double tap both grips = cheats console (only with Allow Cheats ON).
- While the Quest controllers run the game, Settings > Controller is locked on None (the game is drawn over the
  controllers).
- Settings: the Controller size slider is gone.

## Release (version code 56)
- Cheats are off by default: turn on **Allow Cheats** in the Save / Load window to open the console.
- The on-screen console keyboard has `_` instead of `-` (room names use it).
- Settings: the Layer depth (3D) slider is gone (the layers lie flat together).

## Earlier builds (newest first)

## Build 20  (version code 55) - the VR build
**New in 20:** everything since Build 18 - 19: all four battle box lines stand up; 19.1: `map` and the editor's room pick
stop the old music; and: Asgore's fight - the three glints in his eye before the spear swipe show in 3D (his body covered them).
**New in 19.1:** the console's `map` (and picking a room in the level editor) stops the music that was playing; the new
room starts its own music as usual.
**New in 19:** battles - all four lines of the battle box stand up in 3D (only the right one did when the box is wide).
**New in 18:** the game's drawing does the same pixels with less work (everywhere; it matters most in the Asriel fight,
which ran in slow motion on the Quest, and Omega Flowey) - checked identical, frame by frame. Only in the Asriel fight:
his rainbow background is now behind the battle box, buttons, HP bar and text box (it was drawn
over them).
**New in 17.1:** Omega Flowey - the six souls that come to help show over his TV (they were hidden inside it).
**New in 17:** the SNES controller is gone - its model, textures and script are out of the files, and Settings >
Controller has two modes: PASSTHROUGH CUTOUT (default) and NONE. A saved "virtual" setting becomes cutout.
**New in 16.1 (only these scenes):** the ending's friend scene (Flowey with everyone): the battle box's black area no
longer stands in front of Flowey and the speech bubbles; Omega Flowey: the ACT sign is readable (the white side panels
still go over it, his pipes don't).
**New in 16 (= 15.7):** the life bar and damage number over a monster you hit are in front of it (Asgore's was swallowed by
his popped-out figure).
**New in 15.6:** fights no longer flicker (15.4's "draw each layer only where it has pixels" is taken out); the quick
laser fight shows its beams again (Hotland's lasers lie flat only on the map; in that fight they're in front, like
bullets); undynebridge's raised bridge top is half the blocks (54543 -> 27790, same picture).
**New in 15.5 (speed, same picture):** the figures' blocks are built by the game thread right after each frame, so the
headset's frame only picks them up (Omega Flowey: 0.7 ms -> 0.01 ms per game frame on a PC).
**New in 15.4 (speed, same picture):** figure blocks of one colour next to each other are one block, on the board and
on the flat screen (Snowdin's houses 36250 -> 24882, Omega Flowey's black body 35503 -> 6773); the layers are drawn
only where they have pixels (an empty layer not at all); the block count is set only when it changes.
**New in 15.3:** the headset's frame no longer waits for the game: the game thread used to hold a shared lock while it
converted every finished picture (all layers, text, block lists) and the headset's frame waited for it on every game
frame; now it's converted first and handed over in an instant. Same picture, same data.
**New in 15.2:** lighter walls for the Quest, same picture: same-colour blocks stacked on each other are one block
(wall faces and the layout boxes' sides): ruins5 60000 -> 35064 blocks, castle_front 43937 -> 23240, Snowdin town
10924 -> 4044; walls that didn't change (standing still, a text box) are not rebuilt or sent to the GPU again.
**New in 15.1:** PC test version: "Quest limits.bat" starts it with the Quest 3's load (two 2064x2208 eyes, app work
x4 like the slower CPU) and an on-screen meter against the 72 fps budget. The Quest itself plays the same as 15.
**New in 15:** Build 14's two wall speed changes are taken back (walls exactly as in 13.3), to check whether they
caused the headset freezes in wall-heavy rooms (castle_front, Snowdin). Everything else from 14 stays.
**New in 14:** Grillby's: the diners in the booths draw whole (they're part of the booth); Hotland's lasers lie
flat across the path in every laser room, and the laser fight shows; shootguy 1-5, cookingshow and newsreport on the
flat screen (the game's exact picture); faster walls: same-colour wall pixels in a column are one block, and unchanged
walls are not sent to the GPU again (same picture).
**New in 13.3:** Muffet: she sits on her web (visible), text box above it; purple web lines in her fight; the pet
attack screen is no longer black (sprite_create_from_screen added). Omega Flowey: his upper body is pitch black again
in the attack phases (no colours twitching over ACT / the souls).
**New in 13.2:** Undyne throwing you off the bridge runs at full speed (39 stacked white flashes were drawn pixel by
pixel: 0.3 s a frame - now merged; the flash is also as bright as in the real game); the game waits while the view
switches between the map and the flat screen (no free hits); the flat screen sits lower; while a game runs only
the projector's blue dot shows; Undyne's tilted zoom-ins in undynefinal (camera follow + view_angle).
**New in 13.1:** Undyne's fight: her green-soul spears no longer stop after one (scripts can change their own
arguments now, like GameMaker - also fixes music fades and flashes that use it); the shield around the green soul
is visible; undynefinal (her speech with the castle) is on the flat screen.
**New in 13:** a full item box (or any big menu) no longer has a diamond-shaped hole in its text: each doubled font
pixel (2x2) is one block, so text needs about a quarter of the blocks and stays under the limit.
**New in 12.2:** the opera (fire_operatest) is shown as the one flat game picture - no layers (its stage scenery
came apart and a grey background showed).
**New in 12.1:** the opera (fire_operatest) is on the flat screen; iceentrance: the snow hat (and the snow falling
off it) sits on Frisk's head instead of standing further back.
**New in 12:** figures stay whole when sprites overlap (Sans stands whole behind his booth in water2 / fire1, characters
close together no longer cut each other; the igloo stays one piece); snowpuzz: the floor copies of the trees are
snow; iceentrance: Frisk is hidden in the forest over the ice track like the flat game; True Lab operating tables
and beds lie flat; text boxes go above the Pop outs in outsideworld and onionsan; Alphys's lab (fire_lab1/2) is on
the flat screen; Itamar's newest layout (89 rooms) built in.
**New in 11:** solid collisions work like GameMaker (both sides step back): Sans's goodbye talk in Snowdin
(tundra2) no longer piles text boxes on top of each other.
**Build 9 had: everything from the PC builds 8.3 - 8.13 below, plus Itamar's layout (63 rooms: Ruins, Snowdin town,
Waterfall, Hotland, Core, the castle) built in as the game's default layout (project/layout.json).**
**New since the last VR build you installed (Build 8):**
- **8.13** Hotland lava glows under the floor again (was a flat sheet in the sky); the throne room's light/shadow
  overlay lies on the floor (no more black slabs), the throne stands properly; house interiors and shops are shown on
  the flat screen like the fights (not Toriel's house, not Asgore's house); console `tp x y` moves the player.
- **8.12** Big buildings drawn as one object (Papyrus and Sans's house) always stand up on the map (they used to
  pop up only while the screen edge cut them).
- **8.11** Big Pop outs: the room's black background inside one no longer stands up as a black slab, and a Pop out
  past the 3D block limit keeps the rest flat in the picture instead of leaving holes.
- **8.10** Things drawn in two parts at the same spot pop out as one figure (Snowdin's igloo no longer comes apart).
- **8.9** Snowdin town no longer has a yellow glow: a room's background colour shows only where the game shows it.
- **8.8** Textures no longer go black when you walk into a room through a door (they were taken during the black fade).
- **8.7** Lowers that touch or overlap become one Lower (same for Uppers): no banks / sides between them.
- **8.6** Textures stay: always taken from the room's original picture, so Black / See-through / paints / pastes done
  later never change a texture already used. The picked texture is dropped when you change rooms.
- **8.5** Switches, signs and marks inside a Stand up wall now show on that wall in the game. Lowers no longer turn
  black in rooms with many walls (hidden wall backs give way first when the 3D block limit is reached).
- **8.4** Editor: spin Stand up walls (Z / C while holding RIGHT on one, or the Spin 90° buttons for the selected wall).
- **8.3** Editor: new Copier tool (2D map) - copy part of a room, move / turn it, paste it; Stand up over a paste makes it a wall.
- **8.2** No game change: the signing key is out of the repo (GitHub secrets), so the code can be public.
- **8.1** You can move again after talking to Napstablook in the Ruins. The game's events now run in GameMaker's own
  order (object by object), which fixes this kind of "stuck after talking" problem everywhere.

**Build 8 (since 7.1):**
- **8** The projector fades away while your hands are together on the controller and comes back when they're apart
  (quick while playing, slow before the game starts). Buttons checked: Cross / Xbox A / Nintendo A = confirm,
  Circle / Xbox B / Nintendo B = cancel, Triangle / Xbox Y / Nintendo X = menu. **Run "Install / Update on Quest"
  once: it now also copies credits.txt (the end credits' names).**
- **7.6** End credits: the names fly at you again (credits.txt read from the game folder).
- **7.5** Text with no box around it (like "Frisk!" in the dark before the barrier) now shows.
- **7.4** Asriel's goodbye scene: Asriel is a normal 3D figure (no blue glow under the text box).
- **7.3** Omega Flowey knife phase: knives, box, text and HP bar no longer go black. More projectile kinds recognised.
- **7.2** Omega Flowey: the heart and projectiles no longer vanish.
