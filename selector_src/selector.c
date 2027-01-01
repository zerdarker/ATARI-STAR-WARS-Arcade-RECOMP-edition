/* selector.c - the game selection page: two framed title logos drawn with
 * the games' own vector beam, in the style of the 1983/1985 attract modes.
 *
 * The logos are not stored here: on first run each game draws its attract
 * mode hidden and fast (--turbo --hidden --shot pN logo.vec), and the
 * selector keeps the title's blue/cyan strokes from that picture.  So this
 * program carries no ROM data, like the games themselves.
 *
 * Files next to the exe: selection.ini, selection.log, logos\gameN.vec.
 * Picks with arrows / mouse / stick, plays with Enter / click / any button,
 * comes back here when the game quits; Esc leaves.
 *
 * VR MODE opens the choice of the game in VR, then how to play it, both drawn as
 * the inside of the cabinet: the game on its screen, or all around.  A choice starts Virtual Desktop on this
 * PC if it is not running, waits for the headset and starts the game in it.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "framework.h"
#include "sys_gl.h"
#include "rawinput.h"
#include "joystick.h"
#include "vector_draw.h"
#include "mat4.h"
#include "ini.h"
#include "colordefs.h"
#include <mmsystem.h>
#include <winhttp.h>
#include <tlhelp32.h>
#include "miniz.h"
#include "cabinet_lines.h"
#pragma comment(lib, "winmm.lib")

#define PIC_HH 300.0f
#define PIC_HW (PIC_HH * 16.0f / 9.0f)

/* ---- window: the platform layer (plat_win.c) owns the framework globals,
 * fullscreen and win_get_window(); this page lends it its own window ---- */
static HWND hWnd;
static int  g_quit;
void plat_set_window(HWND h);
int KeyCheck(int k) { return key[k]; }

static float beam_proj[16];
static float beam_px = 2.0f;

static void update_beam_width(void)
{
    double vw = (double)SCREEN_W, span = (double)PIC_HW * 2.0;
    if ((double)SCREEN_H * DESIGN_W < vw * DESIGN_H) vw = (double)SCREEN_H * DESIGN_W / (double)DESIGN_H;
    if (vw < 1.0) vw = 1.0;
    beam_set_smoothing((float)(span / vw));
    beam_set_linewidth((float)((beam_px - 1.0) * span / (double)DESIGN_W + span / vw));
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_SIZE:
        if (LOWORD(lParam) && HIWORD(lParam)) {
            SCREEN_W = LOWORD(lParam);
            SCREEN_H = HIWORD(lParam);
            ViewOrthoScaled(SCREEN_W, SCREEN_H, DESIGN_W, DESIGN_H);
            update_beam_width();
        }
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE) memset(key, 0, sizeof key);
        return 0;
    case WM_SYSKEYDOWN:
        if (wParam == VK_RETURN && (lParam & (1 << 29))) { ToggleFullscreen(); return 0; }
        return DefWindowProc(hwnd, message, wParam, lParam);
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT) { SetCursor(NULL); return 1; }
        return DefWindowProc(hwnd, message, wParam, lParam);
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: ValidateRect(hwnd, NULL); return 0;
    case WM_CLOSE: g_quit = 1; return 0;
    case WM_INPUT:
        RawInput_ProcessInput(hwnd, wParam, lParam);
        return DefWindowProc(hwnd, message, wParam, lParam);
    case WM_DEVICECHANGE:
        joystick_device_change();
        return DefWindowProc(hwnd, message, wParam, lParam);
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

/* ---- stroke text, the games' options-menu font ---- */
typedef struct { char c; const char *s; } vglyph;
static const vglyph vfont[] = {
    { 'A', "00 04 26 44 40 , 02 42" }, { 'B', "00 06 36 45 44 33 42 41 30 00 , 03 33" },
    { 'C', "46 16 05 01 10 40" }, { 'D', "00 06 36 45 41 30 00" }, { 'E', "46 06 00 40 , 03 23" },
    { 'F', "46 06 00 , 03 23" }, { 'G', "46 16 05 01 10 40 43 23" }, { 'H', "00 06 , 40 46 , 03 43" },
    { 'I', "10 30 , 20 26 , 16 36" }, { 'J', "01 10 30 41 46 , 26 46" }, { 'K', "00 06 , 46 03 40" },
    { 'L', "06 00 40" }, { 'M', "00 06 24 46 40" }, { 'N', "00 06 40 46" },
    { 'O', "10 01 05 16 36 45 41 30 10" }, { 'P', "00 06 36 45 44 33 03" },
    { 'Q', "10 01 05 16 36 45 41 30 10 , 22 40" }, { 'R', "00 06 36 45 44 33 03 , 13 40" },
    { 'S', "01 10 30 41 42 33 13 04 05 16 36 45" }, { 'T', "06 46 , 20 26" },
    { 'U', "06 01 10 30 41 46" }, { 'V', "06 20 46" }, { 'W', "06 10 23 30 46" },
    { 'X', "00 46 , 06 40" }, { 'Y', "06 23 46 , 23 20" }, { 'Z', "06 46 00 40" },
    { '0', "10 01 05 16 36 45 41 30 10" }, { '1', "10 30 , 20 26 15" }, { '2', "05 16 36 45 43 00 40" },
    { '3', "06 46 24 33 42 41 30 10 01" }, { '4', "30 36 02 42" }, { '5', "46 06 03 33 42 41 30 10 01" },
    { '6', "45 36 16 05 01 10 30 41 42 33 13 02" }, { '7', "06 46 10" },
    { '8', "13 04 05 16 36 45 44 33 13 02 01 10 30 41 42 33" }, { '9', "01 10 30 41 45 36 16 05 04 13 33 42" },
    { ':', "21 22 , 24 25" }, { '.', "20 21" }, { '-', "03 43" }, { '/', "00 46" },
    { '<', "45 13 41" }, { '>', "05 33 01" }, { 0, NULL }
};

static void vfont_char(float x, float y, float sc, rgb_t col, char c)
{
    const char *p = NULL;
    float px = 0.0f, py = 0.0f;
    int have = 0, i;
    for (i = 0; vfont[i].s; i++)
        if (vfont[i].c == c) { p = vfont[i].s; break; }
    if (!p) return;
    while (*p) {
        if (*p == ' ') { p++; continue; }
        if (*p == ',') { have = 0; p++; continue; }
        {
            float nx = x + (float)(p[0] - '0') * sc, ny = y + (float)(p[1] - '0') * sc;
            if (have) beam_add_line_w(px, py, nx, ny, 0xFF, col, sc * 0.22f);
            px = nx; py = ny; have = 1;
            p += 2;
        }
    }
}

static void vfont_center(float cx, float y, float sc, rgb_t col, const char *s)
{
    float x = cx - (float)strlen(s) * 3.0f * sc;
    for (; *s; s++, x += 6.0f * sc) vfont_char(x, y, sc, col, *s);
}

/* ---- the games ---- */
typedef struct { float x0, y0, x1, y1; rgb_t rgb; int z; } lseg;
typedef struct {
    char title[64], exe[MAX_PATH], logo[MAX_PATH];
    const char *id;                         /* --game starwars / esb: this same exe runs it */
    int  picture;                          /* the attract picture that shows the title */
    lseg *seg; int n;
    float cx, cy, half_w, half_h;           /* the logo's bounding box */
} game;

static game games[2];
static char exe_dir[MAX_PATH];

/* Run exe from its own folder; wait_ms: 0 = do not wait, INFINITE = until it quits. Returns its exit code. */
static int run_game(const char *exe, const char *args, DWORD wait_ms)
{
    char cmd[2 * MAX_PATH + 128], dir[MAX_PATH], *slash;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD code = 0;
    snprintf(dir, sizeof dir, "%s", exe);
    slash = strrchr(dir, '\\');
    if (slash) *slash = '\0';
    snprintf(cmd, sizeof cmd, "\"%s\" %s", exe, args);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi)) {
        LOG_ERROR("cannot start %s (error %lu)", exe, GetLastError());
        return 1;
    }
    if (wait_ms && WaitForSingleObject(pi.hProcess, wait_ms) == WAIT_TIMEOUT)
        TerminateProcess(pi.hProcess, 1);
    if (wait_ms) { WaitForSingleObject(pi.hProcess, 2000); GetExitCodeProcess(pi.hProcess, &code); }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)code;
}

/* The title strokes of an attract picture: blue or cyan, below the score line. */
static void load_logo(game *g)
{
    FILE *f;
    char line[160];
    float x0, y0, x1, y1, minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
    unsigned rgb;
    int z, cap = 0;

    if (GetFileAttributesA(g->logo) == INVALID_FILE_ATTRIBUTES) {
        char args[MAX_PATH + 64];
        snprintf(args, sizeof args, "--game %s --turbo --hidden --no-nvram --shot p%d \"%s\"", g->id, g->picture, g->logo);
        LOG_INFO("drawing the logo of %s: %s %s", g->title, g->exe, args);
        run_game(g->exe, args, 60000);
    }
    f = fopen(g->logo, "r");
    if (!f) { LOG_ERROR("no logo for %s (%s)", g->title, g->logo); return; }
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "%f %f %f %f %x %d", &x0, &y0, &x1, &y1, &rgb, &z) != 6) continue;
        if ((rgb != 0xFF0000 && rgb != 0xFFFF00) || y0 > 200.0f || y1 > 200.0f
            || (x0 == x1 && y0 == y1)) continue;       /* blue, cyan; the dots are stars */
        if (g->n == cap) {
            lseg *p = (lseg *)realloc(g->seg, sizeof(lseg) * (size_t)(cap = cap ? cap * 2 : 256));
            if (!p) break;
            g->seg = p;
        }
        g->seg[g->n].x0 = x0; g->seg[g->n].y0 = y0; g->seg[g->n].x1 = x1; g->seg[g->n].y1 = y1;
        g->seg[g->n].rgb = (rgb_t)rgb | 0xFF000000u; g->seg[g->n].z = z;
        g->n++;
        minx = fminf(minx, fminf(x0, x1)); maxx = fmaxf(maxx, fmaxf(x0, x1));
        miny = fminf(miny, fminf(y0, y1)); maxy = fmaxf(maxy, fmaxf(y0, y1));
    }
    fclose(f);
    if (g->n) {
        g->cx = (minx + maxx) * 0.5f; g->cy = (miny + maxy) * 0.5f;
        g->half_w = (maxx - minx) * 0.5f; g->half_h = (maxy - miny) * 0.5f;
    }
    LOG_INFO("%s: %d logo strokes", g->title, g->n);
}

/* The music of each game's VR menu, recorded from the game itself on first run: the script sends the
 * sound board the tunes. Star Wars: what a new game plays in a row, $24 (main theme), $25 (theme, type B),
 * $1E (descent to the Death Star); the attract mode's own is the cantina band. Empire: $2B, the imperial march. */
static const struct { const char *file, *game, *script; int passes, least, rest; } tunes[2] = {
    { "opening-vr", "starwars", "80 poke 0x4400 0x24\n300 poke 0x4400 0x25\n520 poke 0x4400 0x1E\n", 750, 20, 150 },
    { "march-vr", "esb", "390 poke 0x4400 0x00\n400 poke 0x4400 0x2B\n", 1950, 40, 3000 } };    /* rest: the longest silence kept, ms: the march has its own */
static char music_path[2][MAX_PATH];

static void put_le(FILE *f, unsigned v, int n) { while (n--) { fputc((int)(v & 0xFF), f); v >>= 8; } }

static void write_wav(const char *path, const short *pcm, size_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fwrite("RIFF", 1, 4, f); put_le(f, 36u + (unsigned)n * 2u, 4);
    fwrite("WAVEfmt ", 1, 8, f); put_le(f, 16, 4); put_le(f, 1, 2); put_le(f, 1, 2);
    put_le(f, 44100, 4); put_le(f, 88200, 4); put_le(f, 2, 2); put_le(f, 16, 2);
    fwrite("data", 1, 4, f); put_le(f, (unsigned)n * 2u, 4);
    fwrite(pcm, 2, n, f);
    fclose(f);
}

static void prepare_music(int g)
{
    char raw[MAX_PATH], script[MAX_PATH], args[3 * MAX_PATH];
    FILE *f;
    long size;
    short *pcm;
    size_t n, a, b, k, quiet = 0;
    const size_t rest = (size_t)tunes[g].rest * 441 / 10;
    int peak = 1;
    float low = 0;

    snprintf(music_path[g], sizeof music_path[g], "%slogos\\%s.wav", exe_dir, tunes[g].file);
    if (GetFileAttributesA(music_path[g]) != INVALID_FILE_ATTRIBUTES) return;
    snprintf(raw, sizeof raw, "%slogos\\attract.wav", exe_dir);
    snprintf(script, sizeof script, "%slogos\\theme.txt", exe_dir);
    f = fopen(script, "w");
    if (!f) return;
    fputs(tunes[g].script, f);
    fclose(f);
    snprintf(args, sizeof args, "--game %s --turbo --hidden --no-nvram --script \"%s\" --wav \"%s\" --passes %d", tunes[g].game, script, raw, tunes[g].passes);
    LOG_INFO("recording the menu music: %s", args);
    run_game(games[g].exe, args, 120000);
    DeleteFileA(script);

    f = fopen(raw, "rb");
    if (!f) { LOG_ERROR("no recording %s", raw); return; }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    n = size > 44 ? (size_t)(size - 44) / 2 : 0;
    pcm = (short *)malloc(n * 2 + 44100 * 6);
    if (pcm) { fseek(f, 44, SEEK_SET); n = fread(pcm, 2, n, f); }
    fclose(f);
    DeleteFileA(raw);
    if (!pcm) return;
    for (a = 0; a < n && abs(pcm[a]) <= 300; a++) {}
    for (b = 0, k = a; k < n; k++) {                           /* the waits between the parts go */
        if (abs(pcm[k]) > 300 && quiet > rest && b < rest + 44100 * 3) b = 0;    /* that was the power-on noise */
        quiet = abs(pcm[k]) > 300 ? 0 : quiet + 1;
        if (quiet <= rest) pcm[b++] = pcm[k];
    }
    b -= quiet < rest ? quiet : rest;
    if (b < (size_t)(44100 * tunes[g].least)) { LOG_ERROR("the theme was not in the recording"); free(pcm); return; }
    n = b;
    for (k = 0; k < n; k++) {                                  /* more bass: 1.5 times what lies below 120 Hz, added */
        low += ((float)pcm[k] - low) * 0.017f;
        pcm[k] = (short)(((float)pcm[k] + 1.5f * low) * 0.4f);
        if (abs(pcm[k]) > peak) peak = abs(pcm[k]);
    }
    for (k = 0; k < n; k++) pcm[k] = (short)(pcm[k] * 6500 / peak);
    for (k = 0; k < 44100; k++) pcm[n++] = 0;                 /* a breath between two loops */
    write_wav(music_path[g], pcm, n);
    free(pcm);
    LOG_INFO("menu music: %.1f s", (double)n / 44100.0);
}

static int music_on, music_wanted = -1;      /* the game whose music has to wait for its recording, -1 = none */
static volatile LONG music_ready[2];

static DWORD WINAPI music_thread(LPVOID unused)
{
    (void)unused;
    for (int g = 0; g < 2; g++) {
        prepare_music(g);
        InterlockedExchange(&music_ready[g], GetFileAttributesA(music_path[g]) != INVALID_FILE_ATTRIBUTES);
    }
    return 0;
}

static void music(int g)                 /* -1 = silence */
{
    music_wanted = g >= 0 && !music_ready[g] ? g : -1;        /* still being recorded: starts when it is there */
    if (!music_on || music_wanted >= 0) return;
    if (g >= 0) PlaySoundA(music_path[g], NULL, SND_FILENAME | SND_ASYNC | SND_LOOP | SND_NODEFAULT);
    else PlaySoundA(NULL, NULL, 0);
}

static void load_games(void)
{
    static const char *const sec[2] = { "game1", "game2" };
    static const char *const def_title[2] = { "STAR WARS - 1983", "THE EMPIRE STRIKES BACK - 1985" };
    static const char *const id[2] = { "starwars", "esb" };
    static const int def_picture[2] = { 580, 590 };
    char dir[MAX_PATH];
    int i;

    snprintf(dir, sizeof dir, "%slogos", exe_dir);
    CreateDirectoryA(dir, NULL);
    for (i = 0; i < 2; i++) {
        game *g = &games[i];
        char *s = get_config_string(sec[i], "title", def_title[i]);
        snprintf(g->title, sizeof g->title, "%s", s ? s : def_title[i]);
        set_config_string(sec[i], "title", g->title);
        if (s) free(s);
        GetModuleFileNameA(NULL, g->exe, sizeof g->exe);
        g->id = id[i];
        g->picture = get_config_int(sec[i], "logo_picture", def_picture[i]);
        set_config_int(sec[i], "logo_picture", g->picture);
        snprintf(g->logo, sizeof g->logo, "%s\\game%d.vec", dir, i + 1);
        load_logo(g);
    }
}

/* ---- GitHub page and update ---- */
#define TRILOGY_VERSION "2.0"
#ifndef REPO
#define REPO            "zerdarker/ATARI-STAR-WARS-Arcade-RECOMP-edition"
#endif
static char status_msg[96];

static void open_github(void)
{
    ShellExecuteA(NULL, "open", "https://github.com/" REPO, NULL, NULL, SW_SHOWNORMAL);
}

/* HTTPS GET; *out is malloc'd and 0-terminated.  0 = ok. */
static int https_get(const char *url, char **out, size_t *len)
{
    wchar_t host[256], path[2048];
    const char *h = strstr(url, "://"), *slash;
    HINTERNET s = NULL, c = NULL, r = NULL;
    DWORD code = 0, sz = sizeof code, n;
    size_t cap = 1 << 16;
    int rc = 1;
    if (!h) return 1;
    h += 3;
    slash = strchr(h, '/');
    if (!slash || slash - h > 255) return 1;
    MultiByteToWideChar(CP_UTF8, 0, h, (int)(slash - h), host, 255);
    host[slash - h] = 0;
    MultiByteToWideChar(CP_UTF8, 0, slash, -1, path, 2048);
    *out = (char *)malloc(cap);
    *len = 0;
    if (!*out) return 1;
    s = WinHttpOpen(L"AtariStarWarsArcadeRE/" TRILOGY_VERSION, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0);
    if (s) c = WinHttpConnect(s, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (c) r = WinHttpOpenRequest(c, L"GET", path, NULL, NULL, NULL, WINHTTP_FLAG_SECURE);
    if (r && WinHttpSendRequest(r, L"Accept: application/vnd.github+json\r\n", (DWORD)-1, NULL, 0, 0, 0) &&
        WinHttpReceiveResponse(r, NULL) &&
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &sz, NULL) &&
        code == 200) {
        rc = 0;
        while (WinHttpQueryDataAvailable(r, &n) && n) {
            if (*len + n + 1 > cap) {
                char *m = (char *)realloc(*out, cap = (*len + n + 1) * 2);
                if (!m) { rc = 1; break; }
                *out = m;
            }
            if (!WinHttpReadData(r, *out + *len, n, &n)) { rc = 1; break; }
            *len += n;
        }
        (*out)[*len] = 0;
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    if (rc) { free(*out); *out = NULL; }
    return rc;
}

/* 1 = version a is newer than b ("1.10" > "1.2": compared as numbers) */
static int newer(const char *a, const char *b)
{
    int a1 = 0, a2 = 0, a3 = 0, b1 = 0, b2 = 0, b3 = 0;
    sscanf(a, "%d.%d.%d", &a1, &a2, &a3);
    sscanf(b, "%d.%d.%d", &b1, &b2, &b3);
    return a1 != b1 ? a1 > b1 : a2 != b2 ? a2 > b2 : a3 > b3;
}

/* The latest GitHub release: its tag (without a leading v) and its zip.  0 = ok. */
static int latest_release(char tag[32], char url[1024])
{
    char *json = NULL;
    size_t len;
    const char *p, *q;
    tag[0] = url[0] = 0;
    if (https_get("https://api.github.com/repos/" REPO "/releases/latest", &json, &len)) return 1;
    p = strstr(json, "\"tag_name\"");
    if (p && (p = strchr(p + 10, '"')) != NULL) {
        q = strchr(++p, '"');
        if (*p == 'v' || *p == 'V') p++;
        if (q && q > p && q - p < 31) { memcpy(tag, p, (size_t)(q - p)); tag[q - p] = 0; }
    }
    for (p = json; (p = strstr(p, "\"browser_download_url\"")) != NULL; p = q) {
        p = strchr(p + 22, '"');
        if (!p || !(q = strchr(++p, '"'))) break;
        if (q - p > 4 && q - p < 1024 && !_strnicmp(q - 4, ".zip", 4)) {
            memcpy(url, p, (size_t)(q - p));
            url[q - p] = 0;
            break;
        }
    }
    free(json);
    return !tag[0];
}

/* At startup, in the background: is there a newer release?  The page makes the
 * UPDATE button blink when there is. */
static volatile LONG update_ready;
static char new_version[32];

static DWORD WINAPI check_thread(LPVOID unused)
{
    char tag[32], url[1024];
    (void)unused;
    int rc = latest_release(tag, url);
    LOG_INFO("update check: %s (latest %s, this %s)", rc ? "no answer" : "ok", tag, TRILOGY_VERSION);
    if (!rc && newer(tag, TRILOGY_VERSION)) {
        snprintf(new_version, sizeof new_version, "%s", tag);
        InterlockedExchange(&update_ready, 1);
    }
    return 0;
}

/* Checks the latest GitHub release; if newer, puts its AtariStarWarsArcadeRE.exe in
 * place of this one (the caller restarts).  ROMs, settings and scores are
 * untouched.  shortcut: trusts GitHub over HTTPS, no signature check; sign the
 * exe to do better. */
/* What VR needs beside the exe. An update from 1.15 or older only replaces the exe: UPDATE then fetches these. */
static const char *const vr_files[] = { "openxr_loader.dll", "cabine.bin", "ecrans.bin", "salle.wav" };
enum { N_VR_FILES = sizeof vr_files / sizeof *vr_files };
static int vr_missing;

static int look_for_vr_files(void)
{
    vr_missing = 0;
    for (int i = 0; i < N_VR_FILES; i++) vr_missing |= GetFileAttributesA(vr_files[i]) == INVALID_FILE_ATTRIBUTES;
    return vr_missing;
}

/* the VR files of a release's zip, each swapped in whole; 0 = ok */
static int unpack_vr_files(mz_zip_archive *z)
{
    int bad = 0;
    for (mz_uint i = 0; i < mz_zip_reader_get_num_files(z); i++) {
        char name[512], part[64];
        mz_zip_reader_get_filename(z, i, name, sizeof name);
        const char *base = strrchr(name, '/');
        base = base ? base + 1 : name;
        for (int k = 0; k < N_VR_FILES; k++) {
            if (_stricmp(base, vr_files[k])) continue;
            snprintf(part, sizeof part, "%s.new", vr_files[k]);
            if (!mz_zip_reader_extract_to_file(z, i, part, 0) || !MoveFileExA(part, vr_files[k], MOVEFILE_REPLACE_EXISTING)) {
                LOG_ERROR("update: %s could not be written", vr_files[k]);
                DeleteFileA(part);
                bad = 1;
            }
        }
    }
    return look_for_vr_files() || bad;
}

static int update(void)
{
    char *zipdata = NULL, tag[32], url[1024], self[MAX_PATH], old[MAX_PATH + 8], newp[MAX_PATH + 8];
    size_t zlen, n = 0;
    mz_zip_archive z;
    void *exe = NULL;
    mz_uint i;
    int ok = 0, vr_bad = 1;

    if (latest_release(tag, url)) {
        snprintf(status_msg, sizeof status_msg, "UPDATE CHECK FAILED");
        return 0;
    }
    const int new_exe = newer(tag, TRILOGY_VERSION);
    if (!new_exe && !look_for_vr_files()) {
        snprintf(status_msg, sizeof status_msg, "UP TO DATE - V" TRILOGY_VERSION);
        return 0;
    }
    LOG_INFO("update: %s from %s", tag, url);
    if (!url[0] || https_get(url, &zipdata, &zlen)) { snprintf(status_msg, sizeof status_msg, "DOWNLOAD FAILED"); return 0; }
    memset(&z, 0, sizeof z);
    if (mz_zip_reader_init_mem(&z, zipdata, zlen, 0)) {
        for (i = 0; i < mz_zip_reader_get_num_files(&z) && !exe; i++) {
            char name[512];
            size_t k;
            mz_zip_reader_get_filename(&z, i, name, sizeof name);
            k = strlen(name);
            if ((k >= 25 && !_stricmp(name + k - 25, "AtariStarWarsArcadeRE.exe")) ||
                (k >= 19 && !_stricmp(name + k - 19, "StarWarsTrilogy.exe")))   /* its name up to v1.4 */
                exe = mz_zip_reader_extract_to_heap(&z, i, &n, 0);
        }
        vr_bad = unpack_vr_files(&z);
        mz_zip_reader_end(&z);
    }
    free(zipdata);
    if (!new_exe) {
        mz_free(exe);
        snprintf(status_msg, sizeof status_msg, vr_bad ? "UPDATE FAILED" : "VR IS READY");
        return 0;
    }
    GetModuleFileNameA(NULL, self, sizeof self);
    snprintf(old, sizeof old, "%s.old", self);
    snprintf(newp, sizeof newp, "%s.new", self);
    if (exe && n > 100000) {
        FILE *f = fopen(newp, "wb");
        if (f) {
            int written = fwrite(exe, 1, n, f) == n;
            fclose(f);
            DeleteFileA(old);                       /* a running exe can be renamed, not overwritten */
            if (written && MoveFileA(self, old)) {
                ok = MoveFileA(newp, self);
                if (!ok) MoveFileA(old, self);
            }
        }
        DeleteFileA(newp);
    }
    mz_free(exe);
    if (!ok) { snprintf(status_msg, sizeof status_msg, "UPDATE FAILED"); return 0; }
    LOG_INFO("updated to %s, restarting", tag);
    return 1;
}

/* ---- the pages ---- */
enum { PAGE_GAMES, PAGE_VRGAMES, PAGE_VR };
enum { S_VR = 2, S_GITHUB = 3, S_UPDATE = 4, S_BACK = 2 };        /* what sel means after the two games / the two VR games or modes */
static int   page, sel, last_game, last_vr;
static int   vr_failed;                        /* the game could not start in the headset */
static int   waiting;                          /* the VR mode chosen + 1, while the headset is not there */
static float warp;                             /* the jump between two pages, 1 to 0 */
static volatile LONG headset = -1;             /* 1 = there, 0 = not, -1 = not asked yet */
static float mouse_x, mouse_y, mouse_shown;    /* the pointer, in picture units, and how long it still shows */

/* RELIEF_CABINE puts the flat picture on the cabinet's screen (cabine.bin) */
static const struct { const char *label, *about; int cabinet; } vr_modes[2] = {
    { "SCREEN 2D", "SIT IN THE ARCADE MACHINE AND PLAY ON ITS SCREEN", 1 },
    { "FULL VR", "NO MACHINE AND NO SCREEN - THE BATTLE IS ALL AROUND YOU", 0 },
};

static int vr_game;                            /* the game PAGE_VR is about */

typedef struct { float x, y, w, h; } zone;
static const zone zones[3][5] = {
    { { -215, 98, 400, 220 }, { 215, 98, 400, 220 }, { 0, -112, 900, 150 }, { -170, -226, 300, 32 }, { 170, -226, 300, 32 } },
    { { -234, 14, 440, 270 }, { 234, 14, 440, 270 }, { 0, -258, 150, 28 }, { 0 }, { 0 } },
    { { -235, -136, 260, 38 }, { 245, -136, 260, 38 }, { 0, -258, 150, 28 }, { 0 }, { 0 } },
};

static int zone_at(float x, float y)
{
    if (page == PAGE_VR && y > -116 && y < 160 && fabsf(x) < 470) return x > 0;       /* the drawings count too */
    for (int i = 0; i < 5; i++) {
        const zone *z = &zones[page][i];
        if (fabsf(x - z->x) < z->w * 0.5f && fabsf(y - z->y) < z->h * 0.5f) return i;
    }
    return -1;
}

/* ---- drawing ---- */
#define N_STARS 150
static float star_x[N_STARS], star_y[N_STARS], star_z[N_STARS];

#define C_RED    MAKE_RGB(255, 40, 40)
#define C_GREEN  MAKE_RGB(40, 255, 60)
#define C_YELLOW MAKE_RGB(255, 230, 50)
#define C_BLUE   MAKE_RGB(40, 60, 255)
#define C_CYAN   MAKE_RGB(40, 220, 255)
#define C_WHITE  MAKE_RGB(255, 255, 255)
#define C_ORANGE MAKE_RGB(255, 110, 20)
#define C_DIM    MAKE_RGB(190, 50, 50)
#define C_STEEL  MAKE_RGB(110, 122, 165)       /* the cabinet's black plastic */

static float frand(void) { return (float)rand() / (float)RAND_MAX; }

static rgb_t dim(rgb_t c, float k)
{
    k = k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k;
    return MAKE_RGB((int)(RGB_RED(c) * k), (int)(RGB_GREEN(c) * k), (int)(RGB_BLUE(c) * k));
}

static void ray(float x0, float y0, float x1, float y1, rgb_t c, float k, float w)     /* w: width in picture units */
{
    if (k > 0.02f) beam_add_line_w(x0, y0, x1, y1, 0xFF, dim(c, k), w * 0.5f);
}

static void shape(const float (*p)[2], int n, int shut, float mx, rgb_t c, float k, float w)      /* mx = -1: mirrored */
{
    for (int i = shut ? 0 : 1; i < n; i++) {
        const float *a = p[i ? i - 1 : n - 1], *b = p[i];
        ray(a[0] * mx, a[1], b[0] * mx, b[1], c, k, w);
    }
}

static void cut_box(const zone *z, float grow, float e, rgb_t c, float k, float w)
{
    const float a = z->w * 0.5f + grow, b = z->h * 0.5f + grow, x = z->x, y = z->y;
    const float p[8][2] = { { x - a + e, y - b }, { x + a - e, y - b }, { x + a, y - b + e }, { x + a, y + b - e },
                            { x + a - e, y + b }, { x - a + e, y + b }, { x - a, y + b - e }, { x - a, y - b + e } };
    shape(p, 8, 1, 1.0f, c, k, w);
}

static void stars(float dt)
{
    const float jump = warp > 0.0f ? 1.0f - fabsf(warp - 0.5f) * 2.0f : 0.0f;
    for (int i = 0; i < N_STARS; i++) {
        float sx, sy, z2;
        star_z[i] -= dt * (0.25f + 2.2f * jump);
        if (star_z[i] <= 0.05f) { star_x[i] = frand() * 2.0f - 1.0f; star_y[i] = frand() * 2.0f - 1.0f; star_z[i] = 1.0f; }
        sx = star_x[i] / star_z[i] * 300.0f;
        sy = star_y[i] / star_z[i] * 300.0f;
        if (fabsf(sx) > PIC_HW || fabsf(sy) > PIC_HH) { star_z[i] = 0.0f; continue; }
        z2 = star_z[i] + 0.004f + 0.3f * jump;
        ray(sx, sy, star_x[i] / z2 * 300.0f, star_y[i] / z2 * 300.0f, jump > 0.1f ? MAKE_RGB(150, 180, 255) : C_WHITE, 1.0f - star_z[i] * 0.85f, 1.4f);
    }
}

/* letters with depth: their sides run back towards (vx, vy), like the STAR WARS title */
static void big_text(float cx, float y, float sc, const char *s, float vx, float vy, float depth, rgb_t front, rgb_t side, float k)
{
    float x = cx - ((float)strlen(s) * 6.0f - 2.0f) * sc * 0.5f;
    for (; *s; s++, x += 6.0f * sc) {
        const char *p = NULL;
        float px = 0, py = 0, qx = 0, qy = 0;
        int have = 0;
        for (int i = 0; vfont[i].s; i++) if (vfont[i].c == *s) { p = vfont[i].s; break; }
        while (p && *p) {
            if (*p == ' ') { p++; continue; }
            if (*p == ',') { have = 0; p++; continue; }
            {
                const float ax = x + (float)(p[0] - '0') * sc, ay = y + (float)(p[1] - '0') * sc;
                const float bx = ax + (vx - ax) * depth, by = ay + (vy - ay) * depth;
                ray(ax, ay, bx, by, side, k * 0.75f, 1.1f);
                if (have) { ray(qx, qy, bx, by, side, k * 0.5f, 1.1f); ray(px, py, ax, ay, front, k, 3.2f); }
                px = ax; py = ay; qx = bx; qy = by; have = 1;
                p += 2;
            }
        }
    }
}

/* ---- 3D: a model turned about its own centre, seen from the origin along +z ---- */
typedef struct { float x, y, z; } v3;
typedef struct { float turn, tilt; v3 at; float zoom, cx, cy; } view;

static int seen_from(const view *v, v3 *q)             /* to the eye's axes; 0 = too near */
{
    const float ct = cosf(v->turn), st = sinf(v->turn), cp = cosf(v->tilt), sp = sinf(v->tilt);
    const float x = q->x * ct + q->z * st, z = q->z * ct - q->x * st, y = q->y;
    q->x = x + v->at.x; q->y = y * cp - z * sp + v->at.y; q->z = y * sp + z * cp + v->at.z;
    return q->z >= 0.25f;
}

static void ray3(const view *v, v3 a, v3 b, rgb_t c, float k, float w)
{
    if (!seen_from(v, &a) || !seen_from(v, &b)) return;
    ray(v->cx + a.x / a.z * v->zoom, v->cy + a.y / a.z * v->zoom, v->cx + b.x / b.z * v->zoom, v->cy + b.y / b.z * v->zoom, c, k, w);
}

static v3 pt(float x, float y, float z) { v3 p; p.x = x; p.y = y; p.z = z; return p; }

/* a TIE fighter of half-width 2.1 s, its middle at o */
static void tie(const view *v, v3 o, float s, rgb_t c, float k, float w)
{
    static const float ring[3][2] = { { 0.36f, -0.62f }, { 0.72f, -0.15f }, { 0.72f, 0.3f } };
    static const float wing[6][2] = { { 0, -1.25f }, { 1.75f, -0.75f }, { 1.75f, 0.75f }, { 0, 1.25f }, { -1.75f, 0.75f }, { -1.75f, -0.75f } };
#define AT(X, Y, Z) pt(o.x + s * (X), o.y + s * (Y), o.z + s * (Z))
    for (int i = 0; i < 8; i++) {
        const float a = ((float)i + 0.5f) * 0.785398f, b = a + 0.785398f;
        for (int r = 0; r < 3; r++) {
            const v3 p = AT(ring[r][0] * cosf(a), ring[r][0] * sinf(a), ring[r][1]);
            ray3(v, p, AT(ring[r][0] * cosf(b), ring[r][0] * sinf(b), ring[r][1]), c, k, w);
            if (r < 2) ray3(v, p, AT(ring[r + 1][0] * cosf(a), ring[r + 1][0] * sinf(a), ring[r + 1][1]), c, k, w);
        }
    }
    for (int e = -1; e <= 1; e += 2) {
        for (int i = 0; i < 6; i++) {
            const v3 p = AT(e * 2.1f, wing[i][0], wing[i][1]);
            ray3(v, p, AT(e * 2.1f, wing[(i + 1) % 6][0], wing[(i + 1) % 6][1]), c, k, w);
            ray3(v, p, AT(e * 2.1f, 0, 0), c, k, w);
        }
        for (int i = -1; i <= 1; i += 2) ray3(v, AT(e * 0.68f, i * 0.16f, 0), AT(e * 2.1f, i * 0.16f, 0), c, k, w);
    }
#undef AT
}

/* the cabinet's own small depth picture, so that a panel hides what is behind it: 1 / distance, 0 = nothing */
#define DEEP 360
#define DEEP_HALF 175.0f                       /* picture units from the middle to the edge */
static float deep[DEEP][DEEP];
#define TO_DEEP(q) (((q) / DEEP_HALF + 1.0f) * DEEP * 0.5f)

static void deep_fill(const v3 *p)             /* x, y in cells, z = 1 / distance: linear across the picture */
{
    const float area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[1].y - p[0].y) * (p[2].x - p[0].x);
    const int y0 = (int)fmaxf(0, fminf(p[0].y, fminf(p[1].y, p[2].y))), y1 = (int)fminf(DEEP - 1, fmaxf(p[0].y, fmaxf(p[1].y, p[2].y)));
    const int x0 = (int)fmaxf(0, fminf(p[0].x, fminf(p[1].x, p[2].x))), x1 = (int)fminf(DEEP - 1, fmaxf(p[0].x, fmaxf(p[1].x, p[2].x)));
    if (fabsf(area) < 0.01f) return;           /* edge on */
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        const float X = (float)x + 0.5f - p[0].x, Y = (float)y + 0.5f - p[0].y;
        const float a = (X * (p[2].y - p[0].y) - Y * (p[2].x - p[0].x)) / area, b = (Y * (p[1].x - p[0].x) - X * (p[1].y - p[0].y)) / area;
        const float z = p[0].z + a * (p[1].z - p[0].z) + b * (p[2].z - p[0].z);
        if (a >= 0 && b >= 0 && a + b <= 1 && z > deep[y][x]) deep[y][x] = z;
    }
}

static int deep_hides(float x, float y, float z)      /* only when the cells around hide it too: a line on an edge stays */
{
    const int X = (int)x, Y = (int)y;
    if (X < 1 || Y < 1 || X > DEEP - 2 || Y > DEEP - 2) return 0;
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) if (1.0f / z < 1.0f / fmaxf(deep[Y + j][X + i], 0.01f) + 0.012f) return 0;
    return 1;
}

static void cabinet(float cx, float cy, float zoom, double t, float k)
{
    /* walls, canopy, black plastic, seat, panel, red, yellow, white, green, faint */
    static const float width[10] = { 1.7f, 1.5f, 1.2f, 1.2f, 1.3f, 1.3f, 1.4f, 1.4f, 1.4f, 1.0f }, bright[10] = { 1, 0.9f, 0.8f, 0.8f, 0.95f, 0.95f, 1, 0.9f, 1, 0.5f };
    const rgb_t colour[10] = { MAKE_RGB(50, 90, 255), MAKE_RGB(100, 150, 255), MAKE_RGB(135, 145, 185), MAKE_RGB(150, 110, 230), C_ORANGE, C_RED, C_YELLOW, C_WHITE, C_GREEN, MAKE_RGB(70, 110, 230) };
    view v = { 0 };
    v.turn = 5.2f + (float)fmod(t * 0.45, 6.283185); v.turn -= 0.5f * sinf(v.turn);  /* slower past the player's side, quicker past the plain end */ v.tilt = -0.20f; v.at.z = 4.6f; v.zoom = zoom; v.cx = cx; v.cy = cy;
#define AT(p) pt((p)[0] * 0.001f, (p)[1] * 0.001f - 0.76f, (p)[2] * 0.001f)
    memset(deep, 0, sizeof deep);
    for (size_t i = 0; i < sizeof cabinet_solid / sizeof cabinet_solid[0]; i++) {
        v3 p[3];
        int ok = 1;
        for (int j = 0; j < 3; j++) {
            p[j] = AT(cabinet_solid[i] + j * 3);
            ok &= seen_from(&v, &p[j]);
            p[j].x = TO_DEEP(p[j].x / p[j].z * zoom); p[j].y = TO_DEEP(p[j].y / p[j].z * zoom); p[j].z = 1.0f / p[j].z;
        }
        if (ok) deep_fill(p);
    }
    const short *const parts[2] = { cabinet_lines, vr_game ? cabinet_title_esb : cabinet_title_sw };
    for (int part = 0; part < 2; part++) for (const short *p = parts[part]; *p >= 0; p += 2 + p[1] * 3) {
        const int c = p[0];
        for (int i = 1; i < p[1]; i++) {
            v3 a = AT(p + 2 + i * 3 - 3), b = AT(p + 2 + i * 3);
            float ax, ay, bx, by, from = 0;
            int steps, was = 0;
            if (!seen_from(&v, &a) || !seen_from(&v, &b)) continue;
            ax = a.x / a.z * zoom; ay = a.y / a.z * zoom; bx = b.x / b.z * zoom; by = b.y / b.z * zoom;
            steps = 1 + (int)(fmaxf(fabsf(bx - ax), fabsf(by - ay)) * 1.2f);
            for (int j = 0; j <= steps; j++) {              /* draw the runs in sight */
                const float u = (float)j / (float)steps;
                const int now = !deep_hides(TO_DEEP(ax + (bx - ax) * u), TO_DEEP(ay + (by - ay) * u), 1.0f / a.z + (1.0f / b.z - 1.0f / a.z) * u);
                if (now && !was) from = u;
                if (was && (!now || j == steps) && u > from) {
                    const float shade = 1.25f - 0.30f * ((a.z + b.z) * 0.5f - 3.7f);         /* the far side a little darker */
                    ray(cx + ax + (bx - ax) * from, cy + ay + (by - ay) * from, cx + ax + (bx - ax) * u, cy + ay + (by - ay) * u, colour[c], k * bright[c] * fminf(1, shade), width[c]);
                }
                was = now;
            }
        }
    }
#undef AT
}

/* the headset, with the battle around it */
static void battle(float cx, float cy, double t, float k, int on)
{
    static const float face[12][2] = { { -1, .3f }, { -.8f, .52f }, { .8f, .52f }, { 1, .3f }, { 1, -.3f }, { .75f, -.5f }, { .3f, -.5f },
                                       { .14f, -.28f }, { -.14f, -.28f }, { -.3f, -.5f }, { -.75f, -.5f }, { -1, -.3f } };
    static const float strap[7][2] = { { -1.04f, .25f }, { -1, .9f }, { -.6f, 1.6f }, { 0, 1.8f }, { .6f, 1.6f }, { 1, .9f }, { 1.04f, .25f } };
    static const float eye[4][2] = { { -.1f, .2f }, { .1f, .2f }, { .1f, -.12f }, { -.1f, -.12f } };
    view v = { 0 };
    v.turn = 0.45f * (float)sin(t * 0.6); v.tilt = 0.08f; v.at.z = 5.2f; v.zoom = 300; v.cx = cx; v.cy = cy;
    for (int i = 0; i < 12; i++) {
        const float *a = face[i], *b = face[(i + 1) % 12];
        ray3(&v, pt(a[0], a[1], -.35f), pt(b[0], b[1], -.35f), C_WHITE, k, 1.6f);
        ray3(&v, pt(a[0] * 1.04f, a[1] * 1.04f, .25f), pt(b[0] * 1.04f, b[1] * 1.04f, .25f), C_WHITE, k, 1.6f);
        ray3(&v, pt(a[0], a[1], -.35f), pt(a[0] * 1.04f, a[1] * 1.04f, .25f), C_WHITE, k, 1.6f);
    }
    for (int i = 0; i < 12; i++) {                                              /* three cameras */
        const float *a = eye[i % 4], *b = eye[(i + 1) % 4], x = (float)(i / 4 - 1) * .52f;
        ray3(&v, pt(x + a[0], a[1], -.37f), pt(x + b[0], b[1], -.37f), C_WHITE, k, 1.6f);
    }
    for (int i = 1; i < 7; i++) for (int e = -1; e <= 1; e += 2)
        ray3(&v, pt(strap[i - 1][0], e * .16f, strap[i - 1][1]), pt(strap[i][0], e * .16f, strap[i][1]), C_WHITE, k, 1.6f);
    for (int i = 0; i < 3; i++) {
        const float a = (float)(t * (on ? 0.75 : 0.3)) + (float)i * 2.094f, r = 2.55f;
        view w = { 0 };
        w.turn = -a; w.at = pt(sinf(a) * r, 0.25f - 0.8f * cosf(a), 6.2f - cosf(a) * r); w.zoom = 300; w.cx = cx; w.cy = cy;
        tie(&w, pt(0, 0, 0), 0.36f, C_GREEN, k * (0.55f + 0.45f * cosf(a)), 1.4f);
    }
    for (int i = 0; i < 84; i++) {                                              /* the ground's three rings */
        const float r = 2.0f + 0.9f * (float)(i / 28), y = -1.5f - 0.15f * (float)(i / 28), a = (float)(i % 28) * 0.2244f, b = a + 0.2244f;
        view w = { 0 };
        w.at.z = 6.6f; w.zoom = 230; w.cx = cx; w.cy = cy - 8;
        ray3(&w, pt(r * cosf(a), y, r * sinf(a)), pt(r * cosf(b), y, r * sinf(b)), C_BLUE, k * 0.55f, 1.0f);
    }
    if (on) for (int e = -1; e <= 1; e += 2) {
        const float u = (float)fmod(t * 1.8 + (e > 0 ? 0.5 : 0.0), 1.0);
        ray(cx + e * (20 + 170 * u), cy + e * (10 + 80 * u), cx + e * (40 + 190 * u), cy + e * (18 + 90 * u), C_RED, 1 - u, 2.4f);
    }
}

/* the Death Star trench rushing by, inside a window */
static void trench_ray(const zone *z, float x0, float y0, float x1, float y1, float k)
{
    const float d[2] = { x1 - x0, y1 - y0 }, p[2] = { x0, y0 }, c[2] = { z->x, z->y }, h[2] = { z->w * 0.5f, z->h * 0.5f };
    float a = 0, b = 1;
    for (int i = 0; i < 2; i++) {
        float u, v;
        if (d[i] == 0) { if (fabsf(p[i] - c[i]) > h[i]) return; continue; }
        u = (c[i] - h[i] - p[i]) / d[i]; v = (c[i] + h[i] - p[i]) / d[i];
        a = fmaxf(a, fminf(u, v)); b = fminf(b, fmaxf(u, v));
    }
    if (a < b) ray(x0 + d[0] * a, y0 + d[1] * a, x0 + d[0] * b, y0 + d[1] * b, MAKE_RGB(30, 60, 255), k, 1.1f);
}

static void trench(const zone *z, double t, float k)
{
    static const float edge[8][2] = { { -1, -1.12f }, { 1, -1.12f }, { -1, .55f }, { 1, .55f }, { -1, -.3f }, { 1, -.3f }, { -.35f, -1.12f }, { .35f, -1.12f } };
    const float w = z->w * 0.5f, h = z->h * 0.5f, x = z->x, y = z->y + z->h * 0.12f;
    for (int i = 0; i < 8; i++)
        trench_ray(z, x + edge[i][0] * w, y + edge[i][1] * h, x + edge[i][0] * w / 14, y + edge[i][1] * h / 14, k * 0.8f);
    for (int i = 0; i < 12; i++) {
        const float d = 0.8f + (float)fmod((double)i - fmod(t * 1.6, 1.0) + 12.0, 12.0) * 1.05f, f = k * fminf(1, 1.6f / d + 0.1f);
        const float X = w / d, top = y + 0.55f * h / d, low = y - 1.12f * h / d;
        trench_ray(z, x - X, top, x - X, low, f);
        trench_ray(z, x - X, low, x + X, low, f);
        trench_ray(z, x + X, low, x + X, top, f);
    }
}

static void button(int i, const char *label, float pulse, int alert, double t)
{
    const zone *z = &zones[page][i];
    const int on = sel == i;
    rgb_t c = on ? C_YELLOW : C_BLUE;
    if (alert) c = ((int)(t * 3.0) & 1) ? C_RED : C_YELLOW;       /* a new version: blink red / yellow */
    cut_box(z, 0, 7, c, on ? pulse : alert ? 1.0f : 0.8f, on ? 2.0f : 1.3f);
    if (alert) cut_box(z, 5, 9, c, 1, 1.3f);
    vfont_center(z->x, z->y - 7.0f, 2.4f, on ? C_YELLOW : alert ? c : dim(C_GREEN, 0.8f), label);
}

static void card(int i, float pulse, double t)
{
    const game *g = &games[i];
    const zone *z = &zones[page][i];
    const int on = i == sel, vr = page == PAGE_VRGAMES;
    const float x = z->x - (vr ? 76.0f : 0.0f), y = z->y + 18.0f, w = z->w - (vr ? 180.0f : 50.0f), k = on ? 1.0f : 0.55f;
    if (on) { cut_box(z, 0, 0, C_YELLOW, pulse, 1.6f); cut_box(z, 6.5f, 0, C_YELLOW, pulse, 1.6f); }
    else cut_box(z, 0, 0, C_BLUE, 0.8f, 1.3f);
    if (g->n) {                                          /* the logo fitted in the upper part */
        const float s = fminf(w / (2.0f * g->half_w), (z->h - 72.0f) / (2.0f * g->half_h));
        for (int j = 0; j < g->n; j++) {
            const lseg *l = &g->seg[j];
            ray(x + (l->x0 - g->cx) * s, y + (l->y0 - g->cy) * s, x + (l->x1 - g->cx) * s, y + (l->y1 - g->cy) * s,
                l->rgb, fminf(1.0f, (float)l->z / 255.0f * 1.8f) * k, 1.3f);
        }
    } else {
        vfont_center(x, z->y + 10.0f, 4.0f, dim(C_GREEN, 0.6f), "LOGO ?");
    }
    if (vr) {                                            /* beside it, VR comes out of the card */
        const float out = on ? 0.5f + 0.5f * (float)sin(t * 1.4) : 0.0f, sc = 12.5f + out * 0.8f, cx = z->x + 137.0f;
        big_text(cx, y - 3.0f * sc, sc, "VR", z->x - 40.0f, y + 26.0f, 0.18f + out * 0.08f, C_YELLOW, C_RED, k);
    }
    vfont_center(z->x, z->y - z->h * 0.5f + 14.0f, fminf(3.0f, (z->w - 40.0f) / (6.0f * (float)strlen(g->title))),
                 on ? C_YELLOW : dim(C_GREEN, 0.6f), g->title);
}

static void draw_games(double t, float pulse)
{
    const zone *gate = &zones[PAGE_GAMES][S_VR];
    const int on_vr = sel == S_VR;
    const float k = on_vr ? 1.0f : 0.6f, out = on_vr ? 0.5f + 0.5f * (float)sin(t * 1.4) : 0.0f;
    zone in = *gate;
    vfont_center(0.0f, 232.0f, 6.5f, C_RED, "SELECT GAME");
    for (int i = 0; i < 2; i++) card(i, pulse, t);
    /* the gate to the VR page: the trench opens in it, the letters and two TIEs come out */
    cut_box(gate, 0, 22, on_vr ? C_YELLOW : C_BLUE, on_vr ? pulse : 0.9f, 1.6f);
    if (on_vr) cut_box(gate, 6.5f, 25, C_YELLOW, pulse, 1.6f);
    in.w -= 8; in.h -= 8;
    trench(&in, t * (on_vr ? 1.0 : 0.35), k * 0.62f);
    big_text(0, gate->y - 22.0f + out * 3.0f, 11.5f + out * 0.7f, "VR MODE", 0, gate->y + 9.0f, 0.15f + out * 0.06f, on_vr ? C_YELLOW : C_ORANGE, C_RED, k);
    vfont_center(0, gate->y - 58.0f, 2.3f, dim(C_WHITE, on_vr ? 0.95f : 0.55f), "STEP INSIDE THE 1983 COCKPIT");
    for (int e = -1; e <= 1; e += 2) {
        view v = { 0 };
        v.turn = (float)e * (0.55f + 0.18f * (float)sin(t * 0.9 + e)); v.at.z = 6.6f - out * 1.5f; v.zoom = 150;
        v.cx = (float)e * 372.0f; v.cy = gate->y + 8.0f + 6.0f * (float)sin(t * 1.3 + e * 2);
        tie(&v, pt(0, 0, 0), 1, C_GREEN, k, 1.4f);
    }
    button(S_GITHUB, "GITHUB PAGE", pulse, 0, t);
    if (update_ready) {
        char label[48], msg[96];
        snprintf(label, sizeof label, "UPDATE TO V%s", new_version);
        button(S_UPDATE, label, pulse, 1, t);
        snprintf(msg, sizeof msg, "NEW VERSION V%s AVAILABLE", new_version);
        if (!status_msg[0]) vfont_center(0.0f, -262.0f, 1.8f, C_YELLOW, msg);
    } else {
        button(S_UPDATE, vr_missing ? "GET THE VR FILES" : "UPDATE", pulse, vr_missing, t);
        if (vr_missing && !status_msg[0]) vfont_center(0.0f, -262.0f, 1.8f, C_YELLOW, "VR NEEDS A FEW MORE FILES");
    }
    if (status_msg[0]) vfont_center(0.0f, -262.0f, 1.8f, C_YELLOW, status_msg);
    vfont_center(0.0f, -284.0f, 2.0f, C_DIM, "ARROWS: CHOOSE    ENTER / FIRE: SELECT    ESC: QUIT");
    vfont_center(470.0f, -284.0f, 2.0f, C_DIM, "V" TRILOGY_VERSION);
}

/* the housing around the cabinet's screen: octagon, studs, triangles, pipes, lamps */
static void cockpit(double t)
{
    static const float frame[8][2] = { { -400, 268 }, { 400, 268 }, { 496, 200 }, { 496, -112 }, { 420, -196 }, { -420, -196 }, { -496, -112 }, { -496, 200 } };
    static const float outer[8][2] = { { -408, 275 }, { 408, 275 }, { 506, 205 }, { 506, -117 }, { 428, -203 }, { -428, -203 }, { -506, -117 }, { -506, 205 } };
    static const float tri1[3][2] = { { 514, -128 }, { 436, -200 }, { 514, -262 } }, tri2[3][2] = { { 505, -148 }, { 452, -200 }, { 505, -244 } };
    static const float gate1[4][2] = { { 318, -212 }, { 400, -212 }, { 418, -230 }, { 330, -230 } }, gate2[4][2] = { { 326, -217 }, { 392, -217 }, { 402, -225 }, { 334, -225 } };
    static const struct { float x, y, w, h, beat; rgb_t c; } lamp[4] = {
        { 206, -226, 26, 12, 1.7f, C_RED }, { 246, -226, 26, 5, 2.3f, C_YELLOW }, { 246, -217, 26, 3, 1.1f, C_ORANGE }, { 286, -226, 26, 12, 0.9f, C_ORANGE } };
    shape(frame, 8, 1, 1, C_STEEL, 1.0f, 2.2f);
    shape(outer, 8, 1, 1, C_STEEL, 0.55f, 1.2f);
    for (int e = -1; e <= 1; e += 2) {
        const float s = (float)e;
        shape(tri1, 3, 1, s, C_STEEL, 0.7f, 1.3f);
        shape(tri2, 3, 1, s, C_STEEL, 0.45f, 1.0f);
        for (int r = 7; r <= 15; r += 4) for (int i = 0; i < 10; i++)
            ray(s * 522 + r * .45f * cosf(i * .6283f), -20 + r * 1.6f * sinf(i * .6283f), s * 522 + r * .45f * cosf((i + 1) * .6283f), -20 + r * 1.6f * sinf((i + 1) * .6283f), C_STEEL, 0.7f, 1);
        for (int dx = -5; dx <= 6; dx += 11) {
            ray(s * 520 + dx, 6, s * 520 + dx, 262, C_STEEL, 0.6f, 1.2f);
            ray(s * 520 + dx, -46, s * 520 + dx, -120, C_STEEL, 0.6f, 1.2f);
        }
        for (int i = 0; i < 4; i++) {
            const float k = sin(t * lamp[i].beat + s * lamp[i].x) > -0.2 ? 0.55f : 0.25f;
            for (float q = 0; q <= lamp[i].h; q += 2.4f)
                ray(s * lamp[i].x - lamp[i].w * 0.5f, lamp[i].y + q, s * lamp[i].x + lamp[i].w * 0.5f, lamp[i].y + q, lamp[i].c, k, 1.4f);
        }
        shape(gate1, 4, 1, s, C_BLUE, 0.9f, 1.4f);
        shape(gate2, 4, 1, s, C_CYAN, 0.6f, 1.0f);
    }
    for (int i = -3; i <= 3; i++) {
        const float x = (float)i * 46.0f, stud[4][2] = { { x - 9, -206 }, { x + 9, -206 }, { x + 6, -232 }, { x - 6, -232 } };
        shape(stud, 4, 1, 1, C_STEEL, 0.9f, 1.2f);
        ray(x - 6, -213, x + 6, -213, C_STEEL, 0.8f, 1);
    }
}

static void headset_line(void)
{
    vfont_center(0, 174, 1.9f, vr_failed ? C_RED : headset == 1 ? C_GREEN : C_YELLOW,
                 vr_failed ? "THE GAME COULD NOT START IN THE HEADSET - TRY AGAIN" : headset == 1 ? "HEADSET READY" : headset == 0 ? "HEADSET NOT CONNECTED - CHOOSE AND PUT IT ON" : "LOOKING FOR THE HEADSET");
}

static void draw_vrgames(double t, float pulse)
{
    static const char *const about[3] = { "PLAY THE 1983 GAME IN YOUR HEADSET", "PLAY THE 1985 GAME IN YOUR HEADSET", "BACK TO THE FIRST PAGE" };
    cockpit(t);
    big_text(0, 212, 6, "CHOOSE YOUR VR GAME", 0, 60, 0.06f, C_YELLOW, C_RED, 1);
    headset_line();
    for (int i = 0; i < 2; i++) card(i, pulse, t);
    vfont_center(0, -172, 2, dim(C_WHITE, 0.9f), about[sel]);
    button(S_BACK, "< BACK", pulse, 0, t);
}

static void draw_vr(double t, float pulse)
{
    const float left = zones[PAGE_VR][0].x, right = zones[PAGE_VR][1].x;
    cockpit(t);
    big_text(0, 212, vr_game ? 5.0f : 6.0f, vr_game ? "THE EMPIRE STRIKES BACK VR" : "STAR WARS VR", 0, 60, 0.06f, C_YELLOW, C_RED, 1);
    if (waiting) {
        const char *run = headset == 1 ? "STARTING" : "PUT ON YOUR HEADSET";
        battle(0, 60, t, 1, 1);
        vfont_center(0, -84, 4, dim(C_YELLOW, pulse), run);
        vfont_center(0, -120, 2, C_WHITE, "OPEN VIRTUAL DESKTOP IN THE HEADSET AND CONNECT TO THIS PC");
        vfont_center(0, -146, 2, C_GREEN, "THE GAME STARTS BY ITSELF");
        button(S_BACK, "< BACK", pulse, 0, t);
        return;
    }
    headset_line();
    cabinet(left, 44, 540, t, sel == 0 ? 1.0f : 0.5f);
    battle(right, 54, t, sel == 1 ? 1.0f : 0.5f, sel == 1);
    ray(4, 140, 4, -152, C_BLUE, 0.5f, 1);
    vfont_center(left, -104, 3, sel == 0 ? C_YELLOW : dim(C_GREEN, 0.7f), "IN THE CABINET");
    vfont_center(right, -104, 3, sel == 1 ? C_YELLOW : dim(C_GREEN, 0.7f), "NO CABINET");
    for (int i = 0; i < 2; i++) button(i, vr_modes[i].label, pulse, 0, t);
    vfont_center(0, -182, 2, dim(C_WHITE, 0.9f), sel < 2 ? vr_modes[sel].about : "BACK TO THE CHOICE OF GAME");
    button(S_BACK, "< BACK", pulse, 0, t);
}

static void draw(double t, float dt)
{
    const float pulse = 0.75f + 0.25f * (float)sin(t * 5.0);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    beam_clear();
    if (warp > 0.0f) warp -= dt * 1.4f;
    stars(dt);
    if (warp < 0.3f) { if (page == PAGE_VR) draw_vr(t, pulse); else if (page == PAGE_VRGAMES) draw_vrgames(t, pulse); else draw_games(t, pulse); }
    if (mouse_shown > 0.0f) {                                /* the pointer is the game's own sight */
        mouse_shown -= dt;
        for (int i = 0; i < 4; i++) {
            const float x = i & 1 ? 1.0f : -1.0f, y = i & 2 ? 1.0f : -1.0f;
            ray(mouse_x + x * 4, mouse_y + y * 4, mouse_x + x * 14, mouse_y + y * 8, C_CYAN, 1, 1.6f);
            ray(mouse_x + x * 4, mouse_y + y * 4, mouse_x + x * 8, mouse_y + y * 14, C_CYAN, 1, 1.6f);
        }
    }
    beam_draw_all(beam_proj);
}

/* ---- input: edges of left / right / play / quit from keys, mouse and sticks ---- */
enum { IN_LEFT = 1, IN_RIGHT = 2, IN_PLAY = 4, IN_QUIT = 8, IN_UP = 16, IN_DOWN = 32, IN_CLICK = 64, IN_BACK = 128 };
static char joy_ignore[256];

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

static int dbg_src;
/* Y on a gamepad: real, or the headset's controllers when Virtual Desktop shows them as one */
static int pad_y(void)
{
    typedef struct { DWORD packet; WORD buttons; BYTE trigger[2]; SHORT stick[4]; } pad_state;
    typedef DWORD (WINAPI *get_state)(DWORD, pad_state *);
    static get_state get;
    static int tried, there_[4];
    static ULONGLONG looked;
    int y = 0;
    if (!tried) {
        HMODULE m = LoadLibraryA("xinput1_4.dll");
        tried = 1;
        if (m) get = (get_state)(void (*)(void))GetProcAddress(m, "XInputGetState");
    }
    if (!get) return 0;
    const int look = GetTickCount64() - looked > 2000;      /* asking for an absent pad is slow */
    if (look) looked = GetTickCount64();
    for (int i = 0; i < 4; i++) {
        pad_state p;
        if (!there_[i] && !look) continue;
        memset(&p, 0, sizeof p);
        const int here = get((DWORD)i, &p) == ERROR_SUCCESS;
        if (here != there_[i]) LOG_INFO("gamepad %d %s", i + 1, here ? "on" : "off");
        there_[i] = here;
        if (here && p.buttons & 0x8000) y = 1;
    }
    return y;
}

/* what goes back one page, whatever shape the headset's Y arrives in: a gamepad's Y, the right mouse button, a back key */
static int back_held(void)
{
    static const BYTE keys[] = { VK_RBUTTON, VK_XBUTTON1, VK_BROWSER_BACK, VK_BACK };
    static int was;
    int back = 0;
    if (GetForegroundWindow() != hWnd) return 0;
    for (int i = 0; i < (int)sizeof keys; i++) if (GetAsyncKeyState(keys[i]) & 0x8000) back = keys[i];
    if (back && !was) LOG_INFO("menu: back, by key %02X", back);
    was = back;
    return back != 0;
}

static int read_inputs(void)
{
    dbg_src = 0;
    int s = 0, d, b;

    if (key[KEY_LEFT]) s |= IN_LEFT;
    if (key[KEY_RIGHT]) s |= IN_RIGHT;
    if (key[KEY_ENTER] || key[KEY_SPACE] || key[KEY_LCONTROL]) s |= IN_PLAY;
    if (mouse_b & 1) s |= IN_CLICK;
    if (key[KEY_ESC]) s |= IN_QUIT;
    if (key[KEY_UP]) s |= IN_UP;
    if (key[KEY_DOWN]) s |= IN_DOWN;
    poll_joystick();
    for (d = 0; d < num_joysticks; d++) {
        if (!joystick_is_connected(d) || !joystick_has_stick(d) || joy_ignored(d)) continue;
        if (joy[d].stick[0].axis[0].pos < -64) s |= IN_LEFT;
        if (joy[d].stick[0].axis[0].pos > 64) s |= IN_RIGHT;
        if (joy[d].stick[0].axis[1].pos < -64) s |= IN_UP;
        if (joy[d].stick[0].axis[1].pos > 64) s |= IN_DOWN;
        for (b = 0; b < joy[d].num_buttons && b < 4; b++)
            if (joy[d].button[b].b) { s |= IN_PLAY; dbg_src = 100 + d * 10 + b; }
    }
    if (pad_y()) { s |= IN_BACK; if (dbg_src) s &= ~IN_PLAY; }      /* the same button is also a "play" of the stick above */
    if (back_held()) s |= IN_BACK;
    if (s & IN_PLAY && !dbg_src) dbg_src = (key[KEY_ENTER] ? 1 : 0) | (key[KEY_SPACE] ? 2 : 0) | (key[KEY_LCONTROL] ? 4 : 0);
    return s;
}

/* ---- choosing ---- */
enum { A_NONE, A_QUIT, A_PLAY, A_GITHUB, A_UPDATE };
static volatile LONG ticket, there, absent;    /* a choice of a VR mode, and the last one the headset answered yes / no to */
static volatile LONG playing;                  /* the game has the headset: leave it alone */

static void go(int to, int s)
{
    const int was = page;
    page = to; sel = s; waiting = 0; vr_failed = 0; warp = 1.0f;
    if (was != to) music(to == PAGE_VR ? vr_game : -1);          /* only once a game is chosen, and its own */
}

static void wait_headset(int mode)
{
    last_vr = mode;
    waiting = mode + 1;
    vr_failed = 0;
    InterlockedIncrement(&ticket);
}

static void go_back(void) { if (page == PAGE_VR) go(PAGE_VRGAMES, vr_game); else go(PAGE_GAMES, S_VR); }

/* one refresh of keys and mouse; the VR pages are dealt with here, the rest is returned */
static int choose(int edge, int moved)
{
    static const int way[2][4][5] = {          /* left, right, down, up */
        { { 0, 0, 0, 3, 3 }, { 1, 1, 1, 4, 4 }, { 2, 2, 3, 3, 4 }, { 0, 1, 0, 2, 2 } },
        { { 0, 0, 0 }, { 1, 1, 1 }, { 2, 2, 2 }, { 0, 1, 0 } } };
    const int over = moved || (edge & IN_CLICK) ? zone_at(mouse_x, mouse_y) : -1;
    int play = edge & IN_PLAY;
    if (edge & IN_BACK) {                      /* like "< BACK"; the first page has none, and it must not quit */
        if (page == PAGE_GAMES) return A_NONE;
        edge = IN_QUIT;
    }
    if (waiting) {                             /* only a way back: a stray button while the headset goes on must not cancel */
        if ((edge & IN_QUIT) || ((edge & IN_CLICK) && over == S_BACK)) { waiting = 0; sel = last_vr; }
        return A_NONE;
    }
    if (edge & IN_QUIT) {
        if (page == PAGE_GAMES) return A_QUIT;
        go_back();
        return A_NONE;
    }
    if (edge & IN_LEFT) sel = way[page != PAGE_GAMES][0][sel];
    if (edge & IN_RIGHT) sel = way[page != PAGE_GAMES][1][sel];
    if (edge & IN_DOWN) sel = way[page != PAGE_GAMES][2][sel];
    if (edge & IN_UP) sel = way[page != PAGE_GAMES][3][sel];
    if (page == PAGE_GAMES && sel < 2) last_game = sel;
    if (over >= 0) { sel = over; if (edge & IN_CLICK) play = 1; }
    if (!play) return A_NONE;
    if (page != PAGE_GAMES) {
        if (sel == S_BACK) go_back();
        else if (page == PAGE_VR) wait_headset(sel);
        else { vr_game = sel; go(PAGE_VR, last_vr); }
        return A_NONE;
    }
    if (sel == S_VR) {
        if (vr_missing) return A_UPDATE;       /* it fetches them, and says so */
        go(PAGE_VRGAMES, vr_game);
        return A_NONE;
    }
    return sel == S_GITHUB ? A_GITHUB : sel == S_UPDATE ? A_UPDATE : A_PLAY;
}

/* the pointer in picture units; 1 when it moved */
static int read_pointer(void)
{
    static POINT was = { -1, -1 };
    POINT p;
    int x, y, w, h, moved;
    if (!GetCursorPos(&p) || GetForegroundWindow() != hWnd) return 0;
    ScreenToClient(hWnd, &p);
    moved = was.x != -1 && (p.x != was.x || p.y != was.y);
    was = p;
    GetViewportRect(&x, &y, &w, &h);
    if (w < 1 || h < 1) return 0;
    mouse_x = ((float)(p.x - x) / (float)w * 2.0f - 1.0f) * PIC_HW;
    mouse_y = (1.0f - (float)(p.y - y) / (float)h * 2.0f) * PIC_HH;
    if (moved) mouse_shown = 3.0f;
    return moved;
}

/* ---- the headset ---- */
static void start_virtual_desktop(void)
{
    static const wchar_t name[] = L"VirtualDesktop.Streamer.exe";
    PROCESSENTRY32W e;
    wchar_t path[MAX_PATH];
    HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    int found = 0;
    e.dwSize = sizeof e;
    if (all != INVALID_HANDLE_VALUE) {
        for (BOOL ok = Process32FirstW(all, &e); ok && !found; ok = Process32NextW(all, &e)) found = !_wcsicmp(e.szExeFile, name);
        CloseHandle(all);
    }
    if (found) return;
    if (!ExpandEnvironmentStringsW(L"%ProgramFiles%\\Virtual Desktop Streamer\\VirtualDesktop.Streamer.exe", path, MAX_PATH)
        || GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) { LOG_INFO("Virtual Desktop is not installed: waiting for any headset"); return; }
    LOG_INFO("starting Virtual Desktop: %d", (int)(INT_PTR)ShellExecuteW(NULL, L"open", path, NULL, NULL, SW_SHOWMINNOACTIVE));
}

/* Asks for the headset with a second copy of this exe (--headset), so a stuck VR program cannot freeze the page. */
static DWORD WINAPI probe_thread(LPVOID unused)
{
    LONG started = 0;
    (void)unused;
    for (;; Sleep(150)) {
        static DWORD asked;
        const LONG n = ticket;
        const int now = waiting && there != n && absent != n;      /* a fresh choice wants a fresh answer */
        if (page == PAGE_GAMES || playing || (waiting && there == n)) continue;
        if (!now && GetTickCount() - asked < (headset == 1 ? 4000u : 1500u)) continue;
        headset = run_game(games[0].exe, "--headset", 8000) == 0;
        asked = GetTickCount();
        if (headset) InterlockedExchange(&there, n);
        else {
            InterlockedExchange(&absent, n);
            if (waiting && started != n) { started = n; start_virtual_desktop(); }
        }
    }
}

/* What the headset validated on 31/12: smoothing at 60 %, and nothing else set.
 * Empire: 80 %; 100 % was tried in the headset and felt like slow motion.
 * mode: 0, 1 or -1 = no VR */
static void vr_settings(int mode)
{
    SetEnvironmentVariableA("RELIEF_VR", mode >= 0 ? "1" : NULL);
    SetEnvironmentVariableA("RELIEF_FLUIDE", mode < 0 ? NULL : vr_game ? "80" : "60");
    SetEnvironmentVariableA("RELIEF_CABINE", mode >= 0 && vr_modes[mode].cabinet ? "1" : NULL);
}

/* ---- the hidden self-check: --menu-test DIR walks the pages and leaves a picture of each ---- */
static int save_page(const char *dir, const char *name, double t)
{
    const int w = 1600, h = 900;
    GLuint fbo, rb;
    char path[MAX_PATH];
    unsigned char *px = (unsigned char *)malloc((size_t)w * h * 3);
    size_t len = 0;
    void *png;
    FILE *f;
    int ok = 0;
    if (!px) return 0;
    glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenRenderbuffers(1, &rb); glBindRenderbuffer(GL_RENDERBUFFER, rb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);
    glViewport(0, 0, w, h);
    beam_set_smoothing(PIC_HW * 2 / (float)w);
    draw(t, 0.0f);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px);
    png = tdefl_write_image_to_png_file_in_memory_ex(px, w, h, 3, &len, 6, MZ_TRUE);
    snprintf(path, sizeof path, "%s\\%s.png", dir, name);
    f = png ? fopen(path, "wb") : NULL;
    if (f) { ok = fwrite(png, 1, len, f) == len; fclose(f); }
    free(png); free(px);
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glDeleteRenderbuffers(1, &rb); glDeleteFramebuffers(1, &fbo);
    return ok;
}

static int run_script(const char *dir)
{
    int bad = 0;
#define CHECK(x) do { if (!(x)) { bad++; LOG_ERROR("menu test: %s (page %d, sel %d, waiting %d)", #x, page, sel, waiting); } } while (0)
#define CLICK(X, Y) (mouse_x = (X), mouse_y = (Y), choose(IN_CLICK, 0))
#define SAVE(n, t) do { warp = 0; CHECK(save_page(dir, n, t)); } while (0)
    music_on = 0; page = PAGE_GAMES; sel = last_game = 0; last_vr = vr_game = 0;
    music_thread(NULL); CHECK(music_ready[0] && music_ready[1]);     /* records them if they are not there yet */
    SAVE("accueil", 1.0);
    CHECK(choose(IN_RIGHT, 0) == A_NONE && sel == 1);
    CHECK(choose(IN_PLAY, 0) == A_PLAY && last_game == 1);
    choose(IN_DOWN, 0); CHECK(sel == S_VR);
    SAVE("accueil-vr", 1.4);
    choose(IN_DOWN, 0); CHECK(sel == S_GITHUB && choose(IN_PLAY, 0) == A_GITHUB);
    choose(IN_RIGHT, 0); CHECK(sel == S_UPDATE && choose(IN_PLAY, 0) == A_UPDATE);
    choose(IN_UP, 0); choose(IN_PLAY, 0); CHECK(page == PAGE_VRGAMES && sel == 0);
    headset = 1; SAVE("vr-choix", 1.0);
    choose(IN_RIGHT, 0); CHECK(sel == 1);
    SAVE("vr-choix-empire", 1.2);
    CHECK(choose(IN_PLAY, 0) == A_NONE && page == PAGE_VR && vr_game == 1 && !waiting);
    SAVE("vr-empire", 2.0);
    for (int i = 0; i < 8; i++) { char n[16]; snprintf(n, sizeof n, "tour-emp-%d", i); SAVE(n, i * 6.283185 / 8 / 0.45); }
    choose(IN_QUIT, 0); CHECK(page == PAGE_VRGAMES && sel == 1);      /* back on its card */
    choose(IN_LEFT, 0); choose(IN_PLAY, 0); CHECK(page == PAGE_VR && sel == 0 && vr_game == 0);
    headset = 1; SAVE("vr-borne", 2.0);
    for (int i = 0; i < 8; i++) { char n[16]; snprintf(n, sizeof n, "tour-%d", i); SAVE(n, i * 6.283185 / 8 / 0.45); }
    choose(IN_RIGHT, 0); CHECK(sel == 1);
    headset = 0; SAVE("vr-full", 3.0);
    choose(IN_PLAY, 0); CHECK(waiting == 2 && ticket != there);
    SAVE("vr-attente", 4.0);
    choose(IN_PLAY, 0); CHECK(waiting == 2);                          /* a stray button does not cancel */
    CLICK(245.0f, -136.0f); CHECK(waiting == 2);
    choose(IN_QUIT, 0); CHECK(!waiting && page == PAGE_VR && sel == 1);
    CLICK(-235.0f, -136.0f); CHECK(waiting == 1);
    CLICK(0.0f, -258.0f); CHECK(!waiting && page == PAGE_VR && sel == 0);
    CLICK(0.0f, -258.0f); CHECK(page == PAGE_VRGAMES && sel == 0);
    CLICK(0.0f, -258.0f); CHECK(page == PAGE_GAMES && sel == S_VR);
    CLICK(0.0f, -112.0f); CHECK(page == PAGE_VRGAMES);
    CLICK(228.0f, 14.0f); CHECK(page == PAGE_VR && vr_game == 1); choose(IN_QUIT, 0);
    CLICK(-228.0f, 14.0f); CHECK(page == PAGE_VR && vr_game == 0);
    choose(IN_QUIT, 0); CHECK(page == PAGE_VRGAMES);
    choose(IN_QUIT, 0); CHECK(page == PAGE_GAMES);
    CHECK(CLICK(-215.0f, 98.0f) == A_PLAY && sel == 0);
    vr_missing = 1; CHECK(CLICK(0.0f, -112.0f) == A_UPDATE && page == PAGE_GAMES); vr_missing = 0;
    CHECK(CLICK(500.0f, 0.0f) == A_NONE);                             /* outside every zone */
    CHECK(choose(IN_BACK, 0) == A_NONE && page == PAGE_GAMES);        /* Y: back, never out */
    sel = S_VR; choose(IN_PLAY, 0); choose(IN_PLAY, 0); CHECK(page == PAGE_VR);
    choose(IN_PLAY, 0); CHECK(waiting); choose(IN_BACK, 0); CHECK(!waiting && page == PAGE_VR);
    choose(IN_BACK, 0); CHECK(page == PAGE_VRGAMES); choose(IN_BACK, 0); CHECK(page == PAGE_GAMES);
    CHECK(choose(IN_QUIT, 0) == A_QUIT);
    for (int i = -1; i < 2; i++) {
        vr_settings(i);
        CHECK((GetEnvironmentVariableA("RELIEF_VR", NULL, 0) != 0) == (i >= 0) && (GetEnvironmentVariableA("RELIEF_CABINE", NULL, 0) != 0) == (i == 0));
    }
    LOG_INFO("menu test: %d failed", bad);
    return bad != 0;
}

/* script: NULL, or where the hidden self-check leaves its pictures (see run_script) */
int selector_main(HINSTANCE hInstance, const char *script)
{
    WNDCLASS wc;
    DWORD style = WS_OVERLAPPEDWINDOW;
    RECT wr = { 0, 0, 1280, 720 };
    char path[MAX_PATH], *slash;
    int prev = -1, start_full, away = 0;
    LARGE_INTEGER freq, t0, now;
    double last = 0.0;

    GetModuleFileNameA(NULL, exe_dir, sizeof exe_dir);
    snprintf(path, sizeof path, "%s.old", exe_dir);
    DeleteFileA(path);                                   /* left by an update */
    slash = strrchr(exe_dir, '\\');
    if (slash) slash[1] = '\0';
    snprintf(path, sizeof path, "%sselection.log", exe_dir);
    log_open(path);
    log_set_level(LOG_LEVEL_INFO);
    if (!(newer("1.10", "1.2") && !newer("1.0", "1.0") && newer("2.0", "1.9"))) LOG_ERROR("version compare is broken");
    snprintf(path, sizeof path, "%sselection.ini", exe_dir);
    set_config_file(path);

    SetProcessDPIAware();
    memset(&wc, 0, sizeof wc);
    wc.style = CS_OWNDC;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"StarWarsSelection";
    RegisterClass(&wc);
    AdjustWindowRect(&wr, style, FALSE);
    hWnd = CreateWindow(L"StarWarsSelection", L"Atari Star Wars Arcade RE", style, CW_USEDEFAULT, CW_USEDEFAULT,
                        wr.right - wr.left, wr.bottom - wr.top, NULL, NULL, hInstance, NULL);
    plat_set_window(hWnd);
    if (!hWnd || !CreateGLContext()) { MessageBoxA(NULL, "No OpenGL window.", "Atari Star Wars Arcade RE", MB_OK); return 1; }
    SetSwapMode(1);
    if (!beam_init()) { MessageBoxA(NULL, "The beam renderer needs OpenGL 3.3.", "Atari Star Wars Arcade RE", MB_OK); return 1; }
    beam_set_color_mode(1);
    mat4_ortho(beam_proj, -PIC_HW, PIC_HW, -PIC_HH, PIC_HH, -1.0f, 1.0f);
    RawInput_Initialize(hWnd);

    {
        char *s = get_config_string("joystick", "ignore", "ROCCAT");
        snprintf(joy_ignore, sizeof joy_ignore, "%s", s ? s : "");
        set_config_string("joystick", "ignore", joy_ignore);
        if (s) free(s);
    }
    install_joystick();
    sel = last_game = get_config_int("main", "last", 0) ? 1 : 0;
    last_vr = get_config_int("main", "last_vr", 0) ? 1 : 0;
    start_full = get_config_int("main", "fullscreen", 1) != 0;
    set_config_int("main", "fullscreen", start_full);
    music_on = get_config_int("main", "music", 1) != 0;
    set_config_int("main", "music", music_on);
    load_games();
    if (music_on && !script) CloseHandle(CreateThread(NULL, 0, music_thread, NULL, 0, NULL));

    for (int i = 0; i < N_STARS; i++) { star_x[i] = frand() * 2 - 1; star_y[i] = frand() * 2 - 1; star_z[i] = frand(); }
    vr_settings(-1);
    if (!script) { SetCurrentDirectoryA(exe_dir); look_for_vr_files(); }      /* the VR files are opened by name */
    if (script) { int rc = run_script(script); beam_shutdown(); remove_joystick(); DeleteGLContext(); log_close(); return rc; }
    ShowWindow(hWnd, SW_SHOW);
    SetForegroundWindow(hWnd);
    if (start_full) ToggleFullscreen();
    CloseHandle(CreateThread(NULL, 0, probe_thread, NULL, 0, NULL));
    CloseHandle(CreateThread(NULL, 0, check_thread, NULL, 0, NULL));
    timeBeginPeriod(1);
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t0);

    while (!g_quit) {
        int in, edge;
        double t;
        pump_messages();
        QueryPerformanceCounter(&now);
        t = (double)(now.QuadPart - t0.QuadPart) / (double)freq.QuadPart;
        in = read_inputs();
        edge = prev < 0 ? 0 : in & ~prev;        /* nothing held at start (or on return) counts */
        prev = in;
        const int act = choose(edge, read_pointer());
        if (act == A_QUIT) break;
        if (act == A_GITHUB) {                     /* step out of fullscreen so the browser shows */
            if (IsFullscreen()) ToggleFullscreen();
            ShowWindow(hWnd, SW_MINIMIZE);
            open_github();
            away = 1;
            continue;
        }
        if (away && !IsIconic(hWnd) && GetForegroundWindow() == hWnd) {   /* back from the browser */
            away = 0;
            if (start_full && !IsFullscreen()) ToggleFullscreen();
            prev = -1;
        }
        if (act == A_UPDATE) {
            snprintf(status_msg, sizeof status_msg, "UPDATING - THE DOWNLOAD CAN TAKE A MINUTE...");
            draw(t, 0.0f);
            glSwap();
            if (update()) {
                char self[MAX_PATH];
                GetModuleFileNameA(NULL, self, sizeof self);
                run_game(self, "", 0);                      /* the new exe, on the same page */
                break;
            }
            prev = -1;
            continue;
        }
        if (music_wanted >= 0 && music_ready[music_wanted]) music(music_wanted);
        if (act == A_PLAY || (waiting && there == ticket)) {
            const int mode = waiting - 1, g = mode < 0 ? sel : vr_game;
            char a[32];
            int rc;
            set_config_int("main", "last", last_game);
            set_config_int("main", "last_vr", last_vr);
            LOG_INFO("playing %s, %s (input %d)", games[g].title, mode < 0 ? "flat" : vr_modes[mode].label, dbg_src);
            if (mode >= 0) { draw(t, 0.0f); glSwap(); }              /* STARTING */
            InterlockedExchange(&playing, 1);
            music(-1);
            if (IsFullscreen()) ToggleFullscreen();
            ShowWindow(hWnd, SW_HIDE);
            snprintf(a, sizeof a, "--game %s", games[g].id);
            vr_settings(mode);
            rc = run_game(games[g].exe, a, INFINITE);
            vr_settings(-1);
            waiting = 0;
            sel = mode < 0 ? g : mode;
            vr_failed = mode >= 0 && rc;
            InterlockedExchange(&playing, 0);
            ShowWindow(hWnd, SW_SHOW);
            SetForegroundWindow(hWnd);
            if (start_full) ToggleFullscreen();
            music(page == PAGE_VR ? vr_game : -1);
            memset(key, 0, sizeof key);
            mouse_b = 0;
            prev = -1;                           /* the key that quit the game must not act here */
            QueryPerformanceCounter(&now);
            last = (double)(now.QuadPart - t0.QuadPart) / (double)freq.QuadPart;
            continue;
        }
        if (IsIconic(hWnd)) { Sleep(50); continue; }      /* minimised: nothing to draw */
        draw(t, (float)(t - last));
        last = t;
        glSwap();
    }

    music(-1);
    timeEndPeriod(1);
    beam_shutdown();
    remove_joystick();
    DeleteGLContext();
    log_close();
    return 0;
}
