/* The sight takes the depth of its target, and the lasers still end on it. */
#include <vector>
#include <algorithm>
#include <stdint.h>
#include <math.h>
#include <stdio.h>
#include "../relief_pair.h"
static int bad;
static void check(const char *what, float got, float want)
{
    if (fabsf(got - want) > 0.02f) { printf("FAIL %s: %.3f, expected %.3f\n", what, got, want); bad = 1; }
}
static float run(relief_stroke target, bool soft, float *end, float cap = 2)
{
    float now = 0.5f;
    std::vector<relief_stroke> s;
    for (int i = 0; i < 100; i++) {
        relief_stroke sight = { 120, 140, 130, 140, 0.5f, 0.5f, 0, 1, true }, bolt = { 0, 0, 125, 140, 2, 0.5f, 0, 1, true };
        sight.sight = true; bolt.bolt = true;
        s = { target, sight, bolt };
        relief_aim(s, &now, 10, soft, cap);
    }
    check("bolt starts at the cannon", s[2].w0, 2);
    *end = s[2].w1;
    return now;
}
/* a trench 2 wide and 1.5 deep, the eye 1 above the floor, 0.3 right of the middle: x = 125 + 100 side / far */
static std::vector<relief_stroke> trench(void)
{
    std::vector<relief_stroke> s;
    const float c[4][2] = { { -1.3f, -0.5f }, { -1.3f, 1 }, { 0.7f, 1 }, { 0.7f, -0.5f } };
    for (const auto &p : c) {
        relief_stroke l = { 0 };
        l.w0 = 0.1f; l.w1 = 2.4f;                      /* nearness = 1 / far */
        l.x0 = 125 + 100 * p[0] * l.w0; l.y0 = 140 + 100 * p[1] * l.w0;
        l.x1 = 125 + 100 * p[0] * l.w1; l.y1 = 140 + 100 * p[1] * l.w1;
        s.push_back(l);
    }
    return s;
}

int main(void)
{
    float end;
    const auto t = trench();
    check("right wall", relief_wall(t, 125 + 70 * 1.5f, 140 + 20 * 1.5f), 1.5f);
    check("left wall", relief_wall(t, 125 - 130 * 0.8f, 140 - 10 * 0.8f), 0.8f);
    check("floor", relief_wall(t, 125 + 10 * 1.2f, 140 + 100 * 1.2f), 1.2f);
    check("open top", relief_wall(t, 125, 100), 0);
    check("nothing", relief_wall({}, 125, 100), 0);
    check("near ship", run({ 120, 130, 130, 150, 1.6f, 1.6f, 0, 1, true }, false, &end), 1.6f); check("bolt end", end, 1.6f);
    check("very near", run({ 120, 130, 130, 150, 3, 3, 0, 1, true }, false, &end), 2);
    check("trench", run({ 120, 130, 130, 150, 1.8f, 1.8f, 0, 1, true }, true, &end), 1.64f); check("bolt end", end, 1.64f);
    check("far ship", run({ 120, 130, 130, 150, 0.2f, 0.2f, 0, 1, true }, false, &end), 0.5f);
    check("ship elsewhere", run({ 20, 30, 30, 50, 1.6f, 1.6f, 0, 1, true }, false, &end), 0.5f);
    check("VR near wall", run({ 120, 130, 130, 150, 2.6f, 2.6f, 0, 1, true }, true, &end, 3), 2.4f); check("VR bolt end", end, 2.4f);
    check("VR limit", run({ 120, 130, 130, 150, 5, 5, 0, 1, true }, true, &end, 3), 3);
    check("cockpit", run({ 120, 130, 130, 150, 2, 2, 0, 1, true }, false, &end), 0.5f);
    check("wall line", run({ 0, 140, 250, 140, 0.3f, 3, 0, 1, true }, true, &end), 0.5f);
    puts(bad ? "FAIL" : "relief_aim OK");
    return bad;
}
