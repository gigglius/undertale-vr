// ut_audio.c - sound bookkeeping: which sounds play, their position, gain, pitch and length. The game's logic waits on
// audio_is_playing / track position, so this must be right even before real sound output exists (headless).
// Lengths come from the user's files: embedded WAV/OGG in data.win (AUDO) and the external mus_*.ogg files.
#include "ut_internal.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define MAXV 128
typedef struct { int used, id, snd, loop, paused; double pos, gain, gain_to, gain_rate, pitch; } Voice;
static Voice vo[MAXV]; static int next_id = 100000; static int all_paused;

static double ogg_len(const uint8_t *d, size_t n) {
  if (n < 64 || memcmp(d, "OggS", 4)) return -1;
  /* identification header: first page, packet starts with 0x01 'vorbis' */
  int ns = d[26]; const uint8_t *pk = d + 27 + ns;
  if (pk + 16 > d + n || pk[0] != 1 || memcmp(pk + 1, "vorbis", 6)) return -1;
  uint32_t rate = pk[12] | pk[13] << 8 | pk[14] << 16 | (uint32_t)pk[15] << 24; if (!rate) return -1;
  for (size_t p = n >= 14 ? n - 14 : 0; p > 0; p--) {
    if (!memcmp(d + p, "OggS", 4) && p + 14 <= n) { uint64_t g = 0; for (int k = 7; k >= 0; k--) g = (g << 8) | d[p + 6 + k]; return (double)g / rate; }
  }
  return -1;
}
static double wav_len(const uint8_t *d, size_t n) {
  if (n < 44 || memcmp(d, "RIFF", 4) || memcmp(d + 8, "WAVE", 4)) return -1;
  uint32_t rate = 0, bpsec = 0; size_t p = 12;
  while (p + 8 <= n) { uint32_t L = d[p + 4] | d[p + 5] << 8 | d[p + 6] << 16 | (uint32_t)d[p + 7] << 24;
    if (!memcmp(d + p, "fmt ", 4) && p + 24 <= n) { rate = d[p + 12] | d[p + 13] << 8 | d[p + 14] << 16 | (uint32_t)d[p + 15] << 24;
      bpsec = d[p + 16] | d[p + 17] << 8 | d[p + 18] << 16 | (uint32_t)d[p + 19] << 24; }
    else if (!memcmp(d + p, "data", 4)) return bpsec ? (double)L / bpsec : -1;
    p += 8 + L + (L & 1); }
  (void)rate; return -1;
}
static int nmissing;
void audio_init(void) {
  for (int i = 0; i < D.nsnd; i++) {
    Sound *s = &D.snd[i]; s->length = -1;
    if ((s->flags & 3) && s->audiofile >= 0 && s->audiofile < D.naudo) {
      const uint8_t *a = D.audo[s->audiofile]; size_t n = D.audolen[s->audiofile];
      s->length = wav_len(a, n); if (s->length < 0) s->length = ogg_len(a, n);
    } else if (s->file && *s->file) {
      char p[1200]; snprintf(p, sizeof p, "%s/%s", S.data_dir, s->file);
      const char *dot = strrchr(s->file, '.'); if (!dot) snprintf(p, sizeof p, "%s/%s.ogg", S.data_dir, s->file);
      FILE *f = fopen(p, "rb");
      if (f) { fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET); uint8_t *b = malloc((size_t)L);
        if (fread(b, 1, (size_t)L, f) == (size_t)L) s->length = ogg_len(b, (size_t)L); free(b); fclose(f); }
      else { nmissing++; if (nmissing < 6) ut_log("missing music file: %s", s->file); }
    }
    if (s->length < 0) s->length = 1.0;
  }
  if (nmissing) ut_log("%d music files not found next to data.win", nmissing);
  if (getenv("UT_TRACE_SND")) for (int i = 0; i < D.nsnd; i++) if (strstr(D.snd[i].name, "mus_story") || i < 2) ut_log("snd %d %s file=%s af=%d flags=%x len=%.2f", i, D.snd[i].name, D.snd[i].file, D.snd[i].audiofile, D.snd[i].flags, D.snd[i].length);
}
void audio_reset(void) { memset(vo, 0, sizeof vo); all_paused = 0; }
void audio_step(double dt) {
  if (all_paused) return;
  for (int i = 0; i < MAXV; i++) { Voice *v = &vo[i]; if (!v->used || v->paused) continue;
    if (v->gain_rate != 0) { v->gain += v->gain_rate * dt; if ((v->gain_rate > 0 && v->gain >= v->gain_to) || (v->gain_rate < 0 && v->gain <= v->gain_to)) { v->gain = v->gain_to; v->gain_rate = 0; } }
    v->pos += dt * (v->pitch > 0 ? v->pitch : 1);
    double len = D.snd[v->snd].length;
    if (v->pos >= len) { if (v->loop) v->pos = len > 0 ? fmod(v->pos, len) : 0; else v->used = 0; } }
}
#define F(name) static void name(Ctx *c, Value *ret, int argc, Value *argv)
#define UNUSED (void)c; (void)ret; (void)argc; (void)argv
static double RA(int argc, Value *argv, int i) { return i < argc ? val_real(&argv[i]) : 0; }
/* id < nsnd: a sound (all its voices); otherwise one voice */
static int matches(Voice *v, int id) { return v->used && (id < D.nsnd ? v->snd == id : v->id == id); }
F(f_play) { UNUSED; int s = (int)RA(argc, argv, 0); if (getenv("UT_TRACE_SND")) ut_log("play %d %s loop=%d (in %s)", s, s >= 0 && s < D.nsnd ? D.snd[s].name : "?", (int)RA(argc, argv, 2), vm_last_code); if (s < 0 || s >= D.nsnd) { *ret = V_real(-1); return; }
  int k = -1; for (int i = 0; i < MAXV; i++) if (!vo[i].used) { k = i; break; }
  if (k < 0) { k = 0; for (int i = 1; i < MAXV; i++) if (vo[i].id < vo[k].id) k = i; }
  Voice *v = &vo[k]; memset(v, 0, sizeof *v); v->used = 1; v->id = next_id++; v->snd = s; v->loop = (int)RA(argc, argv, 2); v->gain = 1; v->pitch = 1;
  *ret = V_real(v->id); }
F(f_stop) { UNUSED; int id = (int)RA(argc, argv, 0); for (int i = 0; i < MAXV; i++) if (matches(&vo[i], id)) vo[i].used = 0; }
F(f_stop_all) { UNUSED; for (int i = 0; i < MAXV; i++) vo[i].used = 0; }
F(f_is_playing) { UNUSED; int id = (int)RA(argc, argv, 0); for (int i = 0; i < MAXV; i++) if (matches(&vo[i], id)) { *ret = V_real(1); return; } *ret = V_real(0); }
F(f_pause) { UNUSED; int id = (int)RA(argc, argv, 0); for (int i = 0; i < MAXV; i++) if (matches(&vo[i], id)) vo[i].paused = 1; }
F(f_resume) { UNUSED; int id = (int)RA(argc, argv, 0); for (int i = 0; i < MAXV; i++) if (matches(&vo[i], id)) vo[i].paused = 0; }
F(f_pause_all) { UNUSED; all_paused = 1; } F(f_resume_all) { UNUSED; all_paused = 0; }
F(f_gain) { UNUSED; int id = (int)RA(argc, argv, 0); double g = RA(argc, argv, 1), ms = RA(argc, argv, 2);
  for (int i = 0; i < MAXV; i++) if (matches(&vo[i], id)) { Voice *v = &vo[i];
    if (ms <= 0) { v->gain = g; v->gain_rate = 0; } else { v->gain_to = g; v->gain_rate = (g - v->gain) / (ms / 1000.0); } } }
F(f_pitch) { UNUSED; int id = (int)RA(argc, argv, 0); for (int i = 0; i < MAXV; i++) if (matches(&vo[i], id)) vo[i].pitch = RA(argc, argv, 1); }
F(f_get_gain) { UNUSED; int id = (int)RA(argc, argv, 0); for (int i = 0; i < MAXV; i++) if (matches(&vo[i], id)) { *ret = V_real(vo[i].gain); return; } *ret = V_real(0); }
F(f_get_pitch) { UNUSED; int id = (int)RA(argc, argv, 0); for (int i = 0; i < MAXV; i++) if (matches(&vo[i], id)) { *ret = V_real(vo[i].pitch); return; } *ret = V_real(1); }
F(f_get_pos) { UNUSED; int id = (int)RA(argc, argv, 0); for (int i = 0; i < MAXV; i++) if (matches(&vo[i], id)) { *ret = V_real(vo[i].pos); return; } *ret = V_real(0); }
F(f_set_pos) { UNUSED; int id = (int)RA(argc, argv, 0); for (int i = 0; i < MAXV; i++) if (matches(&vo[i], id)) vo[i].pos = RA(argc, argv, 1); }
void fn_audio_register(void) {
  reg("audio_play_sound", f_play); reg("audio_stop_sound", f_stop); reg("audio_stop_all", f_stop_all); reg("audio_is_playing", f_is_playing);
  reg("audio_pause_sound", f_pause); reg("audio_resume_sound", f_resume); reg("audio_pause_all", f_pause_all); reg("audio_resume_all", f_resume_all);
  reg("audio_sound_gain", f_gain); reg("audio_sound_pitch", f_pitch); reg("audio_sound_get_gain", f_get_gain); reg("audio_sound_get_pitch", f_get_pitch);
  reg("audio_sound_get_track_position", f_get_pos); reg("audio_sound_set_track_position", f_set_pos);
}
int ut_audio_playing(char *names, int len) {
  int n = 0, l = 0; if (len) names[0] = 0;
  for (int i = 0; i < MAXV; i++) if (vo[i].used && !vo[i].paused) { n++; if (l < len) l += snprintf(names + l, len - l, "%s%s", l ? "," : "", D.snd[vo[i].snd].name); }
  return n;
}

/* ---- for the app: what plays now, and where each sound's data is ---- */
int ut_voices(UtVoice *out, int max) {
  int n = 0;
  for (int i = 0; i < MAXV && n < max; i++) { Voice *v = &vo[i]; if (!v->used) continue;
    UtVoice *o = &out[n++]; o->id = v->id; o->sound = v->snd; o->gain = (float)(v->gain * D.snd[v->snd].vol); o->pitch = (float)(v->pitch * (D.snd[v->snd].pitch > 0 ? D.snd[v->snd].pitch : 1));
    o->pos = (float)v->pos; o->loop = (uint8_t)v->loop; o->paused = (uint8_t)(v->paused || all_paused); }
  return n;
}
int ut_sound_count(void) { return D.nsnd; }
/* kind: 1 = WAV bytes inside data.win, 2 = OGG bytes inside data.win, 3 = external file next to data.win (name in *file) */
int ut_sound_data(int s, const uint8_t **data, int *len, const char **file, double *length) {
  if (s < 0 || s >= D.nsnd) return 0; Sound *so = &D.snd[s]; *data = NULL; *len = 0; *file = NULL; *length = so->length;
  if ((so->flags & 3) && so->audiofile >= 0 && so->audiofile < D.naudo) { *data = D.audo[so->audiofile]; *len = (int)D.audolen[so->audiofile];
    return (*len >= 4 && !memcmp(*data, "OggS", 4)) ? 2 : 1; }
  *file = so->file; return 3;
}
/* Build 19.1 (Itamar): the console's map / goto (the editor's room pick too) stops the music that is playing, so it doesn't
   go on in a room it doesn't belong to. Music = the game's songs, the .ogg files next to data.win (all 208 mus_* songs
   + 4 long sounds); the short sound effects (inside data.win) and the game's volume are left alone. */
void audio_stop_music(void) {
  for (int i = 0; i < MAXV; i++) { Voice *v = &vo[i]; if (!v->used || v->snd < 0 || v->snd >= D.nsnd) continue;
    const Sound *so = &D.snd[v->snd];
    if (!((so->flags & 3) && so->audiofile >= 0 && so->audiofile < D.naudo)) v->used = 0; }
}
/* quick saves */
void audio_state_write(FILE *f) { fwrite(&next_id, 4, 1, f); fwrite(&all_paused, 4, 1, f); fwrite(vo, sizeof vo, 1, f); }
int audio_state_read(FILE *f) { return fread(&next_id, 4, 1, f) == 1 && fread(&all_paused, 4, 1, f) == 1 && fread(vo, sizeof vo, 1, f) == 1 ? 0 : -1; }
const char *ut_sound_name(int s) { return s >= 0 && s < D.nsnd ? D.snd[s].name : ""; }
