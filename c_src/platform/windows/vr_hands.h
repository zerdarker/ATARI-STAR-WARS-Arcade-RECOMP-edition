/* vr_hands.h - where a pointing hand meets the game's picture. Plain numbers, so the test can use it.
 * Seat axes, from the eyes: x right, y up, z towards the back. */
#ifndef VR_HANDS_H
#define VR_HANDS_H
#include <math.h>

/* the ray from p along d against the picture (c: bottom left, bottom right, top right, top left corner).
 * x, y: the tube's units, 0..250 from the left, 0..280 from the top; 0 = it points away from it */
static inline int hand_points(const float p[3], const float d[3], const float c[4][3], float *x, float *y)
{
    float u[3], v[3], n[3], h[3], dn = 0, pn = 0, uu = 0, vv = 0, hu = 0, hv = 0;
    int i;
    for (i = 0; i < 3; i++) { u[i] = c[1][i] - c[0][i]; v[i] = c[3][i] - c[0][i]; }
    for (i = 0; i < 3; i++) n[i] = u[(i + 1) % 3] * v[(i + 2) % 3] - u[(i + 2) % 3] * v[(i + 1) % 3];
    for (i = 0; i < 3; i++) { dn += d[i] * n[i]; pn += (c[0][i] - p[i]) * n[i]; }
    if (dn * pn <= 0 || dn * dn < 0.03f * (n[0] * n[0] + n[1] * n[1] + n[2] * n[2])) return 0;      /* behind, or along it */
    for (i = 0; i < 3; i++) {
        h[i] = p[i] + d[i] * pn / dn - c[0][i];
        uu += u[i] * u[i]; vv += v[i] * v[i]; hu += h[i] * u[i]; hv += h[i] * v[i];
    }
    *x = hu / uu * 250;
    *y = (1 - hv / vv) * 280;
    return 1;
}

/* the converter's count that brings the sight to v (-128..127, a quarter of the game's units): the game's own
 * scaling (rhlim) backwards, with the lowest count and the spread it has learnt */
static inline int yoke_count(int lo, int spread, float v)
{
    int n;
    if (v > 126) v = 126;               /* past its end the game shrinks the spread, picture after picture */
    if (v < -132) v = -132;             /* a little under its start is how it learns the lowest count */
    n = lo + (int)floorf((v + 128) * 256 / (float)(256 + spread) + 0.5f);
    return n < 0 ? 0 : n > 255 ? 255 : n;
}

/* a pad's stick has really moved (counts, -128..127) since it last did: one that rests off its middle does not count */
static inline int pad_moved(double at[2], double x, double y)
{
    if (fabs(x - at[0]) + fabs(y - at[1]) < 40) return 0;
    at[0] = x; at[1] = y;
    return 1;
}
#endif
