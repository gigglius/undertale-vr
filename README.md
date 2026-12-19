# Undertale VR Release

**Undertale as a table-top hologram on the Meta Quest 3.** The game plays on your real table in passthrough mixed
reality. Characters and objects pop out as 3D blocks, text boxes float above the board, and battles stand up on a
screen in front of you, with a 3D heart and bullets.

This is an unofficial fan project. **Undertale belongs to Toby Fox.** No part of the game is in this repository or in
the app: you need your own copy of Undertale, and the installer copies its files from your PC to your headset.


This project was **vibe-coded with AI**. The code was written by Claude, an AI by Anthropic, with my direction,
testing and design. It includes our own runner for Undertale's game code (written in C, no GameMaker runtime), the Quest
app (Godot) and the Windows installer.

The 3D look of **90 rooms was edited by hand**: walls, water, raised floors, see-through areas and pop-outs, made room by
room with the level editor built into the PC version.

## What you need

- **Meta Quest 3**
- **A controller:** the Quest's own controllers, or a Bluetooth game controller paired with the headset: PlayStation
  (DualSense), Xbox or Nintendo. The game was tested with the DualSense controller.
- **Your own copy of Undertale for Windows.** Tested with the Steam version 1.08. Other versions may not work.
- **A Windows PC** and a USB cable for the headset, to install.

## Download and install

1. Open the **Releases** page of this repository (on the right side of the GitHub page) and download from the newest
   release:
   - `Undertale-AR-Installer.exe` - the Windows installer (it contains the app)
   - optional: `UndertaleAR_PC_Test.zip` - the PC version, no headset needed
2. Turn on **Developer Mode** for your headset: Meta Horizon app on your phone > Devices > your Quest > Developer Mode.
3. Connect the headset to the PC with a USB cable, put it on and allow USB debugging when it asks.
4. Run `Undertale-AR-Installer.exe`. Windows may warn that it's from an unknown publisher: More info > Run anyway.
5. Click **Locate your Undertale folder** and pick the folder where `UNDERTALE.exe` is
   (Steam: `...\steamapps\common\Undertale`).
6. Click **Install / Update on Quest**. It installs the app and copies the game's files and music onto the headset.
7. On the headset, open **Library > Unknown Sources > Undertale AR**.

To update later, download the newer installer and click **Install / Update on Quest** again. Your saves stay.
The installer can also copy your PC save to the headset, and back up the headset's saves to the PC.

## Playing

- **Both triggers (L2 + R2)** start the game from the projector.
- **D-pad or left stick** moves.
- **Confirm / cancel / menu:**

  | Controller | Confirm | Cancel | Menu |
  |---|---|---|---|
  | PlayStation | Cross | Circle | Triangle |
  | Xbox | A | B | Y |
  | Nintendo | A | B | X |

- **Options:** a short press opens the menu. Hold it for **5 seconds** to close the game.
- **PS / Home button** shows or hides the windows (Settings, Save / Load).
- **Your hands:** pinch the projector to move it, and pinch with both hands and pull apart or together to resize.

### Quest controllers

- **Both triggers** start the game from the projector.
- **Left stick** moves. **A** = confirm, **B** = cancel, **Y** = menu.
- Hold **X** for **5 seconds** to close the game.
- **Left menu button** shows or hides the windows.
- **Lasers:** point either controller at a window; the **trigger** clicks. The **trigger or grip** on a window's white dot
  drags the window.
- **Grip** the projector to move it: hold a controller over it and press the grip. Grip it with both controllers and pull
  apart or together to resize.
- **Double tap both grips** to open the cheats console (only when Allow Cheats is ON).
- The projector and its blue dot show before the game starts, and during the game only when a controller comes close
  to it.
- While the Quest controllers run the game, **Settings > Controller** is locked on *None*: the game is drawn over the
  controllers.

### Save / Load window

- **Lock Quick Saves:** ON by default, so you play the intended way with the game's own SAVE points. Turn it off to use
  Quick Save / Quick Load (or click the left / right stick).
- **Allow Cheats:** OFF by default. Turn it on to open the cheats console with the touchpad (or Options + R1 + R2).
- **Delete All Progress** starts fresh.

### Cheats (when Allow Cheats is ON)

| Command | What it does |
|---|---|
| `god` | You can't take damage (type it again to turn it off) |
| `ghost` | Walk through everything, no battles or cutscenes; doors still work |
| `encounters off` / `encounters on` | Random battles off / on |
| `checkpoint <number>` / `checkpoint next` / `checkpoint pre` | Jump between save points (`checkpoint` lists them) |
| `map <room>` | Go to any room, e.g. `map sanscorridor` |
| `where` / `tp <x> <y>` | Where you are / move there |
| `help` | The list |

## PC version (no headset)

Unzip `UndertaleAR_PC_Test.zip` and keep both files together. Run `UndertaleAR_PC_Test.exe`: it finds Undertale where
Steam or GOG installed it (or asks for the folder once), then press Z or Enter.

- **Arrow keys, Z / Enter, X / Shift, C / Ctrl:** the game's own keys.
- **Hold the right mouse button and move the mouse:** turn around the hologram. **Mouse wheel:** closer / farther.
- **F1:** hide / show the windows. **F4:** full screen.
- **` (the key left of 1):** cheats, when Allow Cheats is ON.
- **F2:** the level editor, the tool the 90 rooms were made with. Your edits are saved to `UndertaleAR/layout.json`
  next to the program.

More in `PC_TEST_README.txt`.
