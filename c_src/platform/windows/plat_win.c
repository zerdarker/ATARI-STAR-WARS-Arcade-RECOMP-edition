/* plat_win.c - Star Wars: the Windows backend (platform/sw_platform.h).
 *
 * Adapted from the Tempest port's plat_win.c.  Win32 + OpenGL 3.3 on the
 * framework files in this directory: raw input (key[] buffer, mouse mickeys),
 * the XAudio2 mixer's stream voice, the shader beam renderer, DirectInput
 * joystick, DPI-aware window with ALT+ENTER borderless fullscreen, ini config.
 *
 * Star Wars differences from the Tempest backend:
 *  - the monitor is a 4:3 tube in landscape; the vector generator's window
 *    (x 0..250, y 0..280, y down) fills it;
 *  - 3-bit colour and an 8-bit brightness per vector;
 *  - one picture per display list the vector generator draws (a VGGO), swapped
 *    at once (vsync = 0) or on the display's refresh;
 *  - the flight yoke: mouse (it moves the yoke, which stays where it is put),
 *    arrow keys (spring back to centre), or a joystick's two axes;
 *  - four POKEYs and a speech chip in one mono stream;
 *  - files next to the exe, named after it: <exe>.ini, <exe>.log, and
 *    starwars.nv;
 *  - verification options (--script, --shot, --hidden, --turbo, --stats).
 *
 * The same file serves the C port (c_src, sw_win.exe) and the emulator twin
 * (emu_src, sw_emu.exe); each has its own copy.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../sw_platform.h"
#include "framework.h"     /* Windows.h, glew, log */
#include "sys_gl.h"
#include "rawinput.h"
#include "joystick.h"
#include "mixer.h"
#include "vector_draw.h"
#include "mat4.h"
#include "ini.h"
#include "colordefs.h"
#include "miniz.h"
#include "vr.h"
#include "vr_hands.h"
#include "vr_sound.h"
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

/* The Trilogy build (one exe for Star Wars, ESB and the selection page)
 * picks the machine at launch with --game; the C port alone is Star Wars. */
static int game_esb;
static const char *app_name = "Star Wars";
#define APP_NAME app_name

#ifdef TRILOGY
int  esb_app_init(const sw_app_opts *o);
void esb_app_run(double now_ms);
int  esb_app_frame(double now_ms);
void esb_app_exit(void);
void esb_app_get_stats(sw_app_stats *s);
const char *esb_app_error(void);
const char *esb_app_name(void);
int  selector_main(HINSTANCE hInstance, const char *test_dir);

static int  app_init(const sw_app_opts *o) { return game_esb ? esb_app_init(o) : sw_app_init(o); }
static void app_run(double now_ms) { if (game_esb) esb_app_run(now_ms); else sw_app_run(now_ms); }
static int  app_frame(double now_ms) { return game_esb ? esb_app_frame(now_ms) : sw_app_frame(now_ms); }
static void app_exit(void) { if (game_esb) esb_app_exit(); else sw_app_exit(); }
static void app_get_stats(sw_app_stats *s) { if (game_esb) esb_app_get_stats(s); else sw_app_get_stats(s); }
static const char *app_error(void) { return game_esb ? esb_app_error() : sw_app_error(); }
static const char *app_name_of(void) { return game_esb ? esb_app_name() : sw_app_name(); }
#define sw_app_init      app_init
#define sw_app_run       app_run
#define sw_app_exit      app_exit
#define sw_app_get_stats app_get_stats
#define sw_app_error     app_error
#define sw_app_name      app_name_of
#endif

#define KEY_HELP "mouse/arrows/stick = yoke, LMB/Ctrl + RMB/Alt = triggers, Space/Shift = thumbs (any fires, " \
                 "and starts), 5/6 coin, 7 aux coin, F2 self test, F1 diag, F4 sound test, F8 mouse capture, Esc quit"

/* ------------------------------------------------------------------ */
/* files next to the exe                                               */
/* ------------------------------------------------------------------ */

static char exe_dir[MAX_PATH];
static char path_ini[MAX_PATH], path_log[MAX_PATH], path_nv[MAX_PATH], path_roms[MAX_PATH];

static void resolve_paths(void)
{
    char *slash;
    DWORD n = GetModuleFileNameA(NULL, exe_dir, (DWORD)sizeof exe_dir);
    if (n == 0 || n >= sizeof exe_dir) exe_dir[0] = '\0';
    char stem[64] = "sw_win";
    slash = strrchr(exe_dir, '\\');
    if (slash) {
        char *dot;
        snprintf(stem, sizeof stem, "%s", slash + 1);
        dot = strrchr(stem, '.');
        if (dot) *dot = '\0';
        slash[1] = '\0';
    } else exe_dir[0] = '\0';
#ifdef TRILOGY
    snprintf(stem, sizeof stem, "%s", game_esb ? "esb" : "starwars");   /* one exe, a file set per game */
#endif
#ifdef TRILOGY
    snprintf(path_ini, sizeof path_ini, "%s%s%s.ini", exe_dir, stem, vr_wanted() ? "_vr" : "");   /* the headset has its own picture settings */
#else
    snprintf(path_ini, sizeof path_ini, "%s%s.ini", exe_dir, stem);
#endif
    snprintf(path_log, sizeof path_log, "%s%s%s.log", exe_dir, stem, vr_wanted() ? "_vr" : "");        /* a flat game does not wipe it */
    snprintf(path_nv,  sizeof path_nv,  "%s%s.nv", exe_dir, game_esb ? "esb" : "starwars");
}

/* ------------------------------------------------------------------ */
/* command line                                                        */
/* ------------------------------------------------------------------ */

#define MAX_SHOTS 16
typedef struct { unsigned long pass; int by_picture; char path[MAX_PATH]; } shot_req;   /* --shot N: at pass N; --shot pN: at picture N */

static shot_req shots[MAX_SHOTS];
static int      n_shots, shots_done;
static int      shot_w = 960, shot_h = 720;
static int      turbo;                  /* no pacing, no audio, hidden window */
static int      hidden_mode;            /* real clock, window never shown, audio muted */
static double   quit_after_ms;
static unsigned long quit_after_passes;
static int      no_nvram;
static char     nv_override[MAX_PATH], script_path[MAX_PATH], stats_path[MAX_PATH], romdir_cli[MAX_PATH];
static int      rev_cli = 2;
static int      test_cli;

/* ------------------------------------------------------------------ */
/* option switches                                                     */
/* ------------------------------------------------------------------ */
/* [dips] dsw0 / dsw1: the two banks raw, as $4340 and $4360 read them
 * (MAME's starwars DSW0 / DSW1).  Defaults = the oracle's: $84 (6 shields,
 * moderate, no bonus shields, attract music on, normal) and $02 (1 coin 1
 * credit).  The option page of the self test (F2 in the attract mode, then 7)
 * sets most of what a player wants and keeps it in the NOVRAM. */
static uint8_t dsw0 = 0x84, dsw1 = 0x02;
uint8_t plat_dsw0(void) { return dsw0; }
uint8_t plat_dsw1(void) { return dsw1; }

/* ------------------------------------------------------------------ */
/* geometry: the vector generator's window -> the 4:3 picture          */
/* ------------------------------------------------------------------ */
#define AVG_W      250.0f
#define AVG_H      280.0f
#define PIC_HH     300.0f                      /* picture half-height, units */
int plat_wide = 1;                             /* 1 = 16:9 widescreen, 0 = the 4:3 tube; the games read it too */
#define PIC_HW     (PIC_HH * (plat_wide ? 16.0f / 9.0f : 4.0f / 3.0f))
/* 16:9 window in AVG units: the 4:3 tube spans x 0..250 (centre 125); the wide
 * window keeps that centre and scale and shows 16/9 / (4/3) = 4/3 more width. */
#define AVG_CX     (AVG_W * 0.5f)
#define AVG_HWX    (plat_wide ? AVG_CX * (16.0f / 9.0f) / (4.0f / 3.0f) : AVG_CX)
#define AVG_XMIN   (AVG_CX - AVG_HWX)
#define AVG_XMAX   (AVG_CX + AVG_HWX)

static void xform_point(float x, float y, float *px, float *py)
{
    *px = (x - AVG_CX) / AVG_HWX * PIC_HW;
    *py = (1.0f - y / AVG_H * 2.0f) * PIC_HH;
}

/* Liang-Barsky against the tube window; 0 = nothing visible. */
static int clip_seg(float *x0, float *y0, float *x1, float *y1)
{
    float t0 = 0.0f, t1 = 1.0f;
    float dx = *x1 - *x0, dy = *y1 - *y0;
    float p[4], q[4];
    int i;
    p[0] = -dx; q[0] = *x0 - AVG_XMIN;
    p[1] =  dx; q[1] = AVG_XMAX - *x0;
    p[2] = -dy; q[2] = *y0;
    p[3] =  dy; q[3] = AVG_H - *y0;
    for (i = 0; i < 4; i++) {
        if (p[i] == 0.0f) {
            if (q[i] < 0.0f) return 0;
        } else {
            float t = q[i] / p[i];
            if (p[i] < 0.0f) { if (t > t1) return 0; if (t > t0) t0 = t; }
            else             { if (t < t0) return 0; if (t < t1) t1 = t; }
        }
    }
    if (t1 < 1.0f) { *x1 = *x0 + t1 * dx; *y1 = *y0 + t1 * dy; }
    if (t0 > 0.0f) { *x0 = *x0 + t0 * dx; *y0 = *y0 + t0 * dy; }
    return 1;
}

/* ---- frame store: the newest complete picture is what every present draws;
 * with [vector] phosphor_ms > 0 older ones are replayed under it ---------- */
#define PH_FRAMES  6
#define PH_SEGS    16384
#define PH_FLOOR   0.02

typedef struct { float x0, y0, x1, y1; rgb_t rgb; int intensity; } ph_seg;
typedef struct { ph_seg *seg; int n; double t; int used; } ph_frame;

static ph_frame ph_buf[PH_FRAMES];
static int      ph_cur;
static int      ph_fill = -1;
static double   ph_tau;
static unsigned long seg_total, seg_clipped;

/* ------------------------------------------------------------------ */
/* window                                                              */
/* ------------------------------------------------------------------ */

static HWND hWnd;
static int  g_quit;

int SCREEN_W = 960;
int SCREEN_H = 720;
int DESIGN_W = 1280;                           /* 16:9 widescreen; 960 in 4:3 (set_wide) */
int DESIGN_H = 720;

HWND win_get_window(void) { return hWnd; }
void plat_set_window(HWND h) { hWnd = h; }           /* the selection page's own window */

static void msg_box(const char *title, const char *message)
{
    LOG_ERROR("%s: %s", title, message);
    if (turbo || hidden_mode) return;
    MessageBoxA(NULL, message, title, MB_ICONEXCLAMATION | MB_OK);
}

static void set_window_title(const char *title) { SetWindowTextA(hWnd, title); }

#ifndef DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
#define DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 ((DPI_AWARENESS_CONTEXT)-4)
#endif
#ifndef USER_DEFAULT_SCREEN_DPI
#define USER_DEFAULT_SCREEN_DPI 96
#endif
#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

static void enable_dpi_awareness(void)
{
    typedef BOOL(WINAPI *SetProcessDpiAwarenessContext_t)(DPI_AWARENESS_CONTEXT);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        SetProcessDpiAwarenessContext_t set_ctx = (SetProcessDpiAwarenessContext_t)
            GetProcAddress(user32, "SetProcessDpiAwarenessContext");
        if (set_ctx && set_ctx(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
            return;
    }
    SetProcessDPIAware();
}

static UINT window_dpi(HWND hwnd)
{
    typedef UINT(WINAPI *GetDpiForWindow_t)(HWND);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    UINT dpi = 0;
    if (user32) {
        GetDpiForWindow_t get_dpi = (GetDpiForWindow_t)GetProcAddress(user32, "GetDpiForWindow");
        if (get_dpi) dpi = get_dpi(hwnd);
    }
    return dpi ? dpi : USER_DEFAULT_SCREEN_DPI;
}

/* The 4:3 design size at the window's DPI, shrunk (keeping 4:3) to fit 90% of
 * the monitor's work area. */
static void size_window_for_dpi(HWND hwnd, UINT dpi, DWORD style)
{
    MONITORINFO mi;
    RECT wr;
    int cw = MulDiv(DESIGN_W, (int)dpi, USER_DEFAULT_SCREEN_DPI);
    int ch = MulDiv(DESIGN_H, (int)dpi, USER_DEFAULT_SCREEN_DPI);

    memset(&mi, 0, sizeof mi);
    mi.cbSize = sizeof mi;
    if (GetMonitorInfo(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi)) {
        int avail_h = (mi.rcWork.bottom - mi.rcWork.top) * 9 / 10 - 40;
        int avail_w = (mi.rcWork.right - mi.rcWork.left) * 9 / 10;
        if (avail_h > 200 && ch > avail_h) { ch = avail_h; cw = ch * 4 / 3; }
        if (avail_w > 200 && cw > avail_w) { cw = avail_w; ch = cw * 3 / 4; }
    }
    wr.left = 0; wr.top = 0; wr.right = cw; wr.bottom = ch;
    AdjustWindowRect(&wr, style, FALSE);
    SetWindowPos(hwnd, NULL, 0, 0, wr.right - wr.left, wr.bottom - wr.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

/* ---- borderless fullscreen, ALT+ENTER ---- */
static int      is_fullscreen;
static RECT     windowed_rect;
static LONG_PTR windowed_style, windowed_exstyle;

int IsFullscreen(void) { return is_fullscreen; }

/* Windows refuses SetForegroundWindow to a process that is not the foreground one (e.g. the game
 * started from the selection screen, or the style change of ToggleFullscreen), so the window stayed
 * visible but unfocused: keys (coins) were ignored until a click. Borrowing the foreground thread's
 * input queue lifts the restriction. */
static void grab_focus(void)
{
    HWND fg = GetForegroundWindow();
    DWORD me = GetCurrentThreadId();
    DWORD ft = fg ? GetWindowThreadProcessId(fg, NULL) : 0;
    if (ft && ft != me) AttachThreadInput(me, ft, TRUE);
    SetForegroundWindow(hWnd);
    SetFocus(hWnd);
    if (ft && ft != me) AttachThreadInput(me, ft, FALSE);
}

void ToggleFullscreen(void)
{
    if (is_fullscreen) {
        SetWindowLongPtr(hWnd, GWL_STYLE, windowed_style);
        SetWindowLongPtr(hWnd, GWL_EXSTYLE, windowed_exstyle);
        SetWindowPos(hWnd, HWND_NOTOPMOST, windowed_rect.left, windowed_rect.top,
                     windowed_rect.right - windowed_rect.left, windowed_rect.bottom - windowed_rect.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        is_fullscreen = 0;
    } else {
        MONITORINFO mi = { sizeof(mi) };
        GetMonitorInfo(MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST), &mi);
        GetWindowRect(hWnd, &windowed_rect);
        windowed_style = GetWindowLongPtr(hWnd, GWL_STYLE);
        windowed_exstyle = GetWindowLongPtr(hWnd, GWL_EXSTYLE);
        SetWindowLongPtr(hWnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowLongPtr(hWnd, GWL_EXSTYLE, WS_EX_APPWINDOW | WS_EX_TOPMOST);
        SetWindowPos(hWnd, HWND_TOPMOST, mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top + 1,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);   /* shortcut: +1 px so Windows/the GPU driver don't promote it to exclusive fullscreen (OBS window capture, Alt+Tab); drop if it ever shows a seam */
        is_fullscreen = 1;
    }
    grab_focus();
}

/* ---- beam width: [vector] linewidth = pixels at the default 960-wide window,
 * scaling with the picture; line_smoothing = the AA feather in pixels ---- */
static float beam_px = 2.0f;
static float beam_feather_px = 1.0f;
static float beam_proj[16];

static void update_beam_width_for(double vw)
{
    double span = (double)PIC_HW * 2.0, feather_du, core_px;
    if (vw < 1.0) vw = 1.0;
    feather_du = beam_feather_px * span / vw;
    beam_set_smoothing((float)feather_du);
    core_px = beam_px - beam_feather_px;
    if (core_px < 0.0) core_px = 0.0;
    beam_set_linewidth((float)(core_px * span / (double)DESIGN_W + feather_du));
}

static void update_beam_width(void)
{
    double vw = (double)SCREEN_W;
    if ((double)SCREEN_H * DESIGN_W < vw * DESIGN_H)
        vw = (double)SCREEN_H * DESIGN_W / (double)DESIGN_H;
    update_beam_width_for(vw);
}

/* 16:9 <-> 4:3, live: the picture here, the game's own edges in its code. */
static void set_wide(int w)
{
    plat_wide = w != 0;
    DESIGN_W = plat_wide ? 1280 : 960;
    ViewOrthoScaled(SCREEN_W, SCREEN_H, DESIGN_W, DESIGN_H);
    update_beam_width();
    mat4_ortho(beam_proj, -PIC_HW, PIC_HW, -PIC_HH, PIC_HH, -1.0f, 1.0f);
}

/* ---- mouse capture ---- */
static int capture_enabled = 1;
static int window_active;

static void apply_capture(void)
{
    if (!hWnd) return;
    if (capture_enabled && window_active && !turbo && !hidden_mode) {
        RECT rc;
        POINT tl = { 0, 0 }, br;
        GetClientRect(hWnd, &rc);
        br.x = rc.right; br.y = rc.bottom;
        ClientToScreen(hWnd, &tl);
        ClientToScreen(hWnd, &br);
        rc.left = tl.x; rc.top = tl.y; rc.right = br.x; rc.bottom = br.y;
        ClipCursor(&rc);
    } else {
        ClipCursor(NULL);
    }
}

/* ------------------------------------------------------------------ */
/* presentation                                                        */
/* ------------------------------------------------------------------ */

static int    swap_mode;
static int    present_pending;
static int    present_monitor;          /* [main] present_monitor: redraw at the display's rate (120Hz+) */
static int    start_fullscreen;         /* [main] fullscreen: borderless fullscreen at startup */
static unsigned long n_swaps, n_frames_in;
static int    last_nsegs;
static double gamma_gain = 1.0;         /* [vector] brightness: multiplies every vector's brightness */
static int    glow_level;               /* [vector] glow: halo around the beams, 0 = off */
static int    hot_level, curve_level, refl_level;    /* [vector] hotspots / curve / reflection, 0 = off */

/* in-game vector options menu (defined after the input section) */
static int  menu_active;
static int  menu_page;                       /* 0 = options, 1 = controller buttons */
static void menu_emit(void);
static void menu_update(void);
static void menu_pointer(void);
static int  menu_esc;                        /* Esc closed the menu: it must be let go before it quits */
static void menu_save(void);

/* one stored segment, dimmed by fac */
static void ph_line(float x0, float y0, float x1, float y1, const ph_seg *s, double fac)
{
    double b = (double)s->intensity / 255.0 * fac * gamma_gain;
    int r, gg, bl;
    if (b > 1.0) b = 1.0;
    r = (int)(RGB_RED(s->rgb) * b + 0.5);
    gg = (int)(RGB_GREEN(s->rgb) * b + 0.5);
    bl = (int)(RGB_BLUE(s->rgb) * b + 0.5);
    if (r <= 0 && gg <= 0 && bl <= 0) return;
    beam_add_line(x0, y0, x1, y1, 0xFF, MAKE_RGB(r, gg, bl));
}

/* The same stroke in the next picture: same colour, near the same place in the list
   and on screen. shortcut: the list order stands in for object identity; a stroke
   with no match just leaves no smear. */
static const ph_seg *ph_match(const ph_frame *next, int k, const ph_seg *s)
{
    const ph_seg *best = NULL;
    int dot = fabs(s->x1 - s->x0) < 1.5 && fabs(s->y1 - s->y0) < 1.5;
    float near2 = dot ? 18.0f * 18.0f : 45.0f * 45.0f;   /* dots are crowded: only a close one is the same */
    float first = 1e30f, second = 1e30f;
    int j;
    for (j = k - 8; j <= k + 8; j++) {
        const ph_seg *t;
        float ax, ay, bx, by, d;
        if (j < 0 || j >= next->n) continue;
        t = &next->seg[j];
        if (t->rgb != s->rgb) continue;
        ax = t->x0 - s->x0; ay = t->y0 - s->y0;
        bx = t->x1 - s->x1; by = t->y1 - s->y1;
        d = ax * ax + ay * ay > bx * bx + by * by ? ax * ax + ay * ay : bx * bx + by * by;
        if (d < first) { second = first; first = d; best = t; }
        else if (d < second) second = d;
    }
    /* repeated scenery (trench walls): if another stroke is nearly as close, do not guess */
    if (first >= near2 || second < first * 9.0f + 4.0f) return NULL;
    return best;
}

/* fill the gap between a trail copy and the next one, so it reads as a streak */
static void ph_smear(const ph_seg *s, const ph_seg *t, double fac)
{
    float ax = t->x0 - s->x0, ay = t->y0 - s->y0, bx = t->x1 - s->x1, by = t->y1 - s->y1;
    float move = (float)sqrt((ax * ax + ay * ay + bx * bx + by * by) * 0.5f);
    int i, n;
    if (move < 2.0f) return;                                /* standing still */
    if (fabs(s->x1 - s->x0) < 1.5 && fabs(s->y1 - s->y0) < 1.5) {
        ph_line(s->x0, s->y0, t->x0, t->y0, s, fac);        /* a dot: one stroke to where it went */
        return;
    }
    n = (int)(move / 3.0f);
    if (n > 6) n = 6;
    for (i = 1; i <= n; i++) {
        float u = (float)i / (float)(n + 1);
        ph_line(s->x0 + ax * u, s->y0 + ay * u, s->x1 + bx * u, s->y1 + by * u, s, fac * 0.35);
    }
}

static void ph_replay(void)
{
    double now = plat_now_ms();
    int i;

    beam_clear();
    for (i = 0; i < PH_FRAMES; i++) {
        int idx = (ph_cur + 1 + i) % PH_FRAMES;            /* oldest first */
        ph_frame *f = &ph_buf[idx];
        double fac;
        int k;

        if (!f->used || idx == ph_fill) continue;
        if (idx == ph_cur) fac = 1.0;
        else if (ph_tau <= 0.0) continue;
        else {
            fac = exp(-(now - f->t) / ph_tau);
            if (fac < PH_FLOOR) continue;
        }
        for (k = 0; k < f->n; k++) {
            const ph_seg *s = &f->seg[k], *t;
            ph_line(s->x0, s->y0, s->x1, s->y1, s, fac);
            if (idx != ph_cur && (t = ph_match(&ph_buf[(idx + 1) % PH_FRAMES], k, s)) != NULL)
                ph_smear(s, t, fac);
        }
    }
}

static int vr_on;

static void present_now(void)
{
    if (vr_on && vr_frame(SCREEN_W, SCREEN_H, (float)glow_level) && !menu_active) {
        glSwap();
        present_pending = 0;
        n_swaps++;
        return;
    }
    if (vr_on) update_beam_width();         /* the headset sets its own */
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    if (menu_active) {
        beam_clear();
        menu_emit();            /* menu seul sur fond noir, style menu de service */
        menu_pointer();
    } else
        ph_replay();
    beam_set_glow(menu_active ? 0.0f : (float)glow_level);
    beam_set_hotspots(menu_active ? 0.0f : (float)hot_level);
    beam_set_curve(menu_active ? 0.0f : (float)curve_level);
    beam_set_reflection(menu_active ? 0.0f : (float)refl_level);
    beam_draw_all(beam_proj);
    glSwap();
    present_pending = 0;
    n_swaps++;
}

/* ------------------------------------------------------------------ */
/* window procedure                                                    */
/* ------------------------------------------------------------------ */

static int test_latch, diag_latch, sndtest_latch;

static LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) {
            SCREEN_W = LOWORD(lParam);
            SCREEN_H = HIWORD(lParam);
            ViewOrthoScaled(SCREEN_W, SCREEN_H, DESIGN_W, DESIGN_H);
            update_beam_width();
            present_pending = 1;
            apply_capture();
        }
        return 0;

    case WM_MOVE:
        apply_capture();
        return 0;

    case WM_DPICHANGED: {
        const RECT *suggested = (const RECT *)lParam;
        SetWindowPos(hwnd, NULL, suggested->left, suggested->top,
                     suggested->right - suggested->left, suggested->bottom - suggested->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }

    case WM_ACTIVATE:
        window_active = LOWORD(wParam) != WA_INACTIVE;
        if (!window_active) memset(key, 0, sizeof key);
        apply_capture();
        return 0;

    case WM_SYSKEYDOWN:
        if (wParam == VK_RETURN && (lParam & (1 << 29))) {
            ToggleFullscreen();
            key[KEY_ENTER] = 0;
            return 0;
        }
        return DefWindowProc(hwnd, message, wParam, lParam);

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
        ValidateRect(hwnd, NULL);
        present_pending = 1;
        return 0;

    case WM_SYSCOMMAND:
        if ((wParam & 0xFFF0) == SC_KEYMENU) return 0;        /* Alt is a trigger: no window menu */
        return DefWindowProc(hwnd, message, wParam, lParam);

    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT && (is_fullscreen || (capture_enabled && window_active))) {
            SetCursor(NULL);
            return 1;
        }
        return DefWindowProc(hwnd, message, wParam, lParam);

    case WM_CLOSE:
        g_quit = 1;
        return 0;

    case WM_INPUT:
        RawInput_ProcessInput(hwnd, wParam, lParam);
        return DefWindowProc(hwnd, message, wParam, lParam);

    case WM_DEVICECHANGE:
        joystick_device_change();
        return DefWindowProc(hwnd, message, wParam, lParam);

    case WM_DESTROY:
        return 0;

    case WM_KEYDOWN:
        if (lParam & (1 << 30)) return 0;                     /* auto-repeat */
        if (wParam == VK_ESCAPE) { if (!menu_active) g_quit = 1; return 0; }   /* with the menu open, Esc only closes it */
        if (wParam == VK_F2) {
            test_latch = !test_latch;
            LOG_INFO("self-test switch %s (F2)", test_latch ? "CLOSED" : "open");
            set_window_title(test_latch ? "self-test switch ON: statistics (7 = options) in the attract mode; "
                                                   "the self test after a reset"
                                        : "self-test switch off");
        }
        if (wParam == VK_F1) {
            diag_latch = !diag_latch;
            LOG_INFO("diagnostic switch %s (F1)", diag_latch ? "CLOSED" : "open");
        }
        if (wParam == VK_F4) {
            sndtest_latch = !sndtest_latch;
            LOG_INFO("sound board test switch %s (F4)", sndtest_latch ? "CLOSED" : "open");
            set_window_title(sndtest_latch ? "sound board test switch ON: it plays every sound in turn"
                                           : "sound board test switch off");
        }
        if (wParam == VK_F8) {
            capture_enabled = !capture_enabled;
            apply_capture();
        }
        return 0;

    default:
        return DefWindowProc(hwnd, message, wParam, lParam);
    }
}

static void pump_messages(void)
{
    MSG msg;
    while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) { g_quit = 1; break; }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
}

/* ------------------------------------------------------------------ */
/* lifecycle                                                           */
/* ------------------------------------------------------------------ */

static int   pokey_volume = 100, speech_volume = 100, master_volume = 100, hall_volume = 100;
static int   audio_prime_blocks = 6;
static float mouse_sens = 0.25f;          /* [input] mouse_sensitivity: A-to-D counts per mickey */
static float key_rate = 400.0f;           /* [input] key_rate: counts per second on the arrow keys */
static int   invert_pitch;
static int   autofire_enabled = 1;        /* [input] autofire: held trigger fires repeatedly */
static float autofire_hz = 10.0f;         /* [input] autofire_hz: salvoes per second while held */
/* [joystick] controller buttons, numbered as in Windows' game controller panel (0 = none) */
enum { JB_FIRE_R, JB_FIRE_L, JB_THUMB_R, JB_THUMB_L, JB_COIN, JB_COUNT };
static const char *const joy_button_key[JB_COUNT] = { "button_fire_r", "button_fire_l", "button_thumb_r", "button_thumb_l", "button_coin" };
static int joy_button[JB_COUNT] = { 0, 1, 2, 3, 6 };   /* 0-based */
/* mouse_b bits (1 left, 2 right, 4 middle) for FIRE, and for the second action:
   left guns in Star Wars, tow cable in Empire */
static int mouse_fire = 1, mouse_second = 2;
static char joy_ignore[256];              /* [joystick] ignore: device names to skip, ';'-separated */

static int joy_ignored(int d)
{
    const char *name = joystick_get_display_name(d), *p = joy_ignore;
    while (*p) {
        char tok[64];
        size_t n = strcspn(p, ";");
        if (n > 0 && n < sizeof tok) {
            memcpy(tok, p, n); tok[n] = '\0';
            if (strstr(name, tok)) return 1;
        }
        p += n + (p[n] == ';');
    }
    return 0;
}

static int plat_init(void)
{
    WNDCLASS wc;
    DWORD dwStyle;
    RECT wr = { 0, 0, 1280, 720 };             /* 16:9 widescreen (original: 960x720) */
    HINSTANCE hInstance = GetModuleHandle(NULL);
    int i;

    resolve_paths();
    if (nv_override[0]) snprintf(path_nv, sizeof path_nv, "%s", nv_override);
    log_open(path_log);
    log_set_level(LOG_LEVEL_INFO);
    LOG_INFO("starting%s%s", turbo ? " (turbo: no pacing, no audio, hidden)" : "",
             hidden_mode ? " (hidden)" : "");

    for (i = 0; i < PH_FRAMES; i++) {
        ph_buf[i].seg = (ph_seg *)malloc(sizeof(ph_seg) * PH_SEGS);
        if (!ph_buf[i].seg) return 1;
    }

    enable_dpi_awareness();

    memset(&wc, 0, sizeof wc);
    wc.style = CS_OWNDC;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"StarWarsWin";
    if (!RegisterClass(&wc)) { msg_box(APP_NAME, "Failed to register the window class."); return 1; }

    dwStyle = WS_CAPTION | WS_POPUPWINDOW | WS_CLIPSIBLINGS
            | WS_CLIPCHILDREN | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_THICKFRAME;
    AdjustWindowRect(&wr, dwStyle, FALSE);
    hWnd = CreateWindow(L"StarWarsWin", L"Star Wars", dwStyle,
                        CW_USEDEFAULT, CW_USEDEFAULT, wr.right - wr.left, wr.bottom - wr.top,
                        NULL, NULL, hInstance, NULL);
    if (!hWnd) { msg_box(APP_NAME, "Failed to create the main window."); return 1; }
    size_window_for_dpi(hWnd, window_dpi(hWnd), dwStyle);

    set_config_file(path_ini);

    {
        char *s = get_config_string("main", "rom_dir", "roms");
        if (s && s[0] && (s[1] == ':' || s[0] == '\\')) snprintf(path_roms, sizeof path_roms, "%s", s);
        else snprintf(path_roms, sizeof path_roms, "%s%s", exe_dir, s ? s : "roms");
        set_config_string("main", "rom_dir", s ? s : "roms");
        if (s) free(s);
        if (romdir_cli[0]) snprintf(path_roms, sizeof path_roms, "%s", romdir_cli);
    }
    swap_mode = get_config_int("main", "vsync", 0);
    set_config_int("main", "vsync", swap_mode);
    present_monitor = get_config_int("main", "present_monitor", 0) != 0;
    set_config_int("main", "present_monitor", present_monitor);
    start_fullscreen = get_config_int("main", "fullscreen", 0) != 0;
    set_config_int("main", "fullscreen", start_fullscreen);
    plat_wide = get_config_int("main", "widescreen", 1) != 0 && !getenv("RELIEF_CABINE");   /* the cabinet's tube is 4:3 */
    if (!getenv("RELIEF_CABINE")) set_config_int("main", "widescreen", plat_wide);
    DESIGN_W = plat_wide ? 1280 : 960;

    dsw0 = (uint8_t)get_config_int("dips", "dsw0", game_esb ? 0xF3 : 0x84);   /* factory settings */
    dsw1 = (uint8_t)get_config_int("dips", "dsw1", vr_wanted() ? 0x00 : 0x02);      /* free play in the headset: no coin slot at hand */
    set_config_int("dips", "dsw0", dsw0);
    set_config_int("dips", "dsw1", dsw1);
    LOG_INFO("coins: %s (dsw1 = %u)", dsw1 & 3 ? "needed" : "free play", dsw1);

    ph_tau = (double)get_config_float("vector", "phosphor_ms", 0.0f);
    set_config_float("vector", "phosphor_ms", (float)ph_tau);
    gamma_gain = (double)get_config_float("vector", "brightness", vr_wanted() ? 1.8f : 1.6f);
    set_config_float("vector", "brightness", (float)gamma_gain);
    hot_level = get_config_int("vector", "hotspots", 0);
    hot_level = hot_level < 0 ? 0 : hot_level > 10 ? 10 : hot_level;
    curve_level = get_config_int("vector", "curve", 0);
    curve_level = curve_level < 0 ? 0 : curve_level > 10 ? 10 : curve_level;
    refl_level = get_config_int("vector", "reflection", 0);
    refl_level = refl_level < 0 ? 0 : refl_level > 10 ? 10 : refl_level;
    glow_level = get_config_int("vector", "glow", vr_wanted() ? 2 : 4);
    if (glow_level < 0) glow_level = 0;
    if (glow_level > 10) glow_level = 10;
    set_config_int("vector", "glow", glow_level);

    mouse_sens = get_config_float("input", "mouse_sensitivity", 0.25f);
    set_config_float("input", "mouse_sensitivity", mouse_sens);
    key_rate = get_config_float("input", "key_rate", 400.0f);
    set_config_float("input", "key_rate", key_rate);
    invert_pitch = get_config_int("input", "invert_pitch", 0) != 0;
    set_config_int("input", "invert_pitch", invert_pitch);
    autofire_enabled = get_config_int("input", "autofire", 1) != 0;
    set_config_int("input", "autofire", autofire_enabled);
    autofire_hz = get_config_float("input", "autofire_hz", 10.0f);
    if (autofire_hz < 1.0f) autofire_hz = 1.0f;
    if (autofire_hz > 30.0f) autofire_hz = 30.0f;
    set_config_float("input", "autofire_hz", autofire_hz);
    capture_enabled = get_config_int("input", "mouse_capture", 1) != 0;
    set_config_int("input", "mouse_capture", capture_enabled);

    for (int f = 0; f < JB_COUNT; f++) {
        joy_button[f] = get_config_int("joystick", joy_button_key[f], joy_button[f] + 1) - 1;
        set_config_int("joystick", joy_button_key[f], joy_button[f] + 1);
    }
    mouse_fire   = get_config_int("mouse", "button_fire", 1) & 7;
    mouse_second = get_config_int("mouse", "button_second", game_esb ? 6 : 2) & 7;
    {
        char *s = get_config_string("joystick", "ignore", "");
        snprintf(joy_ignore, sizeof joy_ignore, "%s", s ? s : "");
        set_config_string("joystick", "ignore", joy_ignore);
        if (s) free(s);
    }

    if (FAILED(RawInput_Initialize(hWnd))) LOG_ERROR("RawInput_Initialize failed");
    install_joystick();

    master_volume = get_config_int("sound", "volume", 100);
    pokey_volume = get_config_int("sound", "pokey_volume", 100);
    speech_volume = get_config_int("sound", "speech_volume", 100);
    audio_prime_blocks = get_config_int("sound", "latency_blocks", 6);
    if (audio_prime_blocks < 1) audio_prime_blocks = 1;
    if (audio_prime_blocks > 8) audio_prime_blocks = 8;
    set_config_int("sound", "volume", master_volume);
    set_config_int("sound", "pokey_volume", pokey_volume);
    set_config_int("sound", "speech_volume", speech_volume);
    set_config_int("sound", "latency_blocks", audio_prime_blocks);
    if (vr_wanted()) {                                          /* the arcade around the cabinet, 0 = off */
        hall_volume = get_config_int("sound", "arcade_volume", 100);
        set_config_int("sound", "arcade_volume", hall_volume);
    }
    if (!turbo && master_volume > 0) {
        if (mixer_init() != 0) LOG_ERROR("mixer_init failed; continuing without audio");
        stream_set_prime_blocks(audio_prime_blocks);
    }

    if (!CreateGLContext()) { msg_box(APP_NAME, "Failed to create an OpenGL context."); return 1; }
    swap_mode = SetSwapMode(turbo ? 0 : swap_mode);
    ViewOrthoScaled(SCREEN_W, SCREEN_H, DESIGN_W, DESIGN_H);

    beam_px = get_config_float("vector", "linewidth", 2.0f);
    beam_feather_px = get_config_float("vector", "line_smoothing", 1.0f);
    if (beam_px < 0.1f) beam_px = 0.1f;
    if (beam_feather_px < 0.0f) beam_feather_px = 0.0f;
    set_config_float("vector", "linewidth", beam_px);
    set_config_float("vector", "line_smoothing", beam_feather_px);

    if (!beam_init()) {
        msg_box(APP_NAME, "Beam renderer failed to build (needs OpenGL 3.3) - see the .log next to the exe.");
        return 1;
    }
    beam_set_color_mode(1);
    update_beam_width();
    mat4_ortho(beam_proj, -PIC_HW, PIC_HW, -PIC_HH, PIC_HH, -1.0f, 1.0f);

    timeBeginPeriod(1);

    if (vr_wanted() && !turbo && !hidden_mode) {
        vr_on = vr_init(wglGetCurrentDC(), wglGetCurrentContext());
        if (vr_on) SetSwapMode(0);          /* the headset sets the pace, not the monitor */
#ifdef TRILOGY
        else return 1;                      /* back to the menu, which says so */
#else
        else msg_box(APP_NAME, "Casque introuvable : lance Virtual Desktop dans le casque, puis relance le jeu.");
#endif
    }

    if (!turbo && !hidden_mode) {
        { char t[400]; snprintf(t, sizeof t, "%s - %s", APP_NAME, KEY_HELP); set_window_title(t); }
        ShowWindow(hWnd, SW_SHOW);
        grab_focus();
        if (start_fullscreen && !is_fullscreen) ToggleFullscreen();
        window_active = GetForegroundWindow() == hWnd;
        apply_capture();
        menu_active = getenv("RELIEF_CASQUE") == NULL && !vr_wanted();   /* vector options over the attract mode; not in the headset */
    }
    return 0;
}

static void plat_shutdown(void)
{
    ClipCursor(NULL);
    timeEndPeriod(1);
    if (vr_on) vr_shutdown();
    beam_shutdown();
    remove_joystick();
    mixer_end();
    DeleteGLContext();
    LOG_INFO("closing");
    log_close();
    if (IsWindow(hWnd)) DestroyWindow(hWnd);
}

/* ------------------------------------------------------------------ */
/* video                                                               */
/* ------------------------------------------------------------------ */

void plat_video_begin(void)
{
    vr_begin();
    ph_fill = (ph_cur + 1) % PH_FRAMES;
    ph_buf[ph_fill].n = 0;
    ph_buf[ph_fill].used = 1;
}

void plat_video_line(float x0, float y0, float x1, float y1, uint32_t rgb, int intensity)
{
    ph_frame *f;
    ph_seg *s;
    if (ph_fill < 0) return;
    seg_total++;
    if (!clip_seg(&x0, &y0, &x1, &y1)) { seg_clipped++; return; }
    f = &ph_buf[ph_fill];
    if (f->n >= PH_SEGS) return;
    s = &f->seg[f->n++];
    xform_point(x0, y0, &s->x0, &s->y0);
    xform_point(x1, y1, &s->x1, &s->y1);
    s->rgb = rgb;
    s->intensity = intensity < 0 ? 0 : intensity > 255 ? 255 : intensity;
}

void plat_vr_line(float x0, float y0, float w0, float x1, float y1, float w1, uint32_t rgb, int intensity)
{
    vr_stroke s = { x0, y0, x1, y1, w0, w1, 0 };
    double b = (double)intensity / 255.0 * gamma_gain;
    if (b > 1.0) b = 1.0;
    s.rgb = MAKE_RGB((int)(RGB_RED(rgb) * b + 0.5), (int)(RGB_GREEN(rgb) * b + 0.5), (int)(RGB_BLUE(rgb) * b + 0.5));
    if (s.rgb & 0xFFFFFF) vr_add(&s);
    plat_video_line(x0, y0, x1, y1, rgb, intensity);       /* the flat picture, until the headset is on */
}

void plat_video_present(void)
{
    if (ph_fill < 0) return;
    ph_buf[ph_fill].t = plat_now_ms();
    last_nsegs = ph_buf[ph_fill].n;
    ph_cur = ph_fill;
    ph_fill = -1;
    n_frames_in++;
    present_pending = 1;
    if (!turbo && !hidden_mode && hWnd) present_now();
}

/* ---- --shot: the newest picture through the same beam path into an
 * offscreen framebuffer, saved as .png ---- */
static int save_shot(const char *path)
{
    GLuint fbo = 0, rb = 0;
    uint8_t *buf;
    int rc = 1;
    size_t plen = strlen(path);

    if (plen > 4 && !_stricmp(path + plen - 4, ".vec")) {     /* the picture's segments, as text */
        FILE *f = fopen(path, "w");
        const ph_frame *fr = &ph_buf[ph_cur];
        int k;
        if (!f || ph_cur < 0) { if (f) fclose(f); return 1; }
        for (k = 0; k < fr->n; k++)
            fprintf(f, "%.2f %.2f %.2f %.2f %06X %d\n", fr->seg[k].x0, fr->seg[k].y0, fr->seg[k].x1, fr->seg[k].y1,
                    (unsigned)(fr->seg[k].rgb & 0xFFFFFF), fr->seg[k].intensity);
        fclose(f);
        return 0;
    }

    buf = (uint8_t *)malloc((size_t)shot_w * (size_t)shot_h * 3u);
    if (!buf) return 1;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenRenderbuffers(1, &rb);
    glBindRenderbuffer(GL_RENDERBUFFER, rb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, shot_w, shot_h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        LOG_ERROR("shot: framebuffer incomplete");
    } else {
        size_t png_len = 0;
        void *png;
        glViewport(0, 0, shot_w, shot_h);
        update_beam_width_for((double)shot_w);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        if (vr_wanted()) vr_test_picture(fbo, shot_w, shot_h, (float)glow_level);
        else {
        ph_replay();
        beam_set_glow((float)glow_level);
        beam_set_hotspots((float)hot_level);
        beam_set_curve((float)curve_level);
        beam_set_reflection((float)refl_level);
        beam_draw_all(beam_proj);
        }
        glFinish();
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, shot_w, shot_h, GL_RGB, GL_UNSIGNED_BYTE, buf);
        png = tdefl_write_image_to_png_file_in_memory_ex(buf, shot_w, shot_h, 3, &png_len, 6, MZ_TRUE);
        if (png) {
            FILE *f = fopen(path, "wb");
            if (f) { rc = fwrite(png, 1, png_len, f) == png_len ? 0 : 1; fclose(f); }
            free(png);
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteRenderbuffers(1, &rb);
    glDeleteFramebuffers(1, &fbo);
    ViewOrthoScaled(SCREEN_W, SCREEN_H, DESIGN_W, DESIGN_H);
    update_beam_width();
    free(buf);
    return rc;
}

/* ------------------------------------------------------------------ */
/* input                                                               */
/* ------------------------------------------------------------------ */

static double yoke_x = 128.0, yoke_y = 128.0;       /* the yoke, in A-to-D counts */
static double key_x, key_y;                         /* the arrow keys' deflection, sprung */
static double input_last_ms;

void plat_input_poll(plat_inputs *in)
{
    double now = plat_now_ms(), dt;
    int mx = 0, my = 0;
    double x, y;

    memset(in, 0, sizeof *in);
    in->pitch = in->yaw = 0x80;
    in->test = (uint8_t)(test_latch || test_cli);
    in->diag = (uint8_t)diag_latch;
    in->snd_test = (uint8_t)sndtest_latch;
    in->quit = (uint8_t)g_quit;
    if (turbo || hidden_mode) return;

    dt = input_last_ms > 0.0 ? now - input_last_ms : 0.0;
    if (dt < 0.0) dt = 0.0;
    if (dt > 100.0) dt = 100.0;
    input_last_ms = now;

    get_mouse_mickeys(&mx, &my);
    if (window_active) {
        yoke_x += (double)mx * mouse_sens;
        yoke_y += (double)my * mouse_sens * (invert_pitch ? -1.0 : 1.0);
        if (yoke_x < 0.0) yoke_x = 0.0;
        if (yoke_x > 255.0) yoke_x = 255.0;
        if (yoke_y < 0.0) yoke_y = 0.0;
        if (yoke_y > 255.0) yoke_y = 255.0;

        in->fire_r  = (key[KEY_LCONTROL] || (mouse_b & mouse_fire)) ? 1 : 0;
        /* ESB fires the tow cable from the thumb buttons, so there the second mouse button is one */
        in->fire_l  = (key[KEY_ALT] || (!game_esb && (mouse_b & mouse_second))) ? 1 : 0;
        in->thumb_r = (key[KEY_SPACE] || (game_esb && (mouse_b & mouse_second & 3))) ? 1 : 0;
        in->thumb_l = (key[KEY_LSHIFT] || key[KEY_RSHIFT] || (game_esb && (mouse_b & mouse_second & 4))) ? 1 : 0;
        in->coin_l  = key[KEY_5] ? 1 : 0;
        in->coin_r  = key[KEY_6] ? 1 : 0;
        in->coin_aux = key[KEY_7] ? 1 : 0;
        in->slam    = key[KEY_F3] ? 1 : 0;

        /* arrow keys: a deflection that builds while held and springs back */
        {
            double step = key_rate * dt / 1000.0;
            double tx = (key[KEY_RIGHT] ? 1.0 : 0.0) - (key[KEY_LEFT] ? 1.0 : 0.0);
            double ty = (key[KEY_DOWN] ? 1.0 : 0.0) - (key[KEY_UP] ? 1.0 : 0.0);
            if (invert_pitch) ty = -ty;
            if (tx != 0.0) key_x += tx * step; else if (key_x > 0.0) { key_x -= step * 2.0; if (key_x < 0.0) key_x = 0.0; }
            else if (key_x < 0.0) { key_x += step * 2.0; if (key_x > 0.0) key_x = 0.0; }
            if (ty != 0.0) key_y += ty * step; else if (key_y > 0.0) { key_y -= step * 2.0; if (key_y < 0.0) key_y = 0.0; }
            else if (key_y < 0.0) { key_y += step * 2.0; if (key_y > 0.0) key_y = 0.0; }
            if (key_x > 127.0) key_x = 127.0;
            if (key_x < -128.0) key_x = -128.0;
            if (key_y > 127.0) key_y = 127.0;
            if (key_y < -128.0) key_y = -128.0;
        }
    }
    x = yoke_x + key_x;
    y = yoke_y + key_y;
    const double x0 = x, y0 = y;

    /* every controller with a stick counts (yoke, pad, stick): the first
       device Windows lists can be a mouse dock with buttons only */
    poll_joystick();
    for (int d = 0; d < num_joysticks; d++) {
        if (!joystick_is_connected(d) || !joystick_has_stick(d) || joy_ignored(d)) continue;
        x += (double)joy[d].stick[0].axis[0].pos;
        y += (double)joy[d].stick[0].axis[1].pos * (invert_pitch ? -1.0 : 1.0);
        for (int f = 0; f < JB_COUNT; f++) {
            int b = joy_button[f];
            if (b < 0 || b >= joy[d].num_buttons || !joy[d].button[b].b) continue;
            switch (f) {
            case JB_FIRE_R:  in->fire_r = 1; break;
            case JB_FIRE_L:  in->fire_l = 1; break;
            case JB_THUMB_R: in->thumb_r = 1; break;
            case JB_THUMB_L: in->thumb_l = 1; break;
            default:         in->coin_l = 1; break;
            }
        }
    }
    if (vr_on) {
        float vx = 0, vy = 0;
        vr_buttons b;
        static double pad_at[2];
        const int pad = pad_moved(pad_at, x - x0, y - y0);
        const int got = vr_input(abs(mx) + abs(my) > 8 ? 1 : pad ? 2 : 0, &vx, &vy, &b);
        if (pad && got < 2) { x += 128.0 - yoke_x; y += 128.0 - yoke_y; yoke_x = yoke_y = 128.0; }     /* its stick is sprung: from the middle */
        if (got) {
            if (got == 2) {               /* instead of the rest: Virtual Desktop may also pass the same stick on as a pad */
                x = 128.0 + vx * 127.0;
                y = 128.0 - vy * 127.0 * (invert_pitch ? -1.0 : 1.0);
                yoke_x = x; yoke_y = y;   /* the mouse carries on from there */
            }
            if (got == 3) {
                in->point = 1; in->point_x = vx; in->point_y = vy;
                x = yoke_x = vx * 255 / 250;                                          /* the options menu, and the mouse after it */
                y = yoke_y = 255 - vy * 255 / 280;
            }
            if (b.fire_r) in->fire_r = 1;
            if (b.fire_l) in->fire_l = 1;
            if (game_esb) in->thumb_l = in->thumb_l || b.cable || b.thumb;          /* the tow cable: X, and A or B as well: X alone was not enough in the headset */
            else if (b.thumb || b.cable) in->thumb_r = in->thumb_l = 1;
            if (b.coin) in->coin_l = 1;
            if (b.leave) g_quit = 1;
        }
    }
    /* the options menu swallows the triggers while it is open; a coin closes it
       and goes in, so "insert coin" works straight away */
    if (menu_active) {
        in->fire_r = in->fire_l = in->thumb_r = in->thumb_l = 0;
        if (menu_page) in->coin_l = in->coin_r = in->coin_aux = 0;   /* a button being assigned is not a coin */
        if (in->coin_l || in->coin_r || in->coin_aux) { menu_active = 0; menu_save(); }
    }
    /* autofire: chop a held trigger into pulses so the game sees repeated presses */
    if (autofire_enabled) {
        double period = 1000.0 / (double)autofire_hz;
        int on = fmod(now, period) < period * 0.5;
        if (in->fire_r)  in->fire_r  = (uint8_t)on;
        if (in->fire_l)  in->fire_l  = (uint8_t)on;
        if (!game_esb) {                  /* ESB: a held cable button would spend every tow cable */
            if (in->thumb_r) in->thumb_r = (uint8_t)on;
            if (in->thumb_l) in->thumb_l = (uint8_t)on;
        }
    }
    if (x < 0.0) x = 0.0;
    if (x > 255.0) x = 255.0;
    if (y < 0.0) y = 0.0;
    if (y > 255.0) y = 255.0;
    in->yaw = (uint8_t)x;
    in->pitch = (uint8_t)y;
    if (!key[KEY_ESC]) menu_esc = 0;
    if (key[KEY_ESC] && !menu_active && !menu_esc) g_quit = 1;
    in->quit = (uint8_t)g_quit;
}

/* ------------------------------------------------------------------ */
/* vector options menu: AVG-style stroke text drawn with the game beam */
/* over the attract mode.  F1 opens/closes it at any time.             */
/* ------------------------------------------------------------------ */

typedef struct { char c; const char *s; } vglyph;

/* strokes on a 4x6 grid, "xy" pairs, ',' = pen up */
static const vglyph vfont[] = {
    { 'A', "00 04 26 44 40 , 02 42" },
    { 'B', "00 06 36 45 44 33 42 41 30 00 , 03 33" },
    { 'C', "46 16 05 01 10 40" },
    { 'D', "00 06 36 45 41 30 00" },
    { 'E', "46 06 00 40 , 03 23" },
    { 'F', "46 06 00 , 03 23" },
    { 'G', "46 16 05 01 10 40 43 23" },
    { 'H', "00 06 , 40 46 , 03 43" },
    { 'I', "10 30 , 20 26 , 16 36" },
    { 'J', "01 10 30 41 46 , 26 46" },
    { 'K', "00 06 , 46 03 40" },
    { 'L', "06 00 40" },
    { 'M', "00 06 24 46 40" },
    { 'N', "00 06 40 46" },
    { 'O', "10 01 05 16 36 45 41 30 10" },
    { 'P', "00 06 36 45 44 33 03" },
    { 'Q', "10 01 05 16 36 45 41 30 10 , 22 40" },
    { 'R', "00 06 36 45 44 33 03 , 13 40" },
    { 'S', "01 10 30 41 42 33 13 04 05 16 36 45" },
    { 'T', "06 46 , 20 26" },
    { 'U', "06 01 10 30 41 46" },
    { 'V', "06 20 46" },
    { 'W', "06 10 23 30 46" },
    { 'X', "00 46 , 06 40" },
    { 'Y', "06 23 46 , 23 20" },
    { 'Z', "06 46 00 40" },
    { '0', "10 01 05 16 36 45 41 30 10" },
    { '1', "10 30 , 20 26 15" },
    { '2', "05 16 36 45 43 00 40" },
    { '3', "06 46 24 33 42 41 30 10 01" },
    { '4', "30 36 02 42" },
    { '5', "46 06 03 33 42 41 30 10 01" },
    { '6', "45 36 16 05 01 10 30 41 42 33 13 02" },
    { '7', "06 46 10" },
    { '8', "13 04 05 16 36 45 44 33 13 02 01 10 30 41 42 33" },
    { '9', "01 10 30 41 45 36 16 05 04 13 33 42" },
    { ':', "21 22 , 24 25" },
    { '.', "20 21" },
    { '-', "03 43" },
    { '+', "03 43 , 21 25" },
    { '/', "00 46" },
    { '%', "05 06 16 15 05 , 40 41 31 30 40 , 00 46" },
    { '<', "45 13 41" },
    { '>', "05 33 01" },
    { 0, NULL }
};

static void vfont_char(float x, float y, float sc, rgb_t col, char c)
{
    const char *p = NULL;
    float px = 0.0f, py = 0.0f;
    int have = 0, i;
    if (c == ' ') return;
    for (i = 0; vfont[i].s; i++)
        if (vfont[i].c == c) { p = vfont[i].s; break; }
    if (!p) return;
    while (*p) {
        if (*p == ' ') { p++; continue; }
        if (*p == ',') { have = 0; p++; continue; }
        {
            float nx = x + (float)(p[0] - '0') * sc;
            float ny = y + (float)(p[1] - '0') * sc;
            if (have) beam_add_line_w(px, py, nx, ny, 0xFF, col, sc * 0.22f);
            px = nx; py = ny; have = 1;
            p += 2;
        }
    }
}

static void vfont_text(float x, float y, float sc, rgb_t col, const char *s)
{
    for (; *s; s++, x += 6.0f * sc) vfont_char(x, y, sc, col, *s);
}

static float vfont_width(float sc, const char *s) { return (float)strlen(s) * 6.0f * sc; }

/* ---- the menu itself ---- */

enum {
    MI_PRESET, MI_FULL, MI_SCREEN, MI_VSYNC, MI_FLUID, MI_PHOS, MI_GLOW, MI_HOT, MI_CURVE, MI_REFL, MI_WIDTH,
    MI_BRIGHT, MI_AUTOF, MI_AFHZ, MI_SENS, MI_INVERT, MI_CONTROLS, MI_PLAY, MI_COUNT
};

static int    menu_sel = MI_PRESET;
static int    menu_preset = -1;              /* -1 perso, 0 arcade 1983, 1 pc moderne */
static uint8_t menu_prev[256];
static double menu_rep_t;                    /* auto-repeat timer for left/right */

/* the display settings are one set for both games: written to each game's file */
static void save_display(void)
{
    set_config_int("main", "vsync", swap_mode);
    set_config_int("main", "present_monitor", present_monitor);
    set_config_int("main", "fullscreen", start_fullscreen);
    set_config_int("main", "widescreen", plat_wide);
    set_config_float("vector", "phosphor_ms", (float)ph_tau);
    set_config_float("vector", "linewidth", beam_px);
    set_config_float("vector", "brightness", (float)gamma_gain);
    set_config_int("vector", "glow", glow_level);
    set_config_int("vector", "hotspots", hot_level);
    set_config_int("vector", "curve", curve_level);
    set_config_int("vector", "reflection", refl_level);
}

static void menu_save(void)
{
    save_display();
#ifdef TRILOGY
    {
        char other[MAX_PATH];
        snprintf(other, sizeof other, "%s%s.ini", exe_dir, game_esb ? "starwars" : "esb");
        set_config_file(other);
        save_display();
        set_config_file(path_ini);
    }
#endif
    set_config_int("mouse", "button_fire", mouse_fire);
    set_config_int("mouse", "button_second", mouse_second);
    for (int f = 0; f < JB_COUNT; f++) set_config_int("joystick", joy_button_key[f], joy_button[f] + 1);
    set_config_int("input", "autofire", autofire_enabled);
    set_config_float("input", "autofire_hz", autofire_hz);
    set_config_float("input", "mouse_sensitivity", mouse_sens);
    set_config_int("input", "invert_pitch", invert_pitch);
}

static void menu_apply_preset(int which)
{
    menu_preset = which;
    if (which == 0) {               /* arcade 1983: la borne telle quelle */
        set_wide(0);
        swap_mode = SetSwapMode(1);
        present_monitor = 0;
        ph_tau = 0.0;
        beam_px = 2.0f;  update_beam_width();
        gamma_gain = 1.6;
        glow_level = 0;
        hot_level = curve_level = refl_level = 0;
        autofire_enabled = 0;
    } else if (which == 1) {        /* pc moderne: 120Hz+, lueur douce, tir auto */
        set_wide(1);
        swap_mode = SetSwapMode(1);
        present_monitor = 1;
        ph_tau = 12.0;
        beam_px = 2.0f;  update_beam_width();
        gamma_gain = 1.8;
        glow_level = 4;
        hot_level = curve_level = refl_level = 0;
        autofire_enabled = 1;
        autofire_hz = 10.0f;
    }
    menu_save();
}

static void menu_adjust(int dir)
{
    switch (menu_sel) {
    case MI_PRESET: {
        int p = menu_preset < 0 ? (dir > 0 ? 0 : 1) : (menu_preset + dir + 2) % 2;
        menu_apply_preset(p);
        return;
    }
    case MI_FULL:
        ToggleFullscreen();
        start_fullscreen = is_fullscreen;
        break;
    case MI_SCREEN:
        set_wide(!plat_wide);
        break;
    case MI_VSYNC:
        swap_mode = SetSwapMode(!swap_mode);
        break;
    case MI_FLUID:
        present_monitor = !present_monitor;
        break;
    case MI_PHOS:
        ph_tau += dir * 2.0;
        if (ph_tau < 0.0) ph_tau = 0.0;
        if (ph_tau > 60.0) ph_tau = 60.0;
        break;
    case MI_HOT:
        hot_level += dir;
        hot_level = hot_level < 0 ? 0 : hot_level > 10 ? 10 : hot_level;
        break;
    case MI_CURVE:
        curve_level += dir;
        curve_level = curve_level < 0 ? 0 : curve_level > 10 ? 10 : curve_level;
        break;
    case MI_REFL:
        refl_level += dir;
        refl_level = refl_level < 0 ? 0 : refl_level > 10 ? 10 : refl_level;
        break;
    case MI_GLOW:
        glow_level += dir;
        if (glow_level < 0) glow_level = 0;
        if (glow_level > 10) glow_level = 10;
        break;
    case MI_WIDTH:
        beam_px += dir * 0.2f;
        if (beam_px < 1.0f) beam_px = 1.0f;
        if (beam_px > 5.0f) beam_px = 5.0f;
        update_beam_width();
        break;
    case MI_BRIGHT:
        gamma_gain += dir * 0.1;
        if (gamma_gain < 0.6) gamma_gain = 0.6;
        if (gamma_gain > 3.0) gamma_gain = 3.0;
        break;
    case MI_AUTOF:
        autofire_enabled = !autofire_enabled;
        break;
    case MI_AFHZ:
        autofire_hz += (float)dir;
        if (autofire_hz < 1.0f) autofire_hz = 1.0f;
        if (autofire_hz > 30.0f) autofire_hz = 30.0f;
        break;
    case MI_SENS:
        mouse_sens += dir * 0.05f;
        if (mouse_sens < 0.05f) mouse_sens = 0.05f;
        if (mouse_sens > 1.5f) mouse_sens = 1.5f;
        break;
    case MI_INVERT:
        invert_pitch = !invert_pitch;
        break;
    default:
        return;
    }
    if (menu_sel != MI_PRESET) menu_preset = -1;
    menu_save();
}

/* ---- controller buttons page: pick an action, press the button on the pad ---- */
enum { CI_MOUSE_FIRE = JB_COUNT, CI_MOUSE_SECOND, CI_BACK, CI_COUNT };
static int      ctl_sel;
static int      ctl_wait = -1;        /* action waiting for a button press */
static uint32_t ctl_held;             /* buttons already down when the wait started */

/* the buttons down on any controller the game listens to */
static uint32_t pad_buttons(int *pads)
{
    uint32_t down = 0;
    int n = 0;
    poll_joystick();
    for (int d = 0; d < num_joysticks; d++) {
        if (!joystick_is_connected(d) || !joystick_has_stick(d) || joy_ignored(d)) continue;
        n++;
        for (int b = 0; b < joy[d].num_buttons && b < 32; b++)
            if (joy[d].button[b].b) down |= 1u << b;
    }
    if (pads) *pads = n;
    return down;
}

static void controls_update(int up, int dn, int lf, int rt, int en, int es)
{
    if (ctl_wait == CI_MOUSE_FIRE || ctl_wait == CI_MOUSE_SECOND) {
        int hit;
        ctl_held &= (uint32_t)mouse_b;
        hit = mouse_b & 7 & ~(int)ctl_held;
        if (hit) {
            *(ctl_wait == CI_MOUSE_FIRE ? &mouse_fire : &mouse_second) = hit & -hit;
            ctl_wait = -1;
            menu_save();
        } else if (es || en) ctl_wait = -1;
        return;
    }
    if (ctl_wait >= 0) {
        uint32_t down = pad_buttons(NULL), hit;
        ctl_held &= down;                              /* released: may be pressed again */
        hit = down & ~ctl_held;
        if (hit) {
            int b = 0;
            while (!(hit & (1u << b))) b++;
            joy_button[ctl_wait] = b;
            ctl_wait = -1;
            menu_save();
        } else if (es || en) ctl_wait = -1;
        return;
    }
    if (es) { menu_page = 0; return; }
    if (up) ctl_sel = (ctl_sel + CI_COUNT - 1) % CI_COUNT;
    if (dn) ctl_sel = (ctl_sel + 1) % CI_COUNT;
    if (ctl_sel == CI_BACK) { if (en) menu_page = 0; return; }
    if (ctl_sel == CI_MOUSE_FIRE || ctl_sel == CI_MOUSE_SECOND) {
        static const int set[5] = { 0, 1, 2, 4, 6 };   /* NONE, LEFT, RIGHT, MIDDLE, RIGHT+MIDDLE */
        int *v = ctl_sel == CI_MOUSE_FIRE ? &mouse_fire : &mouse_second, k = 0;
        while (k < 4 && set[k] != *v) k++;
        if (lf || rt) { *v = set[(k + (rt ? 1 : 4)) % 5]; menu_save(); }
        if (en) { ctl_wait = ctl_sel; ctl_held = (uint32_t)mouse_b; }
        return;
    }
    if (lf || rt) {                                    /* by hand: NONE, 1..32 */
        joy_button[ctl_sel] = (joy_button[ctl_sel] + 1 + (rt ? 1 : 32)) % 33 - 1;
        menu_save();
    }
    if (en) { ctl_wait = ctl_sel; ctl_held = pad_buttons(NULL); }
}

static void controls_emit(void)
{
    const char *labels[CI_COUNT] = {
        "FIRE RIGHT", "FIRE LEFT",
        game_esb ? "TOW CABLE RIGHT" : "THUMB RIGHT", game_esb ? "TOW CABLE LEFT" : "THUMB LEFT",
        "INSERT COIN",
        "MOUSE FIRE", game_esb ? "MOUSE TOW CABLE" : "MOUSE FIRE LEFT", "BACK"
    };
    const rgb_t C_TITLE = MAKE_RGB(255, 40, 40);
    const rgb_t C_LABEL = MAKE_RGB(40, 255, 60);
    const rgb_t C_VALUE = MAKE_RGB(60, 220, 255);
    const rgb_t C_SEL   = MAKE_RGB(255, 230, 50);
    const rgb_t C_DIM   = MAKE_RGB(170, 40, 40);
    const float sc = 3.4f;
    const char *help = ctl_wait >= 0 ? (ctl_wait >= JB_COUNT ? "PRESS A MOUSE BUTTON   ESC: CANCEL"
                                     : "PRESS A CONTROLLER BUTTON   ESC: CANCEL")
                                     : "ENTER: ASSIGN   ARROWS: CHANGE   ESC: BACK";
    float y = 120.0f;
    char val[48];
    int pads;

    pad_buttons(&pads);
    vfont_text(-vfont_width(6.0f, "CONTROLS") * 0.5f, 232.0f, 6.0f, C_TITLE, "CONTROLS");
    {
        const char *t = pads ? "CONTROLLER READY" : "NO CONTROLLER DETECTED";
        vfont_text(-vfont_width(2.8f, t) * 0.5f, 202.0f, 2.8f, pads ? C_LABEL : C_DIM, t);
    }
    for (int i = 0; i < CI_COUNT; i++, y -= 40.0f) {
        rgb_t lc = i == ctl_sel ? C_SEL : C_LABEL;
        if (i == CI_BACK) { vfont_text(-vfont_width(sc, labels[i]) * 0.5f, y - 10.0f, sc, lc, labels[i]); continue; }
        vfont_text(-290.0f, y, sc, lc, labels[i]);
        if (i == ctl_wait) snprintf(val, sizeof val, "PRESS...");
        else if (i >= JB_COUNT) {
            int v = i == CI_MOUSE_FIRE ? mouse_fire : mouse_second;
            snprintf(val, sizeof val, "%s", v == 1 ? "LEFT" : v == 2 ? "RIGHT" : v == 4 ? "MIDDLE"
                                            : v == 6 ? "RIGHT AND MIDDLE" : "NONE");
        }
        else if (joy_button[i] < 0) snprintf(val, sizeof val, "NONE");
        else snprintf(val, sizeof val, "BUTTON %d", joy_button[i] + 1);
        vfont_text(100.0f, y, sc, i == ctl_sel ? C_SEL : C_VALUE, val);
    }
    vfont_text(-vfont_width(2.2f, help) * 0.5f, -285.0f, 2.2f, C_DIM, help);
}

/* ---- menu by mouse (pointer) or by pad / yoke: whichever was used last ---- */
static int   ptr_on = 1;                /* the pointer shows until a pad or key takes over */
static POINT ptr_last;
static float ptr_x, ptr_y;              /* in the menu's own units */
static int   ptr_mb;                    /* mouse buttons on the previous call */
static unsigned pad_prev_b = ~0u, pad_prev_d = 15u;
static double pad_rep_t;
static LONG  ptr_wheel;

static void menu_pointer(void)
{
    static const float a[5][2] = { {4,3}, {15,5}, {10,7}, {9,13}, {4,3} };   /* one arrow, tip inward */
    int i, q;
    if (!ptr_on) return;
    for (q = 0; q < 4; q++) {
        float sx = (q & 1) ? -1.0f : 1.0f, sy = (q & 2) ? -1.0f : 1.0f;
        for (i = 0; i < 4; i++)
            beam_add_line(ptr_x + sx * a[i][0], ptr_y + sy * a[i][1], ptr_x + sx * a[i+1][0], ptr_y + sy * a[i+1][1],
                          0xFF, MAKE_RGB(0, 255, 255));
    }
}

/* window pixels -> menu units; returns 1 when the mouse has moved */
static int pointer_read(void)
{
    POINT p, c;
    RECT rc;
    GLint vp[4];
    int moved;
    if (!GetCursorPos(&p)) return 0;
    c = p;
    ScreenToClient(hWnd, &c);
    GetClientRect(hWnd, &rc);
    glGetIntegerv(GL_VIEWPORT, vp);
    if (vp[2] < 1 || vp[3] < 1) return 0;
    ptr_x = ((float)(c.x - vp[0]) / vp[2] * 2.0f - 1.0f) * PIC_HW;
    ptr_y = ((float)(rc.bottom - c.y - vp[1]) / vp[3] * 2.0f - 1.0f) * PIC_HH;
    moved = abs(p.x - ptr_last.x) + abs(p.y - ptr_last.y) > 2;
    if (moved) ptr_last = p;
    return moved;
}

/* the menu row under the pointer, or -1 */
static int pointer_row(void)
{
    int i, n = menu_page ? CI_COUNT : MI_COUNT, last = n - 1;
    float top = menu_page ? 120.0f : 135.0f, step = menu_page ? 40.0f : 22.0f;
    if (ptr_x < -320.0f || ptr_x > 320.0f) return -1;
    for (i = 0; i < n; i++) {
        float y = top - step * i - (i == last ? 10.0f : 0.0f);
        if (ptr_y >= y - 2.0f && ptr_y < y - 2.0f + (i == last ? 30.0f : step)) return i;
    }
    return -1;
}

/* pad and pointer turned into the same moves as the keyboard */
static void menu_devices(int *up, int *dn, int *lf, int *rt, int *en, int *es)
{
    double now = plat_now_ms();
    unsigned b = 0, d = 0, hit, dhit;
    int i, mb = mouse_b & 3, click = mb & ~ptr_mb, row, moved;

    ptr_mb = mb;
    if (!window_active) click = 0;
    moved = pointer_read();
    if (moved || click) ptr_on = 1;

    if (ctl_wait < 0) {
        b = pad_buttons(NULL);
        for (i = 0; i < num_joysticks; i++) {
            if (!joystick_is_connected(i) || !joystick_has_stick(i) || joy_ignored(i)) continue;
            for (int k = 0; k < joy[i].num_sticks; k++) {     /* the stick, and the d-pad (hat) */
                if (joy[i].stick[k].num_axis != 2) continue;
                if (joy[i].stick[k].axis[1].pos < -60) d |= 1;
                if (joy[i].stick[k].axis[1].pos >  60) d |= 2;
                if (joy[i].stick[k].axis[0].pos < -60) d |= 4;
                if (joy[i].stick[k].axis[0].pos >  60) d |= 8;
            }
        }
    } else {                                  /* a button is being assigned: it must not also act */
        pad_prev_b = ~0u; pad_prev_d = 15u;
        return;
    }
    hit = b & ~pad_prev_b;
    dhit = d & ~pad_prev_d;
    if (dhit) pad_rep_t = now + 350.0;
    else if (d && now >= pad_rep_t && !(pad_prev_d == 15u)) { dhit = d; pad_rep_t = now + 120.0; }
    pad_prev_b = b; pad_prev_d = d;
    if (dhit & 1) *up = 1;
    if (dhit & 2) *dn = 1;
    if (dhit & 4) *lf = 1;
    if (dhit & 8) *rt = 1;
    if (joy_button[JB_FIRE_R] >= 0 && (hit & (1u << joy_button[JB_FIRE_R]))) *en = 1;
    if (joy_button[JB_FIRE_L] >= 0 && (hit & (1u << joy_button[JB_FIRE_L]))) *es = 1;
    if (hit || dhit || *up || *dn || *lf || *rt || *en) { if (!click) { ptr_on = 0; GetCursorPos(&ptr_last); } }

    {   /* the wheel steps from line to line, one notch each */
        int notch = (int)((GetMouseWheel() - ptr_wheel) / 120);
        if (notch) {
            ptr_wheel += notch * 120;
            ptr_on = 1;
            if (notch > 0) *up = 1; else *dn = 1;
        }
    }
    if (!ptr_on) return;
    row = pointer_row();
    if (row >= 0 && (moved || click)) { if (menu_page) ctl_sel = row; else menu_sel = row; }
    if (!click) return;
    if (row < 0) row = menu_page ? ctl_sel : menu_sel;     /* beside the list: act on the lit line */
    if (menu_page) *en = 1;
    else if (row == MI_PLAY || row == MI_CONTROLS) *en = 1;
    else if ((click & 2) || (ptr_x > 20.0f && ptr_x < 55.0f)) *lf = 1;     /* right click, or on the "<" */
    else *rt = 1;
}

static void menu_update(void)
{
    double now = plat_now_ms();
    int up, dn, lf, rt, en, es, f1, lf_h, rt_h;

    f1 = key[KEY_F1] && !menu_prev[KEY_F1];
    up = key[KEY_UP] && !menu_prev[KEY_UP];
    dn = key[KEY_DOWN] && !menu_prev[KEY_DOWN];
    lf = key[KEY_LEFT] && !menu_prev[KEY_LEFT];
    rt = key[KEY_RIGHT] && !menu_prev[KEY_RIGHT];
    en = key[KEY_ENTER] && !menu_prev[KEY_ENTER];
    es = key[KEY_ESC] && !menu_prev[KEY_ESC];
    lf_h = key[KEY_LEFT]; rt_h = key[KEY_RIGHT];
    memcpy(menu_prev, (const void *)key, sizeof menu_prev);

    if (!menu_active) {
        if (f1) {
            menu_active = 1; menu_sel = MI_PRESET; menu_page = 0; ctl_wait = -1;
            ptr_on = 1; ptr_mb = 3; pad_prev_b = ~0u; pad_prev_d = 15u; ptr_wheel = GetMouseWheel();
        }
        return;
    }
    if (up || dn || lf || rt || en) { ptr_on = 0; GetCursorPos(&ptr_last); }
    menu_devices(&up, &dn, &lf, &rt, &en, &es);
    if (f1 || (es && !menu_page)) { menu_active = 0; menu_esc = es; menu_page = 0; ctl_wait = -1; menu_save(); return; }
    if (menu_page) { controls_update(up, dn, lf, rt, en, es); return; }

    if (up) menu_sel = (menu_sel + MI_COUNT - 1) % MI_COUNT;
    if (dn) menu_sel = (menu_sel + 1) % MI_COUNT;

    if (lf || rt) { menu_adjust(rt ? 1 : -1); menu_rep_t = now + 350.0; }
    else if ((lf_h || rt_h) && now >= menu_rep_t &&
             (menu_sel == MI_PHOS || menu_sel == MI_GLOW || menu_sel == MI_HOT || menu_sel == MI_CURVE || menu_sel == MI_REFL || menu_sel == MI_WIDTH || menu_sel == MI_BRIGHT ||
              menu_sel == MI_AFHZ || menu_sel == MI_SENS)) {
        menu_adjust(rt_h ? 1 : -1);
        menu_rep_t = now + 60.0;
    }
    if (en) {
        if (menu_sel == MI_PLAY) { menu_active = 0; menu_save(); }
        else if (menu_sel == MI_CONTROLS) { menu_page = 1; ctl_sel = 0; }
        else menu_adjust(1);
    }
}

static void menu_emit(void)
{
    static const char *labels[MI_COUNT] = {
        "PRESET", "FULLSCREEN", "SCREEN", "VSYNC", "SMOOTHNESS", "PHOSPHOR",
        "GLOW", "HOT SPOTS", "CURVE", "REFLECTION", "LINE WIDTH", "BRIGHTNESS", "AUTOFIRE", "FIRE RATE",
        "MOUSE", "INVERT PITCH", "CONTROLS", "PLAY"
    };
    const rgb_t C_TITLE = MAKE_RGB(255, 40, 40);
    const rgb_t C_LABEL = MAKE_RGB(40, 255, 60);
    const rgb_t C_VALUE = MAKE_RGB(60, 220, 255);
    const rgb_t C_SEL   = MAKE_RGB(255, 230, 50);
    const rgb_t C_DIM   = MAKE_RGB(170, 40, 40);
    const float sc = 2.7f, step = 22.0f;
    const float lx = -290.0f, vx = 60.0f;
    float y;
    char val[48];
    int i;

    if (menu_page) { controls_emit(); return; }

    /* title, centred */
    {
        const char *t1 = "OPTIONS";
        float s1 = 6.0f;
        vfont_text(-vfont_width(s1, t1) * 0.5f, 232.0f, s1, C_TITLE, t1);
        char t2[48];
        snprintf(t2, sizeof t2, "%s %s", game_esb ? "THE EMPIRE STRIKES BACK" : "STAR WARS", plat_wide ? "16:9" : "4:3");
        vfont_text(-vfont_width(2.8f, t2) * 0.5f, 207.0f, 2.8f, C_LABEL, t2);
    }

    y = 135.0f;
    for (i = 0; i < MI_COUNT; i++, y -= step) {
        rgb_t lc = i == menu_sel ? C_SEL : C_LABEL;
        if (i == MI_PLAY) {
            float w = vfont_width(sc + 1.0f, labels[i]);
            y -= 10.0f;
            vfont_text(-w * 0.5f, y, sc + 1.0f, lc, labels[i]);
            if (i == menu_sel) {
                vfont_text(-w * 0.5f - 40.0f, y, sc + 1.0f, C_SEL, ">");
                vfont_text(w * 0.5f + 16.0f, y, sc + 1.0f, C_SEL, "<");
            }
            continue;
        }
        vfont_text(lx, y, sc, lc, labels[i]);
        switch (i) {
        case MI_PRESET:
            snprintf(val, sizeof val, "%s", menu_preset == 0 ? (game_esb ? "ARCADE 1985" : "ARCADE 1983")
                     : menu_preset == 1 ? "MODERN PC" : "CUSTOM");
            break;
        case MI_FULL:   snprintf(val, sizeof val, "%s", is_fullscreen ? "ON" : "OFF"); break;
        case MI_SCREEN: snprintf(val, sizeof val, "%s", plat_wide ? "16:9" : "4:3"); break;
        case MI_VSYNC:  snprintf(val, sizeof val, "%s", swap_mode ? "ON" : "OFF"); break;
        case MI_FLUID:  snprintf(val, sizeof val, "%s", present_monitor ? "DISPLAY 120HZ+" : "ORIGINAL"); break;
        case MI_PHOS:   snprintf(val, sizeof val, "%d MS", (int)ph_tau); break;
        case MI_HOT:    if (hot_level) snprintf(val, sizeof val, "%d", hot_level); else snprintf(val, sizeof val, "OFF"); break;
        case MI_CURVE:  if (curve_level) snprintf(val, sizeof val, "%d", curve_level); else snprintf(val, sizeof val, "OFF"); break;
        case MI_REFL:   if (refl_level) snprintf(val, sizeof val, "%d", refl_level); else snprintf(val, sizeof val, "OFF"); break;
        case MI_GLOW:   if (glow_level) snprintf(val, sizeof val, "%d", glow_level); else snprintf(val, sizeof val, "OFF"); break;
        case MI_WIDTH:  snprintf(val, sizeof val, "%.1f", beam_px); break;
        case MI_BRIGHT: snprintf(val, sizeof val, "%.1f", gamma_gain); break;
        case MI_AUTOF:  snprintf(val, sizeof val, "%s", autofire_enabled ? "ON" : "OFF"); break;
        case MI_AFHZ:   snprintf(val, sizeof val, "%d/S", (int)autofire_hz); break;
        case MI_SENS:   snprintf(val, sizeof val, "%.2f", mouse_sens); break;
        case MI_INVERT: snprintf(val, sizeof val, "%s", invert_pitch ? "ON" : "OFF"); break;
        case MI_CONTROLS: snprintf(val, sizeof val, "ENTER"); break;
        default: val[0] = '\0'; break;
        }
        if (i == menu_sel) {
            vfont_text(vx - 24.0f, y, sc, C_SEL, "<");
            vfont_text(vx, y, sc, C_SEL, val);
            vfont_text(vx + vfont_width(sc, val) + 10.0f, y, sc, C_SEL, ">");
        } else {
            vfont_text(vx, y, sc, C_VALUE, val);
        }
    }

    vfont_text(-vfont_width(2.2f, "ARROWS: ADJUST   ENTER: SELECT   F1/ESC: CLOSE") * 0.5f,
               -285.0f, 2.2f, C_DIM,
               "ARROWS: ADJUST   ENTER: SELECT   F1/ESC: CLOSE");
}

/* ------------------------------------------------------------------ */
/* audio, time, storage                                                */
/* ------------------------------------------------------------------ */

static int audio_open_ok, audio_peak;
static unsigned long audio_frames, audio_clipped;
static FILE *wav_file;                  /* --wav FILE: everything pushed, 16-bit; stereo for the headset */

static void wav_header(FILE *f, unsigned long frames)
{
    uint8_t h[44];
    const unsigned ch = vr_wanted() ? 2 : 1;
    unsigned long bytes = frames * 2ul * ch, rate = SW_AUDIO_RATE, fmt = 16ul;
    #define PUT32(o, v) do { h[o] = (uint8_t)(v); h[o+1] = (uint8_t)((v) >> 8); h[o+2] = (uint8_t)((v) >> 16); h[o+3] = (uint8_t)((v) >> 24); } while (0)
    memcpy(h, "RIFF", 4); PUT32(4, 36ul + bytes); memcpy(h + 8, "WAVEfmt ", 8);
    PUT32(16, fmt); h[20] = 1; h[21] = 0; h[22] = (uint8_t)ch; h[23] = 0;
    PUT32(24, rate); PUT32(28, rate * 2ul * ch);
    h[32] = (uint8_t)(2 * ch); h[33] = 0; h[34] = 16; h[35] = 0;
    memcpy(h + 36, "data", 4); PUT32(40, bytes);
    #undef PUT32
    fseek(f, 0, SEEK_SET);
    fwrite(h, 1, sizeof h, f);
}

/* salle.wav, next to the exe (tools/make_hall_sound.py: 16 bits, stereo, 22050 Hz); without it the hall is silent */
static void load_hall(void)
{
    static short *pcm;
    char path[MAX_PATH + 16];
    FILE *f;
    long size;
    snprintf(path, sizeof path, "%ssalle.wav", exe_dir);
    if (pcm || hall_volume <= 0) return;
    f = fopen(path, "rb");
    if (!f) { LOG_ERROR("no %s: the arcade is silent", path); return; }
    fseek(f, 0, SEEK_END);
    size = (ftell(f) - 44) / 4;
    if (size > 0 && (pcm = (short *)malloc((size_t)size * 4)) != NULL) {
        fseek(f, 44, SEEK_SET);
        size = (long)fread(pcm, 4, (size_t)size, f);
        if (size > 0) vr_sound_hall(pcm, (int)size, 0.10f * (float)hall_volume / 100);
    }
    fclose(f);
}

int plat_audio_open(int sample_rate)
{
    if (vr_wanted()) {
        vr_sound_init(sample_rate, getenv("RELIEF_CABINE") ? VR_SOUND_CABINET : VR_SOUND_SPACE);
        if (getenv("RELIEF_CABINE")) load_hall();
    }
    if (turbo || master_volume <= 0) return -1;
    if (stream_open(sample_rate, vr_wanted() ? 2 : 1) != 0) {
        LOG_ERROR("audio: stream_open(%d Hz) failed; no sound", sample_rate);
        return -1;
    }
    stream_set_volume(hidden_mode ? 0 : mixer_percent_to_byte(master_volume));
    audio_open_ok = 1;
    return 0;
}

void plat_audio_push(const int16_t *pcm, int frames)
{
    const int ch = vr_wanted() ? 2 : 1;
    int i;
    for (i = 0; i < frames * ch; i++) {
        int v = pcm[i] < 0 ? -(int)pcm[i] : (int)pcm[i];
        if (v > audio_peak) audio_peak = v;
        if (v >= 32767) audio_clipped++;
    }
    if (wav_file) fwrite(pcm, 2 * (size_t)ch, (size_t)frames, wav_file);
    audio_frames += (unsigned long)frames;
    /* stream_push truncates anything over STREAM_BLOCK_FRAMES and drops the
       rest; the pump hands over up to 2048 frames whenever a loop iteration
       covers more than ~11.6 ms, so feed it in block-sized slices. */
    if (audio_open_ok) {
        while (frames > 0) {
            int n = frames > STREAM_BLOCK_FRAMES ? STREAM_BLOCK_FRAMES : frames;
            stream_push(pcm, n);
            pcm += n * ch;
            frames -= n;
        }
    }
}

void plat_vr_place(int src, const float at[3]) { vr_sound_place(src, at); }

void plat_vr_audio(const float *const src[PLAT_VR_SOURCES], int frames)
{
    static float ears[2 * 2048];
    static int16_t pcm[2 * 2048];
    if (frames > 2048) frames = 2048;
    vr_sound(src, frames, ears);
    for (int i = 0; i < frames * 2; i++) pcm[i] = (int16_t)(ears[i] * 32767);
    plat_audio_push(pcm, frames);
}

void plat_vr_yoke(int yaw, int pitch)
{
    vr_yoke((float)(yaw - 128) / 127, (float)(pitch - 128) / 127);      /* the machine counts up when the grips are pulled back */
}

void plat_audio_close(void)
{
    stream_close();
    audio_open_ok = 0;
}

double plat_now_ms(void)
{
    LARGE_INTEGER cnt;
    static LARGE_INTEGER freq;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&cnt);
    return (double)cnt.QuadPart * 1000.0 / (double)freq.QuadPart;
}

int plat_nvram_read(void *buf, unsigned len)
{
    size_t got;
    FILE *f;
    if (no_nvram) return 1;
    f = fopen(path_nv, "rb");
    if (!f) { LOG_INFO("NOVRAM: no %s, a blank chip", path_nv); return 1; }
    got = fread(buf, 1, len, f);
    fclose(f);
    LOG_INFO("NOVRAM: read %s (%u bytes)", path_nv, (unsigned)got);
    return got == len ? 0 : 1;
}

int plat_nvram_write(const void *buf, unsigned len)
{
    FILE *f;
    if (no_nvram) return 0;
    f = fopen(path_nv, "wb");
    if (!f) { LOG_ERROR("NOVRAM: cannot write %s", path_nv); return 1; }
    fwrite(buf, 1, len, f);
    fclose(f);
    LOG_INFO("NOVRAM: wrote %s", path_nv);
    return 0;
}

void plat_log(const char *text) { LOG_INFO("%s", text); }

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */

#ifdef TRILOGY
static const char *menu_test;
#endif

static int parse_args(void)
{
    int i;
    for (i = 1; i < __argc; i++) {
        const char *a = __argv[i];
        if (!strcmp(a, "--shot") && i + 2 < __argc && n_shots < MAX_SHOTS) {
            shots[n_shots].by_picture = __argv[i + 1][0] == 'p';
            shots[n_shots].pass = strtoul(__argv[i + 1] + shots[n_shots].by_picture, NULL, 0);
            snprintf(shots[n_shots].path, sizeof shots[n_shots].path, "%s", __argv[i + 2]);
            n_shots++;
            i += 2;
        } else if (!strcmp(a, "--shot-size") && i + 1 < __argc) {
            if (sscanf(__argv[++i], "%dx%d", &shot_w, &shot_h) != 2 || shot_w < 16 || shot_h < 16) { shot_w = 960; shot_h = 720; }
        } else if (!strcmp(a, "--game") && i + 1 < __argc) {
            game_esb = !strcmp(__argv[++i], "esb");
            app_name = game_esb ? "The Empire Strikes Back" : "Star Wars";
        } else if (!strcmp(a, "--rev") && i + 1 < __argc) rev_cli = atoi(__argv[++i]);
        else if (!strcmp(a, "--romdir") && i + 1 < __argc) snprintf(romdir_cli, sizeof romdir_cli, "%s", __argv[++i]);
        else if (!strcmp(a, "--script") && i + 1 < __argc) snprintf(script_path, sizeof script_path, "%s", __argv[++i]);
        else if (!strcmp(a, "--stats") && i + 1 < __argc) snprintf(stats_path, sizeof stats_path, "%s", __argv[++i]);
        else if (!strcmp(a, "--wav") && i + 1 < __argc) {
            wav_file = fopen(__argv[++i], "wb");
            if (wav_file) wav_header(wav_file, 0);
        }
#ifdef TRILOGY
        else if (!strcmp(a, "--menu-test") && i + 1 < __argc) menu_test = __argv[++i];
#endif
        else if (!strcmp(a, "--turbo")) turbo = 1;
        else if (!strcmp(a, "--hidden")) hidden_mode = 1;
        else if (!strcmp(a, "--test")) test_cli = 1;
        else if (!strcmp(a, "--no-nvram")) no_nvram = 1;
        else if (!strcmp(a, "--nvram") && i + 1 < __argc) snprintf(nv_override, sizeof nv_override, "%s", __argv[++i]);
        else if (!strcmp(a, "--quit-after-ms") && i + 1 < __argc) quit_after_ms = atof(__argv[++i]);
        else if (!strcmp(a, "--passes") && i + 1 < __argc) quit_after_passes = strtoul(__argv[++i], NULL, 0);
        else return 1;
    }
    if (n_shots > 0) turbo = 1;
    if ((turbo || hidden_mode || script_path[0]) && !nv_override[0]) no_nvram = 1;
    for (i = 1; i < n_shots; i++) {
        int j = i;
        while (j > 0 && shots[j - 1].by_picture == shots[j].by_picture && shots[j - 1].pass > shots[j].pass) {
            shot_req t = shots[j]; shots[j] = shots[j - 1]; shots[j - 1] = t;
            j--;
        }
    }
    return 0;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int iCmdShow)
{
    sw_app_opts o;
    sw_app_stats st, st0;
    double t_start, stat_t;
    unsigned long frames0 = 0;
    (void)hInstance; (void)hPrevInstance; (void)lpCmdLine; (void)iCmdShow;

#ifdef TRILOGY
    if (__argc == 2 && !strcmp(__argv[1], "--headset")) return vr_headset() ? 0 : 1;     /* the menu asks, see probe_thread */
#endif
    if (parse_args()) {
        MessageBoxA(NULL,
            "usage: [--rev 1|2] [--romdir DIR] [--test]\n"
            "                  [--nvram FILE] [--no-nvram]\n"
            "  testing:        [--script FILE] [--passes N] [--quit-after-ms MS] [--turbo] [--hidden]\n"
            "                  [--shot PASS FILE.png]... [--shot-size WxH] [--stats FILE] [--wav FILE]",
            APP_NAME, MB_OK);
        return 2;
    }
#ifdef TRILOGY
    if (__argc == 1) return selector_main(hInstance, NULL);      /* no game named: the selection page */
    if (menu_test) return selector_main(hInstance, menu_test);
#endif
    if (plat_init()) { log_close(); return 1; }

    memset(&o, 0, sizeof o);
    o.rev = rev_cli == 1 ? 1 : 2;
    o.rom_dir = path_roms;
    o.script = script_path[0] ? script_path : NULL;
    o.turbo = turbo;
    o.pokey_volume = pokey_volume;
    o.speech_volume = speech_volume;
    LOG_INFO("machine: %s, ROM revision %d, images in %s", sw_app_name(), o.rev, path_roms);
    if (sw_app_init(&o)) {
        msg_box(APP_NAME, sw_app_error());
        plat_shutdown();
        return 1;
    }

    t_start = stat_t = plat_now_ms();
    sw_app_get_stats(&st0);

    while (!g_quit) {
        double now;
        if (!turbo) pump_messages();
        if (g_quit) break;
        now = plat_now_ms();
        if (menu_active && !turbo && !hidden_mode) {
            plat_inputs in;          /* paused: the machine stands still, a coin still closes the menu */
            plat_input_poll(&in);
        } else
            sw_app_run(now);
        sw_app_get_stats(&st);

        while (shots_done < n_shots && (shots[shots_done].by_picture ? st.pictures : st.passes) >= shots[shots_done].pass) {
            int rc = (app_frame(now), save_shot(shots[shots_done].path));   /* with smoothing, the smoothed picture */
            LOG_INFO("shot: pass %lu (PHASE $%02X, %d vectors) -> %s %s", st.passes, st.phase, last_nsegs,
                     shots[shots_done].path, rc ? "FAILED" : "ok");
            shots_done++;
        }
        if (n_shots > 0 && shots_done >= n_shots && !quit_after_passes) g_quit = 1;
        if (quit_after_passes && st.passes >= quit_after_passes) g_quit = 1;
        if (st.script_ended) g_quit = 1;
        if (quit_after_ms > 0.0 && now - t_start >= quit_after_ms) g_quit = 1;

        if (!turbo) {
            if (!hidden_mode) menu_update();
            if (menu_active || !app_frame(now))      /* smoothing draws one picture per refresh itself */
                if (hWnd && !hidden_mode && (present_pending || present_monitor || menu_active)) present_now();
            if (now - stat_t >= 1000.0) {
                char s[400];
                double dt = (now - stat_t) / 1000.0;
                snprintf(s, sizeof s, "%s (%s)  %.1f pictures/s  machine/wall %.3f  %.1f passes/s  %.1f IRQ/s  "
                         "%d vectors  PHASE $%02X%s%s",
                         APP_NAME, sw_app_name(),
                         (double)(n_frames_in - frames0) / dt, (double)(st.cycles - st0.cycles) / 1512000.0 / dt,
                         (double)(st.passes - st0.passes) / dt, (double)(st.irqs - st0.irqs) / dt, st.points, st.phase,
                         test_latch ? "  SELF TEST SWITCH ON" : "", sndtest_latch ? "  SOUND TEST ON" : "");
                if (!hidden_mode) set_window_title(s);
                {
                    char ss[160];
                    stream_stats(ss, sizeof ss);
                    if (!strstr(ss, " 0 starved") || !strstr(ss, " 0 flushed"))
                        LOG_INFO("%s", ss);
                }
                stat_t = now;
                st0 = st;
                frames0 = n_frames_in;
            }
            Sleep(1);
        }
    }

    sw_app_get_stats(&st);
    {
        double wall = (plat_now_ms() - t_start) / 1000.0;
        char s[700];
        snprintf(s, sizeof s,
                 "machine %s\npasses %lu\ncycles %llu\nseconds %.3f\nwall %.3f\npictures %lu\nirqs %lu\nirqs_lost %lu\n"
                 "resets %lu\nwatchdog_bites %lu\nsound_resets %lu\nswi %lu\nphase %02X\nvectors %lu\nvectors_clipped %lu\n"
                 "audio_frames %lu\naudio_peak %d\naudio_clipped %lu\n",
                 sw_app_name(), st.passes, (unsigned long long)st.cycles, (double)st.cycles / 1512000.0, wall,
                 st.pictures, st.irqs, st.irqs_lost, st.resets, st.watchdog_bites, st.snd_resets, st.swi, st.phase,
                 seg_total, seg_clipped, audio_frames, audio_peak, audio_clipped);
        if (wav_file) { wav_header(wav_file, audio_frames); fclose(wav_file); }
        LOG_INFO("exit:\n%s", s);
        if (stats_path[0]) {
            FILE *f = fopen(stats_path, "w");
            if (f) { fputs(s, f); fclose(f); }
        }
    }
    sw_app_exit();
    plat_shutdown();
    return 0;
}
