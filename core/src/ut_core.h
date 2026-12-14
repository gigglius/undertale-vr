// ut_core: our own runner for the user's Undertale (GameMaker Studio 1.4, bytecode 16) as a plain C library.
// No window, no OS-specific code. Used by the headless tests and (later) the Quest app's Godot extension.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define UT_W 640                 /* the game's window / application surface */
#define UT_H 480

/* GameMaker virtual key codes the game reads */
#define UT_VK_LEFT 37
#define UT_VK_UP 38
#define UT_VK_RIGHT 39
#define UT_VK_DOWN 40
#define UT_VK_ENTER 13
#define UT_VK_ESCAPE 27
#define UT_VK_SHIFT 16
#define UT_VK_CONTROL 17
#define UT_VK_SPACE 32
#define UT_VK_F4 115

/* picture planes (layers), each UT_W x UT_H 0xAARRGGBB, A=0 see-through.
   FLOOR: backgrounds + floor tiles. OBJ: characters/objects (voxel figures). TOP: tiles/effects above the characters.
   WIN: text boxes and menus (objects drawing on the camera with text/boxes, and what they create). */
enum { UT_PL_FLOOR = 0, UT_PL_OBJ = 1, UT_PL_TOP = 2, UT_PL_WIN = 3, UT_PL_BACK = 4, UT_PL_COUNT = 5 };   /* BACK: the room's background colour */
typedef struct { int16_t x, y, foot, group; uint8_t r, g, b, a; } UtVoxel;   /* x,y,foot in game pixels (320x240) */
#define UT_VOX_FINE 0x2000   /* group bit: x, y, foot in full-size pixels (640x480), a half-size block (7.1) */
#define UT_VOX_PROJ 0x4000   /* group bit: a projectile (6.3) - drawn in front of every other figure */

/* status bits */
#define UT_ST_ENDED   1          /* the game called game_end (Undertale closes itself on purpose) */
#define UT_ST_HALTED  2          /* the runner stopped on something it can't do yet (ut_halt_message) */
#define UT_ST_MAP     4          /* walking around (the player is in the room): board layout */
#define UT_ST_WINDOW  8          /* a text box / menu is on screen (window plane has pixels) */
#define UT_ST_BATTLE 16          /* a battle is running */
#define UT_ST_FLATPIC 32         /* Build 12.1: show this room as the one flat picture, no layers (the opera) */

/* game_dir: folder with data.win and the mus_*.ogg files. save_dir: where the game's own save files go
   (file0, file9, undertale.ini, ...). Returns 0 = ok, else a negative code; ut_halt_message() says why. */
int  ut_init(const char *game_dir, const char *save_dir);
void ut_preload(void);                         /* decode all texture pages now (~1 s on PC, 188 MB) */
void ut_set_key(int vk, int down);             /* hold / release a key (GameMaker key code) */
void ut_run_frame(void);                       /* one game frame (the game runs at 30 per second) */
const uint32_t *ut_frame_argb(void);           /* UT_W x UT_H, 0xAARRGGBB */
int  ut_status(void);
int  ut_panel_lift(void);   /* Build 12: game px to lift the text panels by (rooms with tall Pop outs) */
const char *ut_halt_message(void);
int  ut_frame_count(void);
int  ut_room(void);                            /* current room index */
const char *ut_room_name(void);
int  ut_instance_count(void);
void ut_restart(void);
void ut_end_game(void);                        /* close the game like its own game_end (the app: Options held 5 s) */
int  ut_console(const char *line, char *out, int len);                         /* start the game again (after it ended) */
void ut_shutdown(void);
void ut_set_layers(int on);                    /* planes on (default) / off (a bit faster) */
const uint32_t *ut_layer_argb(int plane);
int  ut_window_boxes(int *xywh, int max);      /* boxes of the windows on screen in UT_W x UT_H pixels; returns count */
int  ut_voxels(UtVoxel *out, int max);         /* figure-sized objects as voxels (one per game pixel); taken out of the figures plane */
void ut_set_voxels(int on);
void ut_fade(float *rgba);
int  ut_win_voxels(int x0, int y0, int w, int h, UtVoxel *out, int max);  /* letters + small sprites of the windows
                                                                             layer in a rectangle, at 640x480 */
int  ut_walls(UtVoxel *out, int max);          /* 3D walls (map only), game pixels. group -1: face pixel (foot = edge row); -3: body behind a face column (y = top, foot = edge row, a = depth); -2: raised body run (foot = height, a = run length); -4: 1 px picture skin on top of a raised run (foot = top height, a = length); -5: gateway voxel pixel (like -1, 6 px thick); -6: one pixel of a box's side, foot = height level; -7: water bank, a column from foot (below 0) up to the floor */
void ut_set_walls(int on);
void ut_win_layer_cut(uint32_t *out);          /* the windows layer minus the pop-out letters / sprites (UT_W x UT_H) */                     /* the game's whole-screen fade this frame (r,g,b in 0..1, a = strength) */                    /* off: everything stays flat in the figures plane */
/* sound: the app plays the user's own sound data and follows this list every frame */
typedef struct { int id, sound; float gain, pitch, pos; uint8_t loop, paused; } UtVoice;
int  ut_voices(UtVoice *out, int max);         /* sounds playing now (pos in seconds) */
int  ut_sound_count(void);
const char *ut_sound_name(int sound);
int  ut_sound_data(int sound, const uint8_t **data, int *len, const char **file, double *length);  /* 1 WAV, 2 OGG, 3 file */
/* quick saves (the whole running game; separate from the game's own save files, which are never touched by them) */
int  ut_save_state(const char *path, const char *label);   /* + <path>.bmp thumbnail 160x120; 0 = ok */
int  ut_load_state(const char *path);                      /* 0 = ok */
const char *ut_state_error(int code);
int  ut_peek_state(const char *path, int64_t *unix_time, char *label, int labellen, int *frame);

/* diagnostics */
const char *ut_unknown_functions(void);
const char *ut_messages(void);                /* runner notes (one per line) */        /* comma separated built-ins the game called that we don't have */
int  ut_audio_playing(char *names, int len);
int  ut_debug_vars(const char *obj, char *buf, int len);
int  ut_debug_list(char *buf, int len);
int  ut_debug_coll(const char *obj, const char *other, char *buf, int len);  /* obj name or "global" */   /* names of sounds now playing (diagnostics only) */

#ifdef __cplusplus
}
#endif
