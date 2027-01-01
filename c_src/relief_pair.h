/* relief essai: where each lit stroke of a picture was in the picture before it.
 *
 * The game draws its objects in the same order from one picture to the next, so the two lists are
 * aligned in order (as a text diff does) instead of looking for the nearest look-alike: identical
 * wall lines, letters and stars then keep their identity. */
#pragma once
#include <algorithm>
#include <math.h>
#include <stdint.h>
#include <vector>

struct relief_stroke {
    float x0, y0, x1, y1;      /* tube units, before the two eyes part */
    float w0, w1;              /* nearness of each end, 3072 / distance */
    uint32_t rgb;
    int z;
    bool join;                 /* starts where the lit stroke before it ended */
    bool bolt = false;         /* laser: redrawn from the cannon to the sight each time, not a thing that moves */
    bool sight = false;
    uint32_t id = 0;           /* which stroke of which ship. ESB: which instruction of the program wrote it; from RELIEF_DOT on, which star */
};
static const uint32_t RELIEF_DOT = 0x100000;

/* how well stroke b continues stroke a: over 0 is possible, 1 is perfect */
static float relief_same(const relief_stroke &a, const relief_stroke &b, float sx, float sy)
{
    if (a.bolt || b.bolt) return -9;
    const float ax = b.x0 - a.x0 - sx, ay = b.y0 - a.y0 - sy, bx = b.x1 - a.x1 - sx, by = b.y1 - a.y1 - sy;
    const float len = fabsf(a.x1 - a.x0) + fabsf(a.y1 - a.y0), lenb = fabsf(b.x1 - b.x0) + fabsf(b.y1 - b.y0);
    if ((len < 0.8f) != (lenb < 0.8f)) return -9;                 /* a dot stays a dot */
    const float reach = len < 0.8f ? 14.0f : 22.0f + 0.35f * (len > lenb ? len : lenb);
    const float move = 0.5f * (fabsf(ax + bx) + fabsf(ay + by));  /* of the middle */
    const float bend = fabsf(bx - ax) + fabsf(by - ay);           /* change of shape */
    float s = 1 - (move + bend) / reach;
    if (a.rgb != b.rgb) s -= 0.35f;                               /* flashing objects change colour */
    if (a.join != b.join) s -= 0.15f;
    return s;
}

static void relief_align(const std::vector<relief_stroke> &a, const std::vector<relief_stroke> &b,
                         std::vector<int> &from, float sx, float sy)
{
    const int n = (int)a.size(), m = (int)b.size(), w = m + 1;
    static std::vector<float> best;
    static std::vector<uint8_t> step;
    from.assign(m, -1);
    if (!n || !m) return;
    best.assign(2 * (size_t)w, 0);
    step.assign((size_t)(n + 1) * w, 0);
    for (int i = 1; i <= n; i++) {
        float *up = &best[(size_t)((i - 1) & 1) * w], *row = &best[(size_t)(i & 1) * w];
        uint8_t *st = &step[(size_t)i * w];
        row[0] = 0;
        for (int j = 1; j <= m; j++) {
            float v = up[j];
            uint8_t k = 1;
            if (row[j - 1] > v) { v = row[j - 1]; k = 2; }
            const float dx = b[j - 1].x0 - a[i - 1].x0 - sx, dy = b[j - 1].y0 - a[i - 1].y0 - sy;
            if (dx < 120 && dx > -120 && dy < 120 && dy > -120) {
                float s = relief_same(a[i - 1], b[j - 1], sx, sy);
                /* both carry on the outline of an object already followed: near walls grow fast */
                if (i > 1 && step[(size_t)(i - 1) * w + j - 1] == 3 && a[i - 1].join && b[j - 1].join && s > -0.9f) s += 0.5f;
                if (s > 0 && up[j - 1] + s > v) { v = up[j - 1] + s; k = 3; }
            }
            row[j] = v;
            st[j] = k;
        }
    }
    for (int i = n, j = m; i > 0 && j > 0;) {
        const uint8_t k = step[(size_t)i * w + j];
        if (k == 3) { from[j - 1] = i - 1; i--; j--; }
        else if (k == 1) i--;
        else j--;
    }
}

/* A ship rushing past: find how it grew and turned from the strokes already found, and look again with that.
 * One that still has too many strokes missing is unlinked whole (from = -2 - where it was): it then moves in one
 * step, in one piece, instead of coming apart. */
static void relief_ship(const std::vector<relief_stroke> &a, const std::vector<relief_stroke> &b, std::vector<int> &from, int k0, int k1)
{
    static std::vector<relief_stroke> pa, pb;
    static std::vector<int> pf;
    for (int pass = 0; pass < 3; pass++) {
        int linked = 0, lo = (int)a.size(), hi = -1;
        double m[3][5] = { { 0 } };
        for (int k = k0; k < k1; k++) if (from[k] >= 0) {
            const relief_stroke &p = a[from[k]], &q = b[k];
            linked++;
            if (from[k] < lo) lo = from[k];
            if (from[k] > hi) hi = from[k];
            const double r[2][5] = { { p.x0, p.y0, 1, q.x0, q.y0 }, { p.x1, p.y1, 1, q.x1, q.y1 } };
            for (int e = 0; e < 2; e++) for (int i = 0; i < 3; i++) for (int j = 0; j < 5; j++) m[i][j] += r[e][i] * r[e][j];
        }
        if (linked == k1 - k0 || !linked) return;
        if (pass == 2) {
            if (linked * 10 < (k1 - k0) * 9) for (int k = k0; k < k1; k++) if (from[k] >= 0) from[k] = -2 - from[k];
            return;
        }
        if (linked < 10) { pass = 1; continue; }
        bool flat = false;
        for (int i = 0; i < 3 && !flat; i++) {          /* least squares: b = affine map of a */
            m[i][i] += 1e-6;
            if (fabs(m[i][i]) < 1e-3) { flat = true; break; }
            for (int r = 0; r < 3; r++) if (r != i) {
                const double f = m[r][i] / m[i][i];
                for (int j = i; j < 5; j++) m[r][j] -= f * m[i][j];
            }
        }
        if (flat) { pass = 1; continue; }
        const float xx = (float)(m[0][3] / m[0][0]), xy = (float)(m[1][3] / m[1][1]), xc = (float)(m[2][3] / m[2][2]);
        const float yx = (float)(m[0][4] / m[0][0]), yy = (float)(m[1][4] / m[1][1]), yc = (float)(m[2][4] / m[2][2]);
        const int room = (k1 - k0) - linked + 30;
        lo = lo > room ? lo - room : 0;
        hi = hi + room < (int)a.size() ? hi + room : (int)a.size() - 1;
        static std::vector<uint8_t> taken;              /* strokes other objects already hold */
        taken.assign(a.size(), 0);
        for (int k = 0; k < (int)b.size(); k++) if ((k < k0 || k >= k1) && from[k] >= 0) taken[from[k]] = 1;
        static std::vector<int> where;
        pa.clear(); where.clear();
        for (int i = lo; i <= hi; i++) if (!taken[i] && !a[i].bolt && a[i].rgb == b[k0].rgb) {
            relief_stroke p = a[i];
            p.x0 = xx * a[i].x0 + xy * a[i].y0 + xc; p.y0 = yx * a[i].x0 + yy * a[i].y0 + yc;
            p.x1 = xx * a[i].x1 + xy * a[i].y1 + xc; p.y1 = yx * a[i].x1 + yy * a[i].y1 + yc;
            pa.push_back(p); where.push_back(i);
        }
        pb.assign(b.begin() + k0, b.begin() + k1);
        relief_align(pa, pb, pf, 0, 0);
        int now = 0;
        for (int f : pf) now += f >= 0;
        if (now < linked) { pass = 1; continue; }
        for (int k = k0; k < k1; k++) from[k] = pf[k - k0] >= 0 ? where[pf[k - k0]] : -1;
    }
}

/* A TIE is always the same 94 strokes in the same order, whichever way it has turned: which of them carry on
 * the one before tells it from anything else.  Where does each one start? */
static void relief_ties(const std::vector<relief_stroke> &s, std::vector<int> &at)
{
    static const char tie[] = "0111111111111111111111101101111111111111111111111111111111110111111011011011111101111110111111";
    const int n = (int)sizeof tie - 1;
    at.clear();
    for (int i = 0; i + n <= (int)s.size(); i++) {
        int k = 0;
        while (k < n && !s[i + k].bolt && s[i + k].join == (tie[k] == '1') && s[i + k].rgb == s[i].rgb) k++;
        if (k == n) { at.push_back(i); i += n - 1; }
    }
}

static void relief_link(const std::vector<relief_stroke> &a, const std::vector<relief_stroke> &b, std::vector<int> &from)
{
    relief_align(a, b, from, 0, 0);
    /* An object rushing past grows too fast for the test above.  Its strokes come in the same order: where as many
     * are left over on both sides, between two that were found, and drawn alike, they are the same ones. */
    const int n = (int)a.size(), m = (int)b.size();
    for (int j = 0, i = 0; j < m;) {
        if (from[j] >= 0) { i = from[j++] + 1; continue; }
        int je = j;
        while (je < m && from[je] < 0) je++;
        const int ie = je < m ? from[je] : n;
        bool same = ie - i == je - j;
        for (int k = 0; same && k < je - j; k++) {
            const relief_stroke &p = a[i + k], &q = b[j + k];
            same = !p.bolt && !q.bolt && p.rgb == q.rgb && p.join == q.join && fabsf(p.x0 - q.x0) < 120 && fabsf(p.y0 - q.y0) < 120
                /* not the stars; an edge seen end-on is a dot too, but in a chain */
                && (p.join || fabsf(p.x1 - p.x0) + fabsf(p.y1 - p.y0) >= 0.8f || fabsf(q.x1 - q.x0) + fabsf(q.y1 - q.y0) >= 0.8f);
        }
        if (same) for (int k = 0; k < je - j; k++) from[j + k] = i + k;
        j = je;
    }
    for (int j = 0, je; j < m; j = je) {                /* the green ships and towers near enough to come apart */
        je = j + 1;
        if (b[j].rgb << 8 != 0x00FF0000u) continue;
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        while (je < m && b[je].rgb == b[j].rgb && fabsf(b[je].x0 - b[je - 1].x1) + fabsf(b[je].y0 - b[je - 1].y1) < 60) je++;
        for (int k = j; k < je; k++) {
            if (b[k].x1 < x0) x0 = b[k].x1;
            if (b[k].x1 > x1) x1 = b[k].x1;
            if (b[k].y1 < y0) y0 = b[k].y1;
            if (b[k].y1 > y1) y1 = b[k].y1;
        }
        if (je - j >= 12 && y0 < 255 && (x1 - x0 > 30 || y1 - y0 > 30)) relief_ship(a, b, from, j, je);
    }
    /* the TIEs: stroke for stroke, or a turning one takes its own strokes for one another */
    static std::vector<int> ta, tb;
    relief_ties(a, ta); relief_ties(b, tb);
    static const int TIE = 94;
    const bool order = ta.size() == tb.size();          /* the game keeps them in the same order */
    static std::vector<uint8_t> used;
    used.assign(ta.size(), 0);
    for (size_t j = 0; j < tb.size(); j++) {
        int pick = -1;
        float best = 120;
        for (size_t i = 0; i < ta.size(); i++) {
            if (used[i] || (order && i != j)) continue;
            float dx = 0, dy = 0;
            for (int k = 0; k < TIE; k++) { dx += b[tb[j] + k].x0 - a[ta[i] + k].x0; dy += b[tb[j] + k].y0 - a[ta[i] + k].y0; }
            const float d = (fabsf(dx) + fabsf(dy)) / TIE;
            if (d < best) { best = d; pick = (int)i; }
        }
        if (pick < 0) continue;
        used[pick] = 1;
        for (int k = 0; k < m; k++) {                   /* nothing else keeps a stroke of this TIE */
            const int f = from[k] >= 0 ? from[k] : -2 - from[k];
            if (from[k] != -1 && f >= ta[pick] && f < ta[pick] + TIE) from[k] = -1;
        }
        for (int k = 0; k < TIE; k++) from[tb[j] + k] = ta[pick] + k;
    }
}

/* The Empire's objects are drawn by unrolled code: one instruction, one stroke.  So the id says which stroke of
 * the object it is, whatever is hidden or turned, and going back to a lower id starts another object. */
struct relief_obj { int k0, k1; };
static void relief_objects(const std::vector<relief_stroke> &s, std::vector<relief_obj> &out)
{
    out.clear();
    for (int k = 0, e, n = (int)s.size(); k < n; k = e) {
        e = k + 1;
        if (!s[k].id || s[k].id >= RELIEF_DOT) continue;
        while (e < n && s[e].id > s[e - 1].id && s[e].id >> 16 == s[k].id >> 16) e++;
        if (e - k >= 3) out.push_back({ k, e });
    }
}

static void relief_ids(const std::vector<relief_stroke> &a, const std::vector<relief_stroke> &b, std::vector<int> &from)
{
    static std::vector<relief_obj> oa, ob;
    static std::vector<int> pick;
    struct pair { float d; int i, j; };
    static std::vector<pair> all;
    relief_objects(a, oa); relief_objects(b, ob);
    all.clear();
    static std::vector<float> gain, sum;                /* the legs of a walker are alike and close together: take them in the order they are drawn in */
    const int na = (int)oa.size(), nb = (int)ob.size();
    gain.assign((size_t)na * nb, 0); sum.assign((size_t)(na + 1) * (nb + 1), 0);
    for (int j = 0; j < (int)ob.size(); j++) for (int i = 0; i < (int)oa.size(); i++) {
        int n = 0;
        float dx = 0, dy = 0;
        for (int p = oa[i].k0, q = ob[j].k0; p < oa[i].k1 && q < ob[j].k1;) {
            if (a[p].id < b[q].id) p++;
            else if (a[p].id > b[q].id) q++;
            else { n++; dx += b[q].x0 - a[p].x0; dy += b[q].y0 - a[p].y0; p++; q++; }
        }
        const int most = std::max(oa[i].k1 - oa[i].k0, ob[j].k1 - ob[j].k0);
        if (n * 2 >= most && (fabsf(dx) + fabsf(dy)) / n < 200) { all.push_back({ (fabsf(dx) + fabsf(dy)) / n, i, j }); gain[(size_t)j * na + i] = 250 - all.back().d; }
    }
    const auto best = [&](int i, int j) -> float & { return sum[(size_t)j * (na + 1) + i]; };      /* of the first i and the first j objects */
    for (int j = 1; j <= nb; j++) for (int i = 1; i <= na; i++) {
        const float g = gain[(size_t)(j - 1) * na + i - 1];
        best(i, j) = std::max(std::max(best(i - 1, j), best(i, j - 1)), g > 0 ? best(i - 1, j - 1) + g : 0);
    }
    std::sort(all.begin(), all.end(), [](const pair &x, const pair &y) { return x.d < y.d; });
    pick.assign(ob.size(), -1);
    static std::vector<uint8_t> used;
    used.assign(oa.size(), 0);
    for (int i = na, j = nb; i > 0 && j > 0;) {
        if (best(i, j) == best(i - 1, j)) i--;
        else if (best(i, j) == best(i, j - 1)) j--;
        else { i--; j--; pick[j] = i; used[i] = 1; }
    }                                                   /* what is left over (an order that changed): the closest */
    for (const auto &p : all) if (pick[p.j] < 0 && !used[p.i]) { pick[p.j] = p.i; used[p.i] = 1; }
    static std::vector<uint8_t> held;                   /* strokes of a that are spoken for */
    held.assign(a.size(), 0);
    for (int j = 0; j < (int)ob.size(); j++) if (pick[j] >= 0)
        for (int p = oa[pick[j]].k0; p < oa[pick[j]].k1; p++) held[p] = 1;
    for (int k = 0; k < (int)b.size(); k++) {
        const int f = from[k] >= 0 ? from[k] : -2 - from[k];
        if (from[k] != -1 && (held[f] || a[f].id >= RELIEF_DOT || b[k].id >= RELIEF_DOT)) from[k] = -1;
    }
    for (int j = 0; j < (int)ob.size(); j++) if (pick[j] >= 0) {
        const relief_obj &o = oa[pick[j]];
        for (int p = o.k0, q = ob[j].k0; q < ob[j].k1; q++) {
            while (p < o.k1 && a[p].id < b[q].id) p++;
            from[q] = p < o.k1 && a[p].id == b[q].id ? p : -1;
        }
    }
    static int dot[256];                                /* the stars and the ground's dots; one that jumps is a new one */
    for (int &d : dot) d = -1;
    for (int k = 0; k < (int)a.size(); k++) if (a[k].id >= RELIEF_DOT) dot[a[k].id & 255] = k;
    for (int k = 0; k < (int)b.size(); k++) if (b[k].id >= RELIEF_DOT) {
        const int p = dot[b[k].id & 255];
        if (p >= 0 && fabsf(b[k].x0 - a[p].x0) + fabsf(b[k].y0 - a[p].y0) < 60) { from[k] = p; dot[b[k].id & 255] = -1; }
    }
}

/* A stroke with no counterpart: its corners follow the corners they touch, else the nearest stroke in
 * the list.  link[] leads from here to there. */
static bool relief_follow(const std::vector<relief_stroke> &here, const std::vector<int> &link,
                          const std::vector<relief_stroke> &there, size_t k, bool end, float *dx, float *dy)
{
    const float x = end ? here[k].x1 : here[k].x0, y = end ? here[k].y1 : here[k].y0;
    float best = 40;
    for (int j = (int)k - 10; j <= (int)k + 10; j++) {
        if (j < 0 || j >= (int)here.size() || link[j] < 0) continue;
        const relief_stroke &h = here[j], &t = there[link[j]];
        const float d0 = fabsf(h.x0 - x) + fabsf(h.y0 - y), d1 = fabsf(h.x1 - x) + fabsf(h.y1 - y);
        if (d0 < best) { best = d0; *dx = t.x0 - h.x0; *dy = t.y0 - h.y0; }
        if (d1 < best) { best = d1; *dx = t.x1 - h.x1; *dy = t.y1 - h.y1; }
    }
    return best < 40;
}

/* The trench is empty between its panels: how near is the wall or the floor at x,y?  Its long lines all
 * leave from one far point, and on a flat side the nearness grows evenly away from it: the two lines
 * around x,y give it.  0 over the open top, or when they are not there. */
static float relief_wall(const std::vector<relief_stroke> &s, float x, float y)
{
    struct ray { float fx, fy, x, y, w; };             /* the far point it leaves from; its near end */
    static std::vector<ray> r;
    static std::vector<float> vx, vy;
    r.clear(); vx.clear(); vy.clear();
    for (const auto &p : s) {
        if (p.sight || p.bolt || p.w0 == 2 || p.w1 == 2 || fabsf(p.w1 - p.w0) < 0.5f) continue;
        const float t = -p.w0 / (p.w1 - p.w0), fx = p.x0 + (p.x1 - p.x0) * t, fy = p.y0 + (p.y1 - p.y0) * t;
        if (p.w1 > p.w0) r.push_back({ fx, fy, p.x1, p.y1, p.w1 });
        else r.push_back({ fx, fy, p.x0, p.y0, p.w0 });
        vx.push_back(fx); vy.push_back(fy);
    }
    if (r.size() < 3) return 0;
    std::sort(vx.begin(), vx.end()); std::sort(vy.begin(), vy.end());
    const float fx = vx[vx.size() / 2], fy = vy[vy.size() / 2], dx = x - fx, dy = y - fy;
    const ray *side[2] = { NULL, NULL };
    float turn[2] = { 3.0f, 3.0f };                    /* the nearest line each way round */
    for (const auto &q : r) {
        if (fabsf(q.fx - fx) + fabsf(q.fy - fy) > 6) continue;
        const float ax = q.x - fx, ay = q.y - fy, a = atan2f(dx * ay - dy * ax, dx * ax + dy * ay);
        if (fabsf(a) < turn[a > 0]) { turn[a > 0] = fabsf(a); side[a > 0] = &q; }
    }
    if (!side[0] || !side[1] || turn[0] + turn[1] > 3.0f) return 0;
    const float up = atan2f(dx * -1, -dy);             /* the open top is up the screen (y small) */
    if (up > -turn[0] && up < turn[1]) return 0;
    const float ax = side[0]->x - fx, ay = side[0]->y - fy, bx = side[1]->x - fx, by = side[1]->y - fy;
    const float det = ax * by - ay * bx;
    if (fabsf(det) < 1) return 0;
    return ((dx * by - dy * bx) * side[0]->w + (ax * dy - ay * dx) * side[1]->w) / det;
}

/* The sight goes as near as the object under it, or the eyes see it double, behind the target.  With
 * nothing under it, it goes back to 0.5, its distance for far targets.  The lasers still end on it.
 * now: the nearness it has; soft: in the trench, with its gentle cap (see draw_stroke); cap: the nearest
 * anything is drawn; the gentle cap scales with it; under: what the game itself knows to be there,
 * which may also be farther than 0.5. */
static void relief_aim(std::vector<relief_stroke> &s, float *now, double ms, bool soft, float cap = 2,
                       float (*under)(const std::vector<relief_stroke> &, float, float) = nullptr)
{
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, want = 0.5f;
    for (const auto &p : s) if (p.sight) {
        x0 = fminf(x0, fminf(p.x0, p.x1)); x1 = fmaxf(x1, fmaxf(p.x0, p.x1));
        y0 = fminf(y0, fminf(p.y0, p.y1)); y1 = fmaxf(y1, fmaxf(p.y0, p.y1));
    }
    if (x1 < x0) { *now = 0.5f; return; }
    const float x = (x0 + x1) / 2, y = (y0 + y1) / 2;
    if (under) want = under(s, x, y);
    for (const auto &p : s) {
        if (p.id >= RELIEF_DOT) continue;              /* ESB: snow, counted as a whole in `under`, and stars */
        if (p.sight || p.bolt || (p.w0 == p.w1 && (p.w0 == 1 || p.w0 == 2))) continue;   /* 1: no distance, 2: cockpit, score */
        if (fabsf(p.w1 - p.w0) > 0.5f) continue;       /* a wall or floor line running away, not a target */
        const float dx = p.x1 - p.x0, dy = p.y1 - p.y0, len2 = dx * dx + dy * dy;
        float t = len2 > 0 ? ((x - p.x0) * dx + (y - p.y0) * dy) / len2 : 0;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        if (hypotf(p.x0 + dx * t - x, p.y0 + dy * t - y) > 14) continue;
        want = fmaxf(want, p.w0 + (p.w1 - p.w0) * t);
    }
    if (soft) want = fmaxf(want, relief_wall(s, x, y));
    want *= 2 / cap;
    if (soft && want > 1) want = want >= 3 ? 2 : want - (want - 1) * (want - 1) / 4;
    want *= cap / 2;
    if (want > cap) want = cap;
    *now += (want - *now) * (float)(1 - exp(-ms / 60));
    for (auto &p : s) {
        if (p.sight) p.w0 = p.w1 = *now;
        else if (p.bolt) {
            p.w0 = 2 + (*now - 2) * (2 - p.w0) / 1.5f;
            p.w1 = 2 + (*now - 2) * (2 - p.w1) / 1.5f;
        }
    }
}
