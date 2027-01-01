/* vr_sound.c - the headset's sound: every source goes to the two ears along its own paths (binaural).
 * Cabinet: each path has the ear's delay and head shadow (Brown & Duda's sphere), a duller tone from behind, and the
 * walls' first reflections. Full VR: each source, and the first echo of six walls around the player, is filtered by the
 * ear's response for its direction (head, outer ear, shoulders). A short tail fills in. Sources stay put when the head turns.
 * The responses are measured ones if vr_hrir.h is there (tools/hrir.py makes it), else calculated. */
#include <math.h>
#include <string.h>
#include "vr_sound.h"
#if __has_include("vr_hrir.h") && !defined(VR_HRIR_CALCULATED)
#include "vr_hrir.h"                    /* hrir_lag, hrir_taps: same layout as ear_lag and ear_fir, 16 bits */
#define MEASURED
#endif

#define PI 3.14159265f
#define HEAD 0.0875f                    /* m */
#define C 343.0f
#define LINE 4096                       /* samples kept per source: 93 ms */
#define MAX_PATH_ 48
#define TAIL 4
#define WALLS 6
#define CHUNK 512
#define TAPS 128
/* the sound board (TM-225 parts list; Jed Margolin, "The Secret Life of Vector Generators"): */
#define BOARD_MUSIC (47.0f / 82)        /* R25, R27 against R21, R23: the music's two POKEYs are 4.8 dB under the effects' */
#define BOARD_DELAY 0.0135f             /* s: the 512-stage delay line at 3B, added on one side and taken off on the other */
#define BOARD_WET 0.5f                  /* shortcut: the level, like the delay, is the MiSTer core's reading of sheet 16B; the vibrato of the delay is left out, its depth is not known */
#define BOARD_HZ 4912.0f                /* 12 kohm and 2700 pF, before and after the delay line */
#define BOARD_RIGHT (VR_SOURCES + 3)    /* lines of the walls' echoes, which the cabinet does not use */
#define BOARD_LINE (VR_SOURCES + 4)
#define PLACED_REF 2.8f                 /* m */
#define ELS 14                          /* -40 to 90 degrees, every 10 */
#define AZS 72                          /* clockwise from ahead, every 5 */

typedef struct { int src; float x, y, z, gain, dull; } path;      /* right, up, ahead, from the seated head; dull: 0..1, lost highs */
typedef struct { float d, g, sh, b; } ear_now;                    /* delay, gain, the shadow's alpha, rear dullness */

static path paths[MAX_PATH_];
static ear_now now[MAX_PATH_][2], want[MAX_PATH_][2];
static float zx[MAX_PATH_][2], zy[MAX_PATH_][2], zb[MAX_PATH_][2], zw[MAX_PATH_];
static float line[VR_SOURCES + 3 + WALLS][LINE];                  /* the sources, their sum, the hall's left and right, the walls' echoes */
static const short *hall;
static int hall_n, hall_at;
static float hall_gain;
static float tail[TAIL][LINE], tail_lp[TAIL], low[2], level, send;
static float placed[VR_SOURCES][3];     /* where the game says it is, if is_placed */
static char is_placed[VR_SOURCES];
static int quiet[VR_SOURCES];            /* samples since it was last heard */
static float board[2];
static int n_paths, at, started, rate_, room_;
static float tail_gain, bass, crisp, soft[2];     /* crisp: the speakers' own treble, or the box sounds muffled */
static float head[7] = { 0, 0, 0, 1, 0, 0, 0 };                   /* quaternion x y z w, position */
/* full VR: the right ear's response in each direction without its delay, and that delay in samples; the left ear is its mirror */
static float ear_fir[ELS][AZS][TAPS], ear_lag[ELS][AZS];
typedef struct { float d[2], g[2], h[2][TAPS], past[2][TAPS]; int on; } glide;      /* what a path is now: delay, gain, response; its last input; not on: nothing to glide from */
static glide voices[MAX_PATH_ + WALLS];
static float echo_d[MAX_PATH_][WALLS], echo_g[MAX_PATH_][WALLS], echo_lp[WALLS], echo, held;
static const int tail_len[TAIL] = { 1031, 1327, 1523, 1801 };

static void add(int src, float x, float y, float z, float gain, float dull)
{
    const path p = { src, x, y, z, gain, dull };
    if (n_paths < MAX_PATH_) paths[n_paths++] = p;
}

/* a source and its first reflection on each side of the cabinet (metres from the head: left, right, floor, roof, front, back) */
static void in_cabinet(int src, float x, float y, float z, float gain)
{
    const float X = 0.30f, down = -1.12f, up = 0.26f, front = 0.50f, back = -0.50f, wall = gain * 0.22f;
    add(src, x, y, z, gain, 0);
    add(src, 2 * X - x, y, z, wall, 0.5f);
    add(src, -2 * X - x, y, z, wall, 0.5f);
    add(src, x, 2 * down - y, z, wall * 0.6f, 0.8f);
    add(src, x, 2 * up - y, z, wall, 0.3f);
    add(src, x, y, 2 * front - z, wall, 0.4f);
    add(src, x, y, 2 * back - z, wall * 0.5f, 0.7f);
}

void vr_sound_hall(const short *lr, int frames, float gain)
{
    hall = lr; hall_n = frames; hall_at = 0; hall_gain = gain / 32768;
    /* it comes in by the two open sides, and a little from behind */
    add(VR_SOURCES + 1, -2.6f, 0.2f, -0.2f, 1.8f, 0.6f); add(VR_SOURCES + 2, 2.6f, 0.2f, -0.2f, 1.8f, 0.6f);
    add(VR_SOURCES + 1, 1.4f, 0.3f, -3.0f, 1.0f, 0.8f); add(VR_SOURCES + 2, -1.4f, 0.3f, -3.0f, 1.0f, 0.8f);
}

/* ---- full VR: the ear's responses ---- */
static void bell(float *h, float hz, float db, float q)
{
    const float w = 2 * PI * hz / (float)rate_, A = powf(10, db / 40), al = sinf(w) / (2 * q), a0 = 1 + al / A;
    const float b0 = (1 + al * A) / a0, b1 = -2 * cosf(w) / a0, b2 = (1 - al * A) / a0, a2 = (1 - al / A) / a0;
    float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (int i = 0; i < TAPS; i++) {
        const float x = h[i], y = b0 * x + b1 * (x1 - y1) + b2 * x2 - a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y; h[i] = y;
    }
}

static void make_ears(void)
{
    for (int i = 0; i < ELS; i++) for (int j = 0; j < AZS; j++) {
        float *h = ear_fir[i][j];
#ifdef MEASURED
        for (int k = 0; k < TAPS; k++) h[k] = (float)hrir_taps[i][j][k] / 8192;
        ear_lag[i][j] = (float)hrir_lag[i][j] / 64 * (float)rate_ / 44100;
#else
        const float el = (float)(i * 10 - 40) * PI / 180, az = (float)(j * 5) * PI / 180;
        const float x = cosf(el) * sinf(az), y = sinf(el), z = cosf(el) * cosf(az);
        const float side = acosf(fmaxf(-1, fminf(1, x))), ear = acosf(fmaxf(-1, fminf(1, 0.985f * x - 0.174f * z)));      /* ears sit a little behind the middle */
        const float ahead = z > 0 ? z * z : 0, behind = z < 0 ? z * z : 0, near = 0.6f + 0.4f * x;
        const float sh = 1.05f + 0.95f * cosf(fminf(ear / (150 * PI / 180), 1.2f) * PI), w = C / HEAD / (float)rate_, k1 = (1 - w) / (1 + w);
        const float notch = 8000 * powf(2, el / (PI / 2)), deep = -14 * near * (1 - 0.6f * behind) * cosf(el);
        const float kb = 1 - expf(-2 * PI * 4500 / (float)rate_), dull = 1 - powf(10, -10 * behind / 20);
        const int torso = (int)((0.35f + 0.5f * y) / 1000 * (float)rate_);
        float lp = 0, x1 = 0, y1 = 0;
        ear_lag[i][j] = (side < PI / 2 ? -cosf(side) : side - PI / 2) * HEAD / C * (float)rate_;
        memset(h, 0, sizeof ear_fir[i][j]);
        for (int k = 0; k < TAPS; k++) {                            /* the head's shadow, then the outer ear's from behind */
            const float in = k ? 0.0f : 1.0f;
            y1 = ((w + sh) * in + (w - sh) * x1) / (1 + w) + k1 * y1; x1 = in;
            lp += (y1 - lp) * kb;
            h[k] = y1 + (lp - y1) * dull;
        }
        bell(h, 1100, 3 * behind - 2 * ahead, 1);                   /* Blauert's bands: these say behind, ahead, above */
        bell(h, 4200, 4 * ahead - 7 * behind, 0.9f);
        bell(h, 7500, 6 * fmaxf(0, y), 1.5f);
        bell(h, notch, deep, 3.5f);                                 /* the outer ear's two notches climb with the source */
        bell(h, fminf(notch * 1.5f, 17000), deep * 0.5f, 4);
        for (int k = TAPS - 1; k >= torso; k--) h[k] += 0.2f * h[k - torso] * (0.5f + 0.5f * cosf(el));      /* the shoulders */
#endif
    }
}

void vr_sound_init(int rate, int room)
{
    hall = NULL; echo = 0.6f; held = 0;
    memset(board, 0, sizeof board); memset(is_placed, 0, sizeof is_placed); memset(quiet, 0, sizeof quiet);
    memset(voices, 0, sizeof voices); memset(echo_lp, 0, sizeof echo_lp);
    rate_ = rate; room_ = room; n_paths = 0; at = 0; started = 0; send = 0;
    memset(line, 0, sizeof line); memset(tail, 0, sizeof tail); memset(tail_lp, 0, sizeof tail_lp); memset(low, 0, sizeof low); memset(soft, 0, sizeof soft);
    memset(zx, 0, sizeof zx); memset(zy, 0, sizeof zy); memset(zb, 0, sizeof zb); memset(zw, 0, sizeof zw);
    if (room == VR_SOUND_CABINET) {
        /* the manual, figure 5-1: two speakers behind the head; the one under the seat is the bass below */
        in_cabinet(VR_SOURCES, -0.15f, -0.26f, -0.38f, 0.30f);
        in_cabinet(BOARD_RIGHT, 0.15f, -0.26f, -0.38f, 0.30f);
        level = 0.85f; tail_gain = 0.035f; crisp = 1.1f; bass = 1.5f;
    } else {
        /* the sound program gives each POKEY its role (effect tables at $72D6-$73xx, channels 0-7; music on the other two) */
        /* only until vr_sound_place() says better; one place each, a pair on both sides would be nowhere */
        add(0, -1.4f, -0.3f, 2.4f, 2.8f, 0);        /* the effects' first POKEY: guns, torpedo */
        add(1, 1.4f, -0.3f, 2.4f, 2.8f, 0);
        add(2, -0.3f, -0.4f, -1.5f, 1.9f, 0);       /* engine, passing by */
        add(3, 0.3f, -0.4f, -1.5f, 1.9f, 0);
        for (int ch = 4; ch < 8; ch++) add(ch, 0.0f, 0.3f, 2.8f, 2.6f, 0);      /* the second: enemies, explosions, shields: ahead */
        add(8, -2.0f, 0.8f, -0.4f, 2 * BOARD_MUSIC, 0);     /* the music, all around */
        add(9, 2.0f, 0.8f, -0.4f, 2 * BOARD_MUSIC, 0);
        add(10, 0, 0.1f, 0.5f, 0.50f, 0);           /* the voices, in the helmet: to one side they would weigh on that ear */
        level = 0.78f; tail_gain = 0.055f; crisp = 0; bass = 1.5f;
        make_ears();
    }
}

void vr_sound_head(const float q[4], const float p[3])
{
    memcpy(head, q, 16);
    memcpy(head + 4, p, 12);
}

void vr_sound_place(int src, const float where[3])
{
    if (src < 0 || src >= VR_SOURCES) return;
    is_placed[src] = where != NULL;
    if (where) memcpy(placed[src], where, sizeof placed[src]);
}

static void aim_paths(void)
{
    const float qx = -head[0], qy = -head[1], qz = -head[2], qw = head[3];
    for (int i = 0; i < n_paths; i++) {
        /* to the head's own axes: OpenXR has z towards the back */
        const float x = paths[i].x - head[4], y = paths[i].y - head[5], z = -paths[i].z - head[6];
        const float tx = 2 * (qy * z - qz * y), ty = 2 * (qz * x - qx * z), tz = 2 * (qx * y - qy * x);
        const float X = x + qw * tx + qy * tz - qz * ty, Z = z + qw * tz + qx * ty - qy * tx;
        const float r = fmaxf(sqrtf(x * x + y * y + z * z), 0.15f), behind = fmaxf(0, Z / r);
        for (int e = 0; e < 2; e++) {
            const float c = fmaxf(-1, fminf(1, (e ? X : -X) / r)), th = acosf(c);
            const float late = th < PI / 2 ? -HEAD / C * c : HEAD / C * (th - PI / 2);
            want[i][e].d = (r / C + late) * (float)rate_ + 1;
            want[i][e].g = paths[i].gain / r;
            want[i][e].sh = 1.05f + 0.95f * cosf(fminf(th / (150 * PI / 180), 1.2f) * PI);
            want[i][e].b = 0.35f * behind;
        }
    }
    if (!started) { memcpy(now, want, sizeof now); started = 1; }
}

static void tail_step(float all, float kw, float ear[2])              /* a short tail, different in each ear: a tenth of a second or so */
{
    float t[TAIL], sum = 0;
    send += (all - send) * kw;
    for (int i = 0; i < TAIL; i++) { t[i] = tail[i][(at - (room_ == VR_SOUND_CABINET ? tail_len[i] / 3 : tail_len[i])) & (LINE - 1)]; sum += t[i]; }
    for (int i = 0; i < TAIL; i++) {
        tail_lp[i] += (t[i] - sum * 0.5f - tail_lp[i]) * 0.55f;
        tail[i][at] = send + tail_lp[i] * 0.72f;
    }
    ear[0] += (t[0] + t[1] - t[2]) * tail_gain; ear[1] += (t[1] - t[3] + t[2]) * tail_gain;
}

/* ---- full VR: the sound ---- */
/* the two ears' responses and delays for a direction (unit vector in the head's axes: right, up, ahead) */
static void ears_at(float x, float y, float z, float h[2][TAPS], float lag[2])
{
    const float el = fmaxf(0, (asinf(fmaxf(-1, fminf(1, y))) * 180 / PI + 40) / 10);      /* below -40: as at -40 */
    const int i = (int)fminf(el, ELS - 2);
    const float fe = fminf(el - (float)i, 1);
    for (int e = 0; e < 2; e++) {
        const float az = atan2f(e ? x : -x, z) * 180 / PI / 5 + AZS, fa = az - floorf(az);
        const int j = (int)az % AZS, j1 = (j + 1) % AZS;
        const float a = (1 - fe) * (1 - fa), b = (1 - fe) * fa, c = fe * (1 - fa), d = fe * fa;
        const float *A = ear_fir[i][j], *B = ear_fir[i][j1], *D = ear_fir[i + 1][j], *E = ear_fir[i + 1][j1];
        for (int k = 0; k < TAPS; k++) h[e][k] = A[k] * a + B[k] * b + D[k] * c + E[k] * d;
        lag[e] = ear_lag[i][j] * a + ear_lag[i][j1] * b + ear_lag[i + 1][j] * c + ear_lag[i + 1][j1] * d;
    }
}

static void to_head(float x, float y, float z, float v[3])            /* right, up, ahead: from the seat's axes to the head's */
{
    const float qx = -head[0], qy = -head[1], qz = -head[2], qw = head[3], b = -z;      /* OpenXR has z towards the back */
    const float tx = 2 * (qy * b - qz * y), ty = 2 * (qz * x - qx * b), tz = 2 * (qx * y - qy * x);
    v[0] = x + qw * tx + qy * tz - qz * ty; v[1] = y + qw * ty + qz * tx - qx * tz; v[2] = -(b + qw * tz + qx * ty - qy * tx);
}

/* n samples of a line to both ears, gliding from what the voice was to what it must be: no clicks */
static void hear(glide *v, const float *l, int at0, int n, const float d[2], const float g[2], float h[2][TAPS], float ear[2][CHUNK])
{
    if (!v->on) { memcpy(v->d, d, sizeof v->d); memcpy(v->g, g, sizeof v->g); memcpy(v->h, h, sizeof v->h); }
    for (int e = 0; e < 2; e++) {
        float in[TAPS + CHUNK], was[CHUNK] = { 0 }, more[CHUNK] = { 0 }, turn[TAPS], turned = 0;
        for (int k = 0; k < n; k++) {
            const float f1 = (float)(k + 1) / (float)n, dl = v->d[e] + (d[e] - v->d[e]) * f1;
            const int i = (int)dl, p = at0 + k - i;
            const float f = dl - (float)i, a = l[(p + 1) & (LINE - 1)], b = l[p & (LINE - 1)], c = l[(p - 1) & (LINE - 1)], q = l[(p - 2) & (LINE - 1)];
            in[TAPS + k] = (b + 0.5f * f * (c - a + f * (2 * a - 5 * b + 4 * c - q + f * (3 * (b - c) + q - a)))) * (v->g[e] + (g[e] - v->g[e]) * f1);
        }
        memcpy(in, v->past[e], sizeof v->past[e]);
        memcpy(v->past[e], in + n, sizeof v->past[e]);
        for (int t = 0; t < TAPS; t++) { turn[t] = h[e][t] - v->h[e][t]; turned += fabsf(turn[t]); }
        for (int t = 0; t < TAPS; t++) { const float c = v->h[e][t], *x = in + TAPS - t; for (int k = 0; k < n; k++) was[k] += c * x[k]; }
        if (turned > 1e-4f) for (int t = 0; t < TAPS; t++) { const float c = turn[t], *x = in + TAPS - t; for (int k = 0; k < n; k++) more[k] += c * x[k]; }
        for (int k = 0; k < n; k++) ear[e][k] += was[k] + more[k] * (float)(k + 1) / (float)n;
        v->d[e] = d[e]; v->g[e] = g[e];
        if (turned > 1e-4f) memcpy(v->h[e], h[e], sizeof h[e]);
    }
    v->on = 1;
}

static void in_space(const float *const src[VR_SOURCES], int done, int n, float *out)
{
    /* the walls: where they are (left, right, floor, roof, back, front, metres) and where their echo comes from
     * shortcut: one direction per wall for all the sources; six echoes per source if they must move with it */
    static const float wall[WALLS] = { -1.9f, 2.7f, -1.3f, 2.0f, -3.0f, 4.0f };      /* not the same left and right: even echoes would sound inside the head */
    static const float from[WALLS][3] = { { -0.94f, 0, 0.34f }, { 0.94f, 0, 0.34f }, { 0, -0.64f, 0.77f }, { 0, 0.77f, 0.64f }, { 0, 0, -1 }, { 0, 0, 1 } };
    const float kw = 1 - expf(-2 * PI * 2500 / (float)rate_), kl = 1 - expf(-2 * PI * 120 / (float)rate_), ke = 1 - expf(-2 * PI * 5000 / (float)rate_), kc = 1 - expf(-2 * PI * 300 / (float)rate_);
    const float follow = 1 - expf(-(float)n / (0.006f * (float)rate_)), fall = expf(-1 / (0.08f * (float)rate_));
    const float m = (float)rate_ / C, most = LINE - CHUNK - 64;
    const int at0 = at + 1;
    float ear[2][CHUNK] = { { 0 } }, room[2][CHUNK] = { { 0 } }, h[2][TAPS], lag[2], d[2], g[2], v[3];
    for (int s = 0; s < VR_SOURCES; s++) for (int k = 0; k < n; k++) {
        line[s][(at0 + k) & (LINE - 1)] = src[s][done + k];
        quiet[s] = src[s][done + k] != 0 ? 0 : quiet[s] < 1 << 20 ? quiet[s] + 1 : quiet[s];
    }
    for (int w = 0; w < WALLS; w++) for (int k = 0; k < n; k++) line[VR_SOURCES + 3 + w][(at0 + k) & (LINE - 1)] = 0;
    for (int i = 0; i < n_paths; i++) {
        const path *p = &paths[i];
        const float usual = sqrtf(p->x * p->x + p->y * p->y + p->z * p->z), *s = is_placed[p->src] ? placed[p->src] : NULL;
        const float *l = line[p->src], P[3] = { s ? s[0] : p->x, s ? s[1] : p->y, s ? s[2] : p->z };
        float in[3], r, r_in = 0, way, gain;
        int was;
        if (quiet[p->src] > LINE + CHUNK) { voices[i].on = 0; continue; }      /* nothing of it left in the line: the next one starts from its own place */
        to_head(P[0] - head[4], P[1] - head[5], P[2] + head[6], v);
        r = fmaxf(sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), 0.15f);
        /* placed: the delay of the usual place, or a channel that goes from one thing to the next would whistle on its way;
         * and as loud as there at PLACED_REF, then gentler than nature: the game mixes its own levels */
        way = fminf((s ? usual : r) * m, most / 2);
        gain = s ? p->gain / usual * r * fmaxf(0.6f, fminf(1.6f, sqrtf(PLACED_REF / r))) : p->gain;
        ears_at(v[0] / r, v[1] / r, v[2] / r, h, lag);
        for (int e = 0; e < 2; e++) {
            d[e] = way + lag[e] + 2;
            g[e] = gain / fmaxf(r + lag[e] / m, 0.1f);           /* each ear's own distance */
            if (voices[i].on) { d[e] = voices[i].d[e] + (d[e] - voices[i].d[e]) * follow; g[e] = voices[i].g[e] + (g[e] - voices[i].g[e]) * follow; }
        }
        was = voices[i].on;
        hear(&voices[i], l, at0, n, d, g, h, ear);
        /* its echoes: later and weaker than the sound itself by the way they go; a source beyond the walls counts as just inside */
        for (int a = 0; a < 3; a++) { in[a] = fmaxf(wall[a * 2] * 0.9f, fminf(wall[a * 2 + 1] * 0.9f, P[a])); r_in += in[a] * in[a]; }
        r_in = fmaxf(sqrtf(r_in), 0.15f);
        for (int w = 0; w < WALLS; w++) {
            const float over = 2 * wall[w] - in[w / 2], long_ = sqrtf(fmaxf(0, r_in * r_in - in[w / 2] * in[w / 2]) + over * over);
            const float ed = fminf(way + (long_ - r_in) * m, most), eg = gain / r * r_in / long_ * echo;
            const float d0 = was ? echo_d[i][w] : ed, g0 = was ? echo_g[i][w] : eg, dd = (ed - d0) * follow / (float)n, dg = (eg - g0) * follow / (float)n;
            float *to = line[VR_SOURCES + 3 + w];
            for (int k = 0; k < n; k++) {
                const float dl = d0 + dd * (float)(k + 1);
                const int j = (int)dl, q = at0 + k - j;
                const float a = l[q & (LINE - 1)];
                to[(at0 + k) & (LINE - 1)] += (a + (l[(q - 1) & (LINE - 1)] - a) * (dl - (float)j)) * (g0 + dg * (float)(k + 1));
            }
            echo_d[i][w] = d0 + dd * (float)n; echo_g[i][w] = g0 + dg * (float)n;
        }
    }
    for (int w = 0; w < WALLS; w++) {
        float *l = line[VR_SOURCES + 3 + w];
        for (int k = 0; k < n; k++) l[(at0 + k) & (LINE - 1)] = echo_lp[w] += (l[(at0 + k) & (LINE - 1)] - echo_lp[w]) * ke;
        to_head(from[w][0], from[w][1], from[w][2], v);
        ears_at(v[0], v[1], v[2], h, lag);
        for (int e = 0; e < 2; e++) { d[e] = lag[e] + 40; g[e] = 1; }        /* 40: room for the nearer ear's lead */
        hear(&voices[MAX_PATH_ + w], l, at0, n, d, g, h, room);
    }
    for (int k = 0; k < n; k++) {
        float o[2], r[2] = { room[0][k], room[1][k] }, all = 0, top;
        at = (at + 1) & (LINE - 1);
        for (int s = 0; s < VR_SOURCES; s++) all += line[s][at];
        tail_step(all, kw, r);
        for (int e = 0; e < 2; e++) {                               /* the bass on the sound itself only: in the echoes it would blur the sides */
            low[e] += (ear[e][k] - low[e]) * kl; soft[e] += (r[e] - soft[e]) * kc;
            o[e] = (ear[e][k] + low[e] * bass + r[e] - soft[e]) * level;
        }
        /* too loud: both ears are turned down together, or the near ear would lose its lead */
        top = fmaxf(fabsf(o[0]), fabsf(o[1]));
        held = fmaxf(top, held * fall);
        if (held > 0.8f) { const float t = (0.8f + 0.2f * tanhf((held - 0.8f) / 0.2f)) / held; o[0] *= t; o[1] *= t; }
        out[k * 2] = o[0]; out[k * 2 + 1] = o[1];
    }
}

void vr_sound(const float *const src[VR_SOURCES], int n, float *out)
{
    const float w = 2 * C / HEAD / (float)rate_ / 2;                  /* the shadow's corner, bilinear */
    const float a0 = 1 / (1 + w), k1 = (1 - w) * a0;
    const float kb = 1 - expf(-2 * PI * 3500 / (float)rate_), kw = 1 - expf(-2 * PI * 2500 / (float)rate_), kl = 1 - expf(-2 * PI * 120 / (float)rate_);
    const float ks = 1 - expf(-2 * PI * 700 / (float)rate_), kf = 1 - expf(-2 * PI * BOARD_HZ / (float)rate_);
    const float follow = 1 - expf(-1 / (0.012f * (float)rate_));      /* a turning head: no clicks */
    if (room_ == VR_SOUND_SPACE) {
        for (int k = 0; k < n; k += CHUNK) in_space(src, k, n - k < CHUNK ? n - k : CHUNK, out + k * 2);
        return;
    }
    aim_paths();
    for (int k = 0; k < n; k++) {
        float ear[2] = { 0, 0 }, around[2] = { 0, 0 }, all = 0, wet;
        at = (at + 1) & (LINE - 1);
        for (int s = 0; s < VR_SOURCES; s++) all += src[s][k] * (s == 8 || s == 9 ? BOARD_MUSIC : 1);
        board[0] += (all - board[0]) * kf; board[1] += (board[0] - board[1]) * kf;
        line[BOARD_LINE][at] = board[1];
        wet = line[BOARD_LINE][(at - (int)(BOARD_DELAY * (float)rate_)) & (LINE - 1)] * BOARD_WET;
        line[VR_SOURCES][at] = all + wet; line[BOARD_RIGHT][at] = all - wet;
        if (hall) {
            const int i = hall_at / 2, j = i + 1 < hall_n ? i + 1 : 0;
            for (int s = 0; s < 2; s++) line[VR_SOURCES + 1 + s][at] = (float)(hall_at & 1 ? (hall[i * 2 + s] + hall[j * 2 + s]) / 2 : hall[i * 2 + s]) * hall_gain;
            if (++hall_at >= hall_n * 2) hall_at = 0;
        }
        for (int i = 0; i < n_paths; i++) for (int e = 0; e < 2; e++) {
            ear_now *q = &now[i][e];
            const ear_now *g = &want[i][e];
            const float *l = line[paths[i].src];
            float x, y;
            int d;
            q->d += (g->d - q->d) * follow; q->g += (g->g - q->g) * follow; q->sh += (g->sh - q->sh) * follow; q->b += (g->b - q->b) * follow;
            d = (int)q->d;
            x = l[(at - d) & (LINE - 1)]; x += (l[(at - d - 1) & (LINE - 1)] - x) * (q->d - (float)d);
            y = ((w + q->sh) * x + (w - q->sh) * zx[i][e]) * a0 + k1 * zy[i][e];
            zx[i][e] = x; zy[i][e] = y;
            zb[i][e] += (y - zb[i][e]) * kb;
            y += (zb[i][e] - y) * (q->b + (1 - q->b) * paths[i].dull);
            *(paths[i].src == VR_SOURCES + 1 || paths[i].src == VR_SOURCES + 2 ? &around[e] : &ear[e]) += y * q->g;
        }
        tail_step(all, kw, ear);
        for (int e = 0; e < 2; e++) {
            low[e] += (ear[e] - low[e]) * kl;                          /* on the ear's own sound: a separate path cancels part of it */
            soft[e] += (ear[e] - soft[e]) * ks;
            const float y = (ear[e] + (ear[e] - soft[e]) * crisp + low[e] * bass) * level + around[e], a = fabsf(y);             /* rounds off above 0.8 instead of clipping */
            out[k * 2 + e] = a < 0.8f ? y : copysignf(0.8f + 0.2f * tanhf((a - 0.8f) / 0.2f), y);
        }
    }
}
