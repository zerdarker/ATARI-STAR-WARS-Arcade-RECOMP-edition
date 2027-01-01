/* a hand pointing at the picture. build and run: cl /I. tests\vr_hands_test.c && vr_hands_test */
#include <stdio.h>
#include "platform/windows/vr_hands.h"
static int fails;
static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); fails += !ok; }

int main(void)
{
    /* a leaning screen, like the cabinet's: 50 x 40 cm, 80 cm ahead, its top further away */
    static const float c[4][3] = { { -.25f, -.4f, -.8f }, { .25f, -.4f, -.8f }, { .25f, -.05f, -1 }, { -.25f, -.05f, -1 } };
    const float hand[3] = { .2f, -.5f, -.3f }, away[3] = { 0, 0, 1 }, along[3] = { 1, 0, 0 };
    float worst = 0, x = -1, y = -1, x2, y2;
    for (float u = 0; u <= 1; u += .125f) for (float v = 0; v <= 1; v += .125f) {
        float d[3];
        for (int i = 0; i < 3; i++) d[i] = c[0][i] + u * (c[1][i] - c[0][i]) + v * (c[3][i] - c[0][i]) - hand[i];
        if (!hand_points(hand, d, c, &x, &y)) { worst = 999; continue; }
        worst = fmaxf(worst, fmaxf(fabsf(x - u * 250), fabsf(y - (1 - v) * 280)));
    }
    check(worst < .05f, "it lands where the hand points, all over the picture");
    { const float d[3] = { 0, .1f, -1 }, r[3] = { .1f, .1f, -1 }, up[3] = { 0, .2f, -1 };
      hand_points(hand, d, c, &x, &y);
      hand_points(hand, r, c, &x2, &y2); check(x2 > x + 5 && fabsf(y2 - y) < 1, "hand to the right: right");
      hand_points(hand, up, c, &x2, &y2); check(y2 < y - 5 && fabsf(x2 - x) < 1, "hand raised: up"); }
    { const float d[3] = { 0, .1f, -1 }, moved[3] = { .25f, -.5f, -.3f };
      hand_points(hand, d, c, &x, &y); hand_points(moved, d, c, &x2, &y2);
      check(fabsf(x2 - x - 25) < .5f, "hand moved 5 cm without turning: 5 cm on the screen"); }
    check(!hand_points(hand, away, c, &x, &y) && !hand_points(hand, along, c, &x, &y), "pointing away: nothing");
    worst = 0;
    for (int lo = 0; lo <= 50; lo += 10) for (int sp = 0; sp <= 60; sp += 20) for (int v = -112; v <= 112; v++) {
        if (lo + (v + 128) * 256 / (256 + sp) > 254) continue;                   /* further than the converter counts */
        const int a = yoke_count(lo, sp, (float)v) - lo, got = a + ((a * sp) >> 8) - 128;          /* rhlim */
        worst = fmaxf(worst, fabsf((float)(got - v)));
    }
    check(worst <= 2, "the game's scaling, there and back, within 2 of 256");
    { int bad = 0;
      for (int lo = 0; lo <= 80; lo++) for (int sp = 0; sp < 256; sp++) { const int a = yoke_count(lo, sp, 500) - lo; bad |= a + ((a * sp) >> 8) > 255; }
      check(!bad, "off the picture: never past the end of the scale"); }
    { double at[2] = { 0, 0 };
      int moved = pad_moved(at, 60, 0), rest = 0;
      for (int i = 0; i < 100; i++) rest |= pad_moved(at, 60 + i % 9, -(i % 7));
      check(moved && !rest && pad_moved(at, 0, 0), "a pad takes over when it moves, not while it rests off its middle"); }
    return fails != 0;
}
