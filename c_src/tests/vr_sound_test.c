/* self-check of vr_sound.c: a click from each place reaches the right ear first and louder, turning the head swaps the
 * sides, the tail dies quickly, loud input never clips; full VR: the ears' cues. cl /I. tests\vr_sound_test.c */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../platform/windows/vr_sound.c"           /* whole: the test puts its own source anywhere */
#define RATE 44100
#define N 2048
static float voice[VR_SOURCES][N], ears[2 * N];
static const float *const src[VR_SOURCES] = { voice[0], voice[1], voice[2], voice[3], voice[4], voice[5], voice[6], voice[7], voice[8], voice[9], voice[10] };
static int failed;
static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); failed += !ok; }

/* energy per ear in ms windows, first arrival per ear */
static void click(int room, int s, const float *q, float e[2], int first[2], float *late)
{
    static const float still[3] = { 0, 0, 0 };
    float all = 0, end = 0, top = 0;
    vr_sound_init(RATE, room);
    vr_sound_head(q, still);
    e[0] = e[1] = 0; first[0] = first[1] = -1;
    for (int b = 0; b < 12; b++) {
        memset(voice, 0, sizeof voice);
        if (b == 0) for (int i = 0; i < 6; i++) voice[s][i] = i < 3 ? 0.9f : -0.9f;       /* short: the head shadows the highs */
        vr_sound(src, N, ears);
        for (int i = 0; i < N; i++) for (int k = 0; k < 2; k++) {
            const float v = ears[i * 2 + k];
            e[k] += v * v; all += v * v;
            if (b * N + i > RATE * 3 / 10) end += v * v;
            if (b == 0 && fabsf(v) > top) top = fabsf(v);
        }
        if (b == 0) for (int k = 0; k < 2; k++) for (int i = 0; i < N && first[k] < 0; i++) if (fabsf(ears[i * 2 + k]) > 0.02f) first[k] = i;
    }
    *late = end / all;
}

/* one source alone in full VR, heard with the head turned (degrees: to the right, up): energy per ear between two
 * frequencies, and how much sooner it reaches the right ear (microseconds) */
static float heard[2][N];
static void listen(float x, float y, float z, float right, float up)
{
    const float a = -right * PI / 360, b = up * PI / 360, still[3] = { 0, 0, 0 };
    const float q[4] = { cosf(a) * sinf(b), sinf(a) * cosf(b), -sinf(a) * sinf(b), cosf(a) * cosf(b) };      /* turned, then tipped back */
    vr_sound_init(RATE, VR_SOUND_SPACE);
    n_paths = 0; echo = 0; tail_gain = 0; bass = 0; add(0, x, y, z, 1, 0);
    vr_sound_head(q, still);
    memset(voice, 0, sizeof voice); voice[0][0] = 0.1f;
    vr_sound(src, N, ears);
    for (int i = 0; i < N; i++) for (int e = 0; e < 2; e++) heard[e][i] = ears[i * 2 + e];
}
static float dB(int e, float lo, float hi)
{
    float all = 0;
    for (float f = lo; f < hi; f += 50) {
        float c = 0, s = 0;
        for (int i = 0; i < 1000; i++) { c += heard[e][i] * cosf(2 * PI * f / RATE * (float)i); s += heard[e][i] * sinf(2 * PI * f / RATE * (float)i); }
        all += c * c + s * s;
    }
    return 10 * log10f(all * 50 / (hi - lo));
}
static float lead(void)
{
    static float l[2][N];
    float best = -1, at_ = 0;
    for (int e = 0; e < 2; e++) { float a = 0, b = 0; for (int i = 0; i < N; i++) { a += (heard[e][i] - a) * 0.2f; b += (a - b) * 0.2f; l[e][i] = b; } }      /* the lows carry the delay */
    for (int j = -450; j <= 450; j++) {                              /* tenths of a sample */
        float c = 0;
        for (int i = 50; i < 1000; i++) { const float p = (float)i + (float)j / 10; const int k = (int)p; c += l[1][i] * (l[0][k] + (l[0][k + 1] - l[0][k]) * (p - (float)k)); }
        if (c > best) best = c, at_ = (float)j;
    }
    return at_ / 10 / RATE * 1e6f;
}
static void cues(void)
{
    float a, b, c;
    listen(1.5f, 0, 0, 0, 0); a = lead(); b = dB(1, 2000, 8000) - dB(0, 2000, 8000);
    printf("right: %.0f us, %.1f dB\n", a, b);
    check(a > 600 && a < 900, "on the right: the right ear 0.6-0.9 ms first");
    check(b > 10 && b < 25, "on the right: 10-25 dB louder above 2 kHz");
    listen(-1.5f, 0, 0, 0, 0);
    check(fabsf(lead() + a) < 5 && fabsf(dB(0, 2000, 8000) - dB(1, 2000, 8000) - b) < 0.1f, "on the left: the mirror");
    listen(0.75f, 0, 1.3f, 0, 0);
    check(lead() > 250 && lead() < 450, "30 degrees to the right: half way");
    listen(0, 0, 1.5f, 0, 0); a = dB(1, 3000, 6000) - dB(1, 800, 1500); c = dB(1, 6000, 10000) - dB(1, 800, 1500);
    check(fabsf(lead()) < 5, "ahead: both ears together");
    listen(0, 0, -1.5f, 0, 0); b = dB(1, 3000, 6000) - dB(1, 800, 1500);
    printf("ahead v behind: %.1f dB\n", a - b);
    check(a - b > 3, "behind is duller than ahead");      /* the measured ear: 4.5 dB */
    listen(0, 1.15f, 0.96f, 0, 0); b = dB(1, 6000, 10000) - dB(1, 800, 1500);
    printf("above v ahead: %.1f dB\n", b - c);
    check(fabsf(b - c) > 2, "above does not sound like ahead");
    /* the head turns, the source stays: same sound as from the direction it then has */
    listen(0, 0, 1.5f, 90, 0); a = lead(); b = dB(0, 2000, 8000) - dB(1, 2000, 8000);
    check(a < -600 && b > 10, "head to the right: what was ahead is at the left ear");
    listen(1.5f, 0, 0, 90, 0);
    check(fabsf(lead()) < 5 && fabsf(dB(0, 2000, 8000) - dB(1, 2000, 8000)) < 0.1f, "turned towards the source: it is ahead");
    a = dB(1, 6000, 10000); listen(0, 0, 1.5f, 0, 0);
    check(fabsf(a - dB(1, 6000, 10000)) < 0.1f, "and sounds as if it had always been");
    listen(0, 1.5f, 0, 0, 90); a = dB(1, 6000, 10000); listen(0, 0, 1.5f, 0, 0);
    check(fabsf(a - dB(1, 6000, 10000)) < 0.2f, "head tipped back: what was above is ahead");
    {                                   /* too loud on the right: the ears are turned down together */
        float l = 0, r = 0, l1 = 0, r1 = 0;
        for (int loud = 0; loud < 2; loud++) {
            l1 = l; r1 = r; l = r = 0;
            vr_sound_init(RATE, VR_SOUND_SPACE); n_paths = 0; add(0, 1.5f, 0, 0, 1, 0);
            for (int b_ = 0; b_ < 6; b_++) {
                for (int i = 0; i < N; i++) voice[0][i] = ((b_ * N + i) / 20 & 1 ? 1.0f : -1.0f) * (loud ? 4 : 0.1f);
                vr_sound(src, N, ears);
                for (int i = 0; i < N; i++) l += ears[i * 2] * ears[i * 2], r += ears[i * 2 + 1] * ears[i * 2 + 1];
            }
        }
        check(fabsf(10 * log10f(r / l) - 10 * log10f(r1 / l1)) < 1, "much too loud: still on its side");
    }
    {                                   /* a pure tone, the head turning fast, calls of every size: no step in the sound */
        float last[2] = { 0, 0 }, was[2] = { 0, 0 }, worst = 0, top = 0;
        int t = 0;
        vr_sound_init(RATE, VR_SOUND_SPACE); n_paths = 0; echo = 0; tail_gain = 0; add(0, 1.5f, 0, 0, 1, 0);
        for (int b_ = 0; b_ < 200; b_++) {
            const float a_ = (float)t / RATE * 300 * PI / 360, q[4] = { 0, sinf(a_), 0, cosf(a_) }, still[3] = { 0, 0, 0 };
            const int n = 1 + (b_ * 379) % 1500;
            for (int i = 0; i < n; i++) voice[0][i] = 0.1f * sinf(2 * PI * 441 / RATE * (float)((t + i) % 4400));
            vr_sound_head(q, still); vr_sound(src, n, ears); t += n;
            for (int i = 0; i < n; i++) for (int e = 0; e < 2; e++) {
                const float v = ears[i * 2 + e];
                if (t > 4000) { worst = fmaxf(worst, fabsf(v - 2 * last[e] + was[e])); top = fmaxf(top, fabsf(v)); }
                was[e] = last[e]; last[e] = v;
            }
        }
        printf("sharpest bend %.4f of the peak (the tone itself: %.4f)\n", worst / top, powf(2 * PI * 441 / RATE, 2));
        check(worst / top < 0.008f, "the head turns fast: no clicks");
    }
}

/* a source that the game places: on that side; one that moves while it sounds keeps its pitch; NULL brings it back */
static void places(void)
{
    static const float left[3] = { -2, 0, 1 }, right[3] = { 2, 0, 1 }, far_[3] = { 8, 0, 8 };
    static const struct { const float *where; const char *what; } steps[] = {
        { left, "placed on the left: heard there" }, { right, "moved to the right while it sounds: heard there" }, { NULL, "no place: back ahead" } };
    static const float still[4] = { 0, 0, 0, 1 }, origin[3] = { 0, 0, 0 };
    float last = 0, t0 = 0, most = 0, least = 1e9f;
    vr_sound_init(RATE, VR_SOUND_SPACE); tail_gain = 0; echo = 0; vr_sound_head(still, origin);
    memset(voice, 0, sizeof voice);
    for (int s = 0; s < 3; s++) {
        float e[2] = { 0, 0 };
        vr_sound_place(4, steps[s].where);
        for (int b = 0; b < 6; b++) {
            for (int i = 0; i < N; i++) voice[4][i] = 0.1f * sinf(2 * PI * 1000 / RATE * (float)(((s * 6 + b) * N + i) % 44100));
            vr_sound(src, N, ears);
            if (b > 1) for (int i = 0; i < 2 * N; i++) e[i & 1] += ears[i] * ears[i];
        }
        const float d = 10 * log10f(e[1] / e[0]);
        printf("%.1f dB  ", d);
        check(s == 0 ? d < -4 : s == 1 ? d > 4 : fabsf(d) < 0.5f, steps[s].what);
    }
    vr_sound_place(4, left);
    for (int b = 0; b < 8; b++) {
        if (b == 4) vr_sound_place(4, far_);
        for (int i = 0; i < N; i++) voice[4][i] = 0.1f * sinf(2 * PI * 1000 / RATE * (float)((b * N + i) % 44100));
        vr_sound(src, N, ears);
        for (int i = 0; i < N; i++) {                                 /* the time between two rises through zero, in the right ear */
            const float v = ears[i * 2 + 1], t = (float)(b * N + i) - v / (v - last);
            if (last < 0 && v >= 0) { if (b > 1) { most = fmaxf(most, t - t0); least = fminf(least, t - t0); } t0 = t; }
            last = v;
        }
    }
    printf("pitch while it jumps from 2 m to 11 m: %.1f to %.1f Hz\n", RATE / most, RATE / least);
    check(RATE / most > 930 && RATE / least < 1075, "a jump does not whistle");
}

int main(void)
{
    static const float ahead[4] = { 0, 0, 0, 1 }, half_turn[4] = { 0, 1, 0, 0 };
    float e[2], late, peak = 0;
    int f[2];
    click(VR_SOUND_SPACE, 9, ahead, e, f, &late);
    printf("a source on the right: %.1f dB, %d samples between the ears\n", 10 * log10f(e[1] / e[0]), f[0] - f[1]);
    check(e[1] > 2 * e[0] && f[1] < f[0], "the right source is at the right ear first, and louder");
    click(VR_SOUND_SPACE, 9, half_turn, e, f, &late);
    check(e[0] > 2 * e[1] && f[0] < f[1], "head turned round: it is at the left ear");
    click(VR_SOUND_SPACE, 4, ahead, e, f, &late);
    printf("ahead, with the echoes: %.1f dB\n", 10 * log10f(e[1] / e[0]));
    check(fabsf(10 * log10f(e[1] / e[0])) < 1.5f && abs(f[0] - f[1]) < 2, "the enemies are straight ahead");      /* the room is uneven on purpose */
    check(late < 0.01f, "space: nothing left after 0.3 s");
    click(VR_SOUND_CABINET, 0, ahead, e, f, &late);
    check(fabsf(10 * log10f(e[1] / e[0])) < 0.5f, "the cabinet's two speakers balance");
    check(late < 0.001f, "cabinet: the resonance is short");
    {
        float fx = e[0], l, r;
        click(VR_SOUND_CABINET, 8, ahead, e, f, &late);
        check(fabsf(10 * log10f(fx / e[0]) - 4.8f) < 0.3f, "cabinet: the music 4.8 dB under the effects, as on the board");
        vr_sound_init(RATE, VR_SOUND_CABINET); memset(voice, 0, sizeof voice); voice[0][0] = 0.5f; vr_sound(src, N, ears);
        l = line[VR_SOURCES][1 + 595 + 2]; r = line[BOARD_RIGHT][1 + 595 + 2];
        check(l > 0.01f && fabsf(l + r) < 1e-6f, "cabinet: 13.5 ms later, added on the left, taken off on the right");
    }
    {
        static short hum[2 * 1000];                               /* left only, shorter than the run: it loops */
        float l = 0, r = 0;
        for (int i = 0; i < 1000; i++) hum[i * 2] = (short)(8000 * sinf((float)i * 2 * 3.14159265f / 50));
        memset(voice, 0, sizeof voice);
        vr_sound_init(RATE, VR_SOUND_CABINET); vr_sound_hall(hum, 1000, 1); vr_sound_head(ahead, voice[0]);
        for (int b = 0; b < 12; b++) {
            vr_sound(src, N, ears);
            for (int i = 0; i < N; i++) { l += ears[i * 2] * ears[i * 2]; r += ears[i * 2 + 1] * ears[i * 2 + 1]; }
        }
        for (int i = 0; i < 2 * N; i++) peak = fmaxf(peak, fabsf(ears[i]));
        check(l > 1.3f * r && peak > 0.01f, "the arcade outside: from its own side, still there after the loop");
        vr_sound_init(RATE, VR_SOUND_CABINET); vr_sound(src, N, ears);
        peak = 0;
        for (int i = 0; i < 2 * N; i++) peak = fmaxf(peak, fabsf(ears[i]));
        check(peak == 0, "no recording: silence");
    }
    cues();
    places();
    for (int room = 0; room < 2; room++) {
        vr_sound_init(RATE, room);
        for (int b = 0; b < 20; b++) {
            for (int s = 0; s < VR_SOURCES; s++) for (int i = 0; i < N; i++) voice[s][i] = ((b * N + i) / (40 + 7 * s)) & 1 ? 0.5f : -0.5f;
            vr_sound(src, N, ears);
            for (int i = 0; i < 2 * N; i++) if (!(fabsf(ears[i]) <= peak)) peak = fabsf(ears[i]);
        }
    }
    check(peak <= 1.0f, "too loud: rounded off, never over 1");
    return failed;
}
