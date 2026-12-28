/* PS Vita options menu: Select+L opens a panel over the frozen game.
 *
 * The host runs it like the save-state browser (guest frozen, pad-driven,
 * presented at 512x448). Video settings go to sm-video.ini through the
 * gesture path; everything else is kept in vita-options.ini. */
#ifdef __vita__

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sm_vita.h"
#include "sm_video.h"
#include "common_rtl.h"
#include "ppu.h"
#include "save_state_slots.h"
#include "snes_osd.h"
#include "snes_overlay_draw.h"
#include "snes_rewind.h"
#include "snes_savestate_menu.h"

extern bool g_vita_vsync_pacing;
extern bool g_vita_perf_log, g_vita_perf_hud;
void snesrecomp_host_request_rewind(void);
void snesrecomp_host_set_rewind(int enabled, int depth, int interval);

#ifndef SM_VITA_BUILD
#define SM_VITA_BUILD "dev"
#endif
#ifndef SM_VITA_RELEASE
#define SM_VITA_RELEASE "0.0.0"
#endif
#define VERSION_TEXT "v" SM_VITA_RELEASE " (" SM_VITA_BUILD ")"
void snesrecomp_log_line(const char *fmt, ...);

#define MENU_W 512
#define MENU_H 448
#define OPEN_GESTURE (SNES_PAD_SELECT | SNES_PAD_L)
/* Rewind on the Vita: a snapshot every 20 frames, 45 deep (15 seconds). */
#define REWIND_DEPTH 45
#define REWIND_INTERVAL 20

typedef struct VitaOptions {
  int scanlines;    /* 0 off, 1 light, 2 strong */
  int colour;       /* 0 original, 1 CRT */
  int brightness;   /* -2 .. +2 */
  int fps;
  int perf_hud;
  int perf_log;
  int pacing_timer;
  int rewind;
  int gestures;
} VitaOptions;

static VitaOptions s_opt = { 0, 0, 0, 0, 0, 0, 0, 0, 1 };
static const char *const kOptionsFile = SNESRECOMP_VITA_DATA_DIR "vita-options.ini";

static bool s_open;
static bool s_dirty = true;        /* the panel needs redrawing */
static bool s_quick_exists;        /* checked on open and after a save */
static int s_sel;
static uint32_t s_prev, s_held_dir, s_held_since, s_last_repeat;
static uint32_t s_panel[MENU_W * MENU_H];
static char s_status[64];

enum {
  ROW_QUICK_SAVE, ROW_QUICK_LOAD, ROW_REWIND_OPEN,
  ROW_WIDESCREEN, ROW_SCALING, ROW_SCANLINES, ROW_COLOUR, ROW_BRIGHTNESS, ROW_HUD,
  ROW_FPS, ROW_PERF_HUD, ROW_PERF_LOG, ROW_PACING, ROW_REWIND, ROW_ENERGY, ROW_TOUCH,
  ROW_CLOSE, ROW_COUNT
};

static const char *const kLabels[ROW_COUNT] = {
  "QUICK SAVE", "QUICK LOAD", "REWIND", "WIDESCREEN", "SCALING", "SCANLINES",
  "COLOUR", "BRIGHTNESS", "HUD", "FPS", "PERF HUD", "PERF LOG", "PACING",
  "REWIND REC", "INF ENERGY", "TOUCH", "CLOSE"
};

static const char *const kHelp[ROW_COUNT] = {
  "SAVE A STATE TO THE QUICK SLOT",
  "LOAD THE QUICK SLOT",
  "SCRUB BACK UP TO 15 SECONDS (NEEDS REWIND REC)",
  "16:9 SHOWS MORE OF EACH ROOM",
  "FILL / INTEGER 2X / INTEGER FULL WIDTH / SHARP",
  "CRT LINES FOR THE INTEGER MODES ONLY",
  "CRT: SNES TV GAMMA, DARK DETAIL KEPT FOR OLED",
  "RAISE IT TO OFFSET SCANLINES",
  "ENERGY AND MAP AT THE SCREEN EDGES OR CENTRED",
  "FRAMES PER SECOND, TOP LEFT",
  "G GAME S SOUND D DRAW MS/FRAME, SLOW FRAMES, CRACKLES",
  "TIMING LINES IN LOG.TXT EVERY 5 SECONDS",
  "VSYNC IS SMOOTHEST; TIMER RUNS AT THE SNES RATE",
  "KEEPS SNAPSHOTS FOR REWIND; COSTS SOME SPEED",
  "KEEPS SAMUS AT FULL ENERGY",
  "FRONT-SCREEN DOUBLE-TAP SHORTCUTS",
  "BACK TO THE GAME",
};

static const char *Value(int row, char *buf, size_t cap, bool *dim);

/* ── Options file ─────────────────────────────────────────────────────── */

static void OptionsSave(void) {
  FILE *f = fopen(kOptionsFile, "w");
  if (!f) {
    fprintf(stderr, "[vita] could not write %s\n", kOptionsFile);
    return;
  }
  fprintf(f, "Scanlines=%d\nColour=%d\nBrightness=%d\nFps=%d\nPerfHud=%d\nPerfLog=%d\n"
             "PacingTimer=%d\nRewind=%d\nGestures=%d\n",
          s_opt.scanlines, s_opt.colour, s_opt.brightness, s_opt.fps, s_opt.perf_hud,
          s_opt.perf_log, s_opt.pacing_timer, s_opt.rewind, s_opt.gestures);
  fclose(f);
}

static int Clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void OptionsLoad(void) {
  FILE *f = fopen(kOptionsFile, "r");
  if (!f) return;
  char line[96];
  while (fgets(line, sizeof(line), f)) {
    char *eq = strchr(line, '=');
    if (!eq) continue;
    *eq = '\0';
    int v = atoi(eq + 1);
    if (!strcmp(line, "Scanlines")) s_opt.scanlines = Clamp(v, 0, 2);
    else if (!strcmp(line, "Colour")) s_opt.colour = Clamp(v, 0, 1);
    else if (!strcmp(line, "Brightness")) s_opt.brightness = Clamp(v, -2, 2);
    else if (!strcmp(line, "Fps")) s_opt.fps = v != 0;
    else if (!strcmp(line, "PerfHud")) s_opt.perf_hud = v != 0;
    else if (!strcmp(line, "PerfLog")) s_opt.perf_log = v != 0;
    else if (!strcmp(line, "PacingTimer")) s_opt.pacing_timer = v != 0;
    else if (!strcmp(line, "Rewind")) s_opt.rewind = v != 0;
    else if (!strcmp(line, "Gestures")) s_opt.gestures = v != 0;
  }
  fclose(f);
}

/* ── Applying ─────────────────────────────────────────────────────────── */

/* SNES TV gamma (bsnes' colour-emulation ramp, 5-bit in), with a toe that
 * keeps the darkest steps visible on the Vita 1000's OLED, then the
 * brightness gain. */
static void ApplyColour(void) {
  static const uint8_t kRamp[32] = {
    0x00, 0x01, 0x03, 0x06, 0x0a, 0x0f, 0x15, 0x1c, 0x24, 0x2d, 0x37, 0x42, 0x4e, 0x5b, 0x69, 0x78,
    0x88, 0x90, 0x98, 0xa0, 0xa8, 0xb0, 0xb8, 0xc0, 0xc8, 0xd0, 0xd8, 0xe0, 0xe8, 0xf0, 0xf8, 0xff,
  };
  static const int kGain[5] = { 80, 90, 100, 110, 120 };
  if (!s_opt.colour && !s_opt.brightness) {
    ppu_set_output_curve(NULL);
    return;
  }
  uint8_t curve[256];
  const int gain = kGain[s_opt.brightness + 2];
  for (int v = 0; v < 256; ++v) {
    int out = v;
    if (s_opt.colour) {
      int x = v * 31;   /* position on the ramp, in 1/255 steps */
      int i = x / 255, frac = x % 255;
      int r = i < 31 ? (kRamp[i] * (255 - frac) + kRamp[i + 1] * frac) / 255 : kRamp[31];
      int toe = v * 3 / 5;
      out = r > toe ? r : toe;
    }
    out = out * gain / 100;
    curve[v] = (uint8_t)(out > 255 ? 255 : out);
  }
  ppu_set_output_curve(curve);
}

static void ApplyRuntime(void) {
  ApplyColour();
  snes_osd_set_fps_visible(s_opt.fps);
  g_vita_perf_hud = s_opt.perf_hud != 0;
  g_vita_perf_log = s_opt.perf_log != 0;
  g_vita_vsync_pacing = !s_opt.pacing_timer;
  SmVita_SetGesturesEnabled(s_opt.gestures != 0);
}

/* For the host's slow-frame lines. */
int snesrecomp_game_state_code(void) { return g_ram[0x998]; }

/* Version on the title and file-select screens (game states 0-2), unless
 * the performance readout is using that corner. */
void SmVitaMenu_FrameHook(unsigned game_state) {
  static bool shown;
  static unsigned refresh;
  const bool want = game_state <= 2 && !g_vita_perf_hud;
  if (want && (!shown || ++refresh % 120 == 0)) {
    snes_osd_set_extra(VERSION_TEXT);
    shown = true;
  } else if (!want && shown) {
    if (!g_vita_perf_hud) snes_osd_set_extra(NULL);
    shown = false;
  }
}

int snesrecomp_vita_scanlines(void) {
  static const int kAlpha[3] = { 0, 64, 112 };
  return kAlpha[s_opt.scanlines];
}

void SmVitaMenu_FirstFrame(void) {
  /* The profile and pacing_timer files still work as before. */
  if (g_vita_perf_log) s_opt.perf_log = 1;
  if (!g_vita_vsync_pacing) s_opt.pacing_timer = 1;
  OptionsLoad();
  if (g_vita_perf_log) s_opt.perf_log = 1;
  ApplyRuntime();
  if (s_opt.rewind) snesrecomp_host_set_rewind(1, REWIND_DEPTH, REWIND_INTERVAL);
  fprintf(stderr, "[vita] options: scanlines=%d colour=%d brightness=%d rewind=%d perf_hud=%d\n",
          s_opt.scanlines, s_opt.colour, s_opt.brightness, s_opt.rewind, s_opt.perf_hud);
}

/* ── Actions ──────────────────────────────────────────────────────────── */

static bool QuickSlotExists(void) {
  char path[512];
  RtlSaveSlotPath(SNES_SAVESTATE_QUICK_SLOT, path, sizeof(path));
  FILE *f = fopen(path, "rb");
  if (f) fclose(f);
  return f != NULL;
}

static void Close(void) { s_open = false; }

static void Activate(int row) {
  switch (row) {
  case ROW_QUICK_SAVE:
    RtlSaveLoad(kSaveLoad_Save, SNES_SAVESTATE_QUICK_SLOT);
    s_quick_exists = true;
    snes_savestate_menu_note_slot_saved(SNES_SAVESTATE_QUICK_SLOT);
    snes_osd_push("Quick state saved", 1500);
    Close();
    break;
  case ROW_QUICK_LOAD:
    if (!s_quick_exists) {
      snprintf(s_status, sizeof(s_status), "THE QUICK SLOT IS EMPTY");
      break;
    }
    RtlSaveLoad(kSaveLoad_Load, SNES_SAVESTATE_QUICK_SLOT);
    snes_osd_push("Quick state loaded", 1500);
    Close();
    break;
  case ROW_REWIND_OPEN:
    if (!s_opt.rewind) {
      snprintf(s_status, sizeof(s_status), "TURN ON REWIND REC FIRST");
      break;
    }
    snesrecomp_host_request_rewind();
    Close();
    break;
  case ROW_CLOSE:
    Close();
    break;
  default:
    break;
  }
}

/* Left/Right (dir -1/+1), or A (dir 0: one step forward, wrapping). */
static void Change(int row, int dir) {
  int ws, scale, hud;
  SmVita_CurrentVideo(&ws, &scale, &hud);
  switch (row) {
  case ROW_WIDESCREEN: SmVita_RequestVideo(!ws, -1, -1); return;
  case ROW_SCALING:
    SmVita_RequestVideo(-1, (scale + (dir ? dir : 1) + SM_VSCALE_COUNT) % SM_VSCALE_COUNT, -1);
    return;
  case ROW_HUD: SmVita_RequestVideo(-1, -1, !hud); return;
  case ROW_ENERGY: SmVita_RequestInfiniteEnergyToggle(); return;
  case ROW_SCANLINES: s_opt.scanlines = (s_opt.scanlines + (dir ? dir : 1) + 3) % 3; break;
  case ROW_COLOUR: s_opt.colour ^= 1; break;
  case ROW_BRIGHTNESS:
    s_opt.brightness = dir ? Clamp(s_opt.brightness + dir, -2, 2)
                           : (s_opt.brightness + 3) % 5 - 2;
    break;
  case ROW_FPS: s_opt.fps ^= 1; break;
  case ROW_PERF_HUD: s_opt.perf_hud ^= 1; break;
  case ROW_PERF_LOG: s_opt.perf_log ^= 1; break;
  case ROW_PACING: s_opt.pacing_timer ^= 1; break;
  case ROW_REWIND:
    s_opt.rewind ^= 1;
    snesrecomp_host_set_rewind(s_opt.rewind, REWIND_DEPTH, REWIND_INTERVAL);
    break;
  case ROW_TOUCH: s_opt.gestures ^= 1; break;
  default: return;
  }
  ApplyRuntime();
  OptionsSave();
  {
    char buf[16];
    bool dim;
    snesrecomp_log_line("[vita] option %s: %s\n", kLabels[row], Value(row, buf, sizeof(buf), &dim));
  }
}

static bool IsAction(int row) {
  return row == ROW_QUICK_SAVE || row == ROW_QUICK_LOAD || row == ROW_REWIND_OPEN ||
         row == ROW_CLOSE;
}

/* ── Host interface ───────────────────────────────────────────────────── */

int snesrecomp_game_menu_poll_open(uint32_t inputs) {
  uint32_t prev = s_prev;
  s_prev = inputs;
  if (s_open || (inputs & OPEN_GESTURE) != OPEN_GESTURE ||
      (prev & OPEN_GESTURE) == OPEN_GESTURE)
    return 0;
  s_open = true;
  s_status[0] = '\0';
  s_held_dir = 0;
  s_quick_exists = QuickSlotExists();
  s_dirty = true;
  return 1;
}

int snesrecomp_game_menu_is_open(void) { return s_open; }

void snesrecomp_game_menu_close(void) { s_open = false; }

void snesrecomp_game_menu_poll_nav(uint32_t inputs, uint32_t now) {
  const uint32_t pressed = inputs & ~s_prev;
  s_prev = inputs;
  if (!s_open) return;
  /* The opening chord again, Start, or B closes. */
  if ((inputs & OPEN_GESTURE) == OPEN_GESTURE && (pressed & OPEN_GESTURE)) { Close(); return; }
  if (pressed & (SNES_PAD_B | SNES_PAD_START)) { Close(); return; }

  uint32_t dir = inputs & (SNES_PAD_UP | SNES_PAD_DOWN | SNES_PAD_LEFT | SNES_PAD_RIGHT);
  uint32_t step = pressed & dir;
  if (dir && dir == s_held_dir) {
    if (now - s_held_since >= SNES_OVL_REPEAT_DELAY &&
        now - s_last_repeat >= SNES_OVL_REPEAT_RATE) {
      step = dir;
      s_last_repeat = now;
    }
  } else {
    s_held_dir = dir;
    s_held_since = s_last_repeat = now;
  }
  if (step & SNES_PAD_UP) s_sel = (s_sel + ROW_COUNT - 1) % ROW_COUNT;
  if (step & SNES_PAD_DOWN) s_sel = (s_sel + 1) % ROW_COUNT;
  if (step & (SNES_PAD_UP | SNES_PAD_DOWN)) s_status[0] = '\0';
  if (!IsAction(s_sel)) {
    if (step & SNES_PAD_LEFT) Change(s_sel, -1);
    if (step & SNES_PAD_RIGHT) Change(s_sel, +1);
  }
  if (pressed & SNES_PAD_A) {
    if (IsAction(s_sel)) Activate(s_sel);
    else Change(s_sel, 0);
  }
  if (step || (pressed & SNES_PAD_A)) s_dirty = true;
}

/* ── Drawing ──────────────────────────────────────────────────────────── */

static const char *OnOff(int v) { return v ? "ON" : "OFF"; }

static const char *Value(int row, char *buf, size_t cap, bool *dim) {
  int ws, scale, hud;
  SmVita_CurrentVideo(&ws, &scale, &hud);
  static const char *const kScale[SM_VSCALE_COUNT] = { "FILL", "INTEGER", "INT WIDE", "SHARP" };
  static const char *const kScan[3] = { "OFF", "LIGHT", "STRONG" };
  *dim = false;
  switch (row) {
  case ROW_QUICK_LOAD: return s_quick_exists ? "" : "EMPTY";
  case ROW_REWIND_OPEN: return s_opt.rewind ? "" : "OFF";
  case ROW_WIDESCREEN: return ws ? "16:9" : "OFF";
  case ROW_SCALING: return kScale[scale % SM_VSCALE_COUNT];
  case ROW_SCANLINES:
    *dim = scale != SM_VSCALE_INTEGER && scale != SM_VSCALE_INTEGER_WIDE;
    return kScan[s_opt.scanlines];
  case ROW_COLOUR: return s_opt.colour ? "CRT" : "ORIGINAL";
  case ROW_BRIGHTNESS:
    snprintf(buf, cap, "%d%%", 100 + 10 * s_opt.brightness);
    return buf;
  case ROW_HUD: return hud ? "EDGES" : "CENTRED";
  case ROW_FPS: return OnOff(s_opt.fps);
  case ROW_PERF_HUD: return OnOff(s_opt.perf_hud);
  case ROW_PERF_LOG: return OnOff(s_opt.perf_log);
  case ROW_PACING: return s_opt.pacing_timer ? "TIMER" : "VSYNC";
  case ROW_REWIND: return OnOff(s_opt.rewind);
  case ROW_ENERGY: return OnOff(SmVita_InfiniteEnergy());
  case ROW_TOUCH: return OnOff(s_opt.gestures);
  default: return "";
  }
}

/* PlayStation face-button glyphs in their usual colours: the menu reads the
 * Vita's own buttons (Circle = SNES A, Cross = SNES B). */
enum { GLYPH_CIRCLE, GLYPH_CROSS };
static void DrawPsButton(int x, int y, int glyph) {
  const uint32_t kRing = 0xFF3A4352u, kFace = 0xFF171B25u;
  snes_ovl_fill_disc(s_panel, MENU_W, MENU_H, x + 9, y + 9, 9, kRing);
  snes_ovl_fill_disc(s_panel, MENU_W, MENU_H, x + 9, y + 9, 8, kFace);
  if (glyph == GLYPH_CIRCLE) {
    snes_ovl_fill_disc(s_panel, MENU_W, MENU_H, x + 9, y + 9, 5, 0xFFFF6B6Bu);
    snes_ovl_fill_disc(s_panel, MENU_W, MENU_H, x + 9, y + 9, 3, kFace);
  } else {
    for (int i = -4; i <= 4; ++i)
      for (int t = 0; t < 2; ++t) {
        snes_ovl_fill_rect(s_panel, MENU_W, MENU_H, x + 9 + i, y + 9 + i - 1 + t, 1, 1, 0xFF7CB2F0u);
        snes_ovl_fill_rect(s_panel, MENU_W, MENU_H, x + 9 + i, y + 9 - i - 1 + t, 1, 1, 0xFF7CB2F0u);
      }
  }
}

static void Render(void) {
  const uint32_t kBg = 0xF00F1118u, kBar = 0xFF171B25u, kText = 0xFFE2E5EBu;
  const uint32_t kAccent = 0xFFFFD24Du, kMuted = 0xFF7F8796u;
  for (int i = 0; i < MENU_W * MENU_H; ++i) s_panel[i] = kBg;
  snes_ovl_fill_rect(s_panel, MENU_W, MENU_H, 0, 0, MENU_W, 36, kBar);
  snes_ovl_draw_text(s_panel, MENU_W, MENU_H, 16, 10, "OPTIONS", kAccent, 2);
  snes_ovl_draw_text(s_panel, MENU_W, MENU_H, 360, 8, "SELECT+L MENU", kMuted, 1);
  {
    char version[32];   /* the panel font has capitals only */
    snprintf(version, sizeof(version), "%s", VERSION_TEXT);
    for (char *c = version; *c; ++c)
      if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');
    snes_ovl_draw_text(s_panel, MENU_W, MENU_H, 360, 20, version, kMuted, 1);
  }

  const int top = 42, row_h = 20;
  for (int r = 0; r < ROW_COUNT; ++r) {
    int y = top + r * row_h;
    bool sel = r == s_sel, dim;
    char buf[16];
    if (sel) snes_ovl_fill_rect(s_panel, MENU_W, MENU_H, 8, y - 2, MENU_W - 16, row_h, 0xFF2B2830u);
    if (r == ROW_WIDESCREEN || r == ROW_FPS || r == ROW_CLOSE)
      snes_ovl_fill_rect(s_panel, MENU_W, MENU_H, 16, y - 3, MENU_W - 32, 1, 0xFF303746u);
    snes_ovl_draw_text(s_panel, MENU_W, MENU_H, 20, y, kLabels[r], sel ? kAccent : kText, 2);
    const char *v = Value(r, buf, sizeof(buf), &dim);
    if (v[0]) {
      uint32_t col = dim ? kMuted : sel ? 0xFFFFFFFFu : 0xFFB2B8C2u;
      if (!IsAction(r)) {
        snes_ovl_draw_text(s_panel, MENU_W, MENU_H, 276, y, "<", sel ? kAccent : 0xFF404858u, 2);
        snes_ovl_draw_text(s_panel, MENU_W, MENU_H, 476, y, ">", sel ? kAccent : 0xFF404858u, 2);
      }
      snes_ovl_draw_text(s_panel, MENU_W, MENU_H, 300, y, v, col, 2);
    }
  }
  snes_ovl_fill_rect(s_panel, MENU_W, MENU_H, 0, MENU_H - 44, MENU_W, 44, kBar);
  snes_ovl_draw_text(s_panel, MENU_W, MENU_H, 16, MENU_H - 38,
                     s_status[0] ? s_status : kHelp[s_sel], s_status[0] ? kAccent : kText, 1);
  DrawPsButton(16, MENU_H - 24, GLYPH_CIRCLE);
  snes_ovl_draw_text(s_panel, MENU_W, MENU_H, 40, MENU_H - 20, "CHANGE", kText, 1);
  DrawPsButton(104, MENU_H - 24, GLYPH_CROSS);
  snes_ovl_draw_text(s_panel, MENU_W, MENU_H, 128, MENU_H - 20, "CLOSE", kText, 1);
  snes_ovl_draw_text(s_panel, MENU_W, MENU_H, 184, MENU_H - 20, "D-PAD MOVE/CHANGE  START CLOSE",
                     kMuted, 1);
}

int snesrecomp_game_menu_image(const uint32_t **px, int *w, int *h) {
  if (!s_open) return 0;
  if (s_dirty) {
    Render();
    s_dirty = false;
  }
  *px = s_panel;
  *w = MENU_W;
  *h = MENU_H;
  return 1;
}

#endif /* __vita__ */
