/* Checks the smoothing on recorded games: rebuild every other picture from its two neighbours and
 * compare it with the one the game really drew.  relief_pair_test DUMP (RELIEF_DUMP=file sw_win.exe) */
#include <algorithm>
#include <chrono>
#include <map>
#include <string>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../relief_pair.h"
typedef std::vector<relief_stroke> strokes;
struct pic { double t; int phase; strokes s; };

static float gap(const relief_stroke &s, const strokes &real)
{
    float best = 1e9f;
    for (const auto &r : real) {
        const float d = std::max(hypotf(r.x0 - s.x0, r.y0 - s.y0), hypotf(r.x1 - s.x1, r.y1 - s.y1));
        if (d < best) best = d;
    }
    return best;
}
/* the pairing used until 31/12: nearest look-alike */
static void old_pair(const strokes &prev, const strokes &f, std::vector<int> &from)
{
    const float K = SCALE;
    from.assign(f.size(), -1);
    for (size_t k = 0; k < f.size(); k++) {
        const auto &s = f[k];
        float dx = K*(s.x1 - s.x0), dy = K*(s.y1 - s.y0), len2 = dx*dx + dy*dy, reach = len2 < 4 ? 24.f : 90.f, slack = 36 + .12f*len2, best = 1e30f, second = 1e30f, bx = 0, by = 0;
        for (size_t j = 0; j < prev.size(); j++) {
            const auto &t = prev[j];
            float ax = K*(s.x0 - t.x0), ay = K*(s.y0 - t.y0);
            if (fabsf(ax) > reach || fabsf(ay) > reach || t.rgb != s.rgb) continue;
            float ex = dx - K*(t.x1 - t.x0), ey = dy - K*(t.y1 - t.y0), shape = ex*ex + ey*ey, move = ax*ax + ay*ay;
            if (shape > slack || move > reach*reach) continue;
            float cost = move + 4*shape; bool other = fabsf(ax - bx) > 3 || fabsf(ay - by) > 3;
            if (cost < best) { if (other) second = best; best = cost; bx = ax; by = ay; from[k] = (int)j; }
            else if (cost < second && other) second = cost;
        }
        if (second < best*1.6f + 4) from[k] = -1;
    }
}
int main(int c, char **v)
{
    std::vector<pic> all; char line[200]; FILE *f = c > 1 ? fopen(v[1], "r") : NULL;
    if (!f) return 2;
    while (fgets(line, sizeof line, f)) {
        if (*line == 'P') { double t; int ph; sscanf(line, "P %lf %d", &t, &ph); all.push_back({ t, ph, {} }); continue; }
        char *e; relief_stroke r{}; r.x0 = strtof(line, &e); r.y0 = strtof(e, &e); r.x1 = strtof(e, &e); r.y1 = strtof(e, &e);
        r.rgb = (uint32_t)strtoul(e, &e, 10); r.z = strtol(e, &e, 10); r.join = strtol(e, &e, 10) != 0;
        if (all.back().phase > 0x10) all.back().s.push_back(r);
    }
    if (c > 2) {
        std::map<int, std::vector<float>> R; std::map<int, std::map<std::string,int>> W; std::vector<int> f1, f2, f3; struct dd { double a, b, v, w; }; std::map<int, std::vector<dd>> D;
        for (size_t i = 1; i + 2 < all.size(); i += 1) {
            const pic &a = all[i-1], &m = all[i], &b = all[i+1];
            if (a.phase <= 0x10 || a.phase != b.phase || a.phase != m.phase) continue;
            relief_link(a.s, m.s, f1); relief_link(m.s, b.s, f2); relief_link(a.s, b.s, f3);
            double v1 = 0, v2 = 0; 
            for (size_t k = 0; k < b.s.size(); k++) if (f2[k] >= 0 && f1[f2[k]] >= 0) {
                const auto &q = b.s[k], &p = m.s[f2[k]], &o = a.s[f1[f2[k]]];
                v1 += hypotf(p.x0-o.x0, p.y0-o.y0); v2 += hypotf(q.x0-p.x0, q.y0-p.y0);
            }
            if (v1 > 20 || v2 > 20) { R[a.phase].push_back((float)(v1 / (v1 + v2))); D[a.phase].push_back({ m.t - a.t, b.t - m.t, v1, v2 }); }
            const float u = (float)((m.t - a.t) / (b.t - a.t));
            for (size_t k = 0; k < b.s.size(); k++) if (f3[k] >= 0) {
                relief_stroke s = b.s[k]; const relief_stroke &o = a.s[f3[k]]; float mv = hypotf(s.x0-o.x0, s.y0-o.y0);
                s.x0 = o.x0 + (s.x0 - o.x0)*u; s.y0 = o.y0 + (s.y0 - o.y0)*u; s.x1 = o.x1 + (s.x1 - o.x1)*u; s.y1 = o.y1 + (s.y1 - o.y1)*u;
                if (gap(s, m.s) > 4) { char t[80]; float L = hypotf(s.x1-s.x0, s.y1-s.y0); sprintf(t, "coul%u %s mouv%s", b.s[k].rgb, L < .8 ? "point" : L < 20 ? "court" : "long", mv < 8 ? "<8" : mv < 20 ? "<20" : ">20"); W[a.phase][t]++; }
            }
        }
        for (auto &e : R) { auto &q = e.second; std::sort(q.begin(), q.end()); size_t n = q.size(); if (n < 10) continue;
            printf("%02X part du 1er pas: p5 %.2f p25 %.2f med %.2f p75 %.2f p95 %.2f |", e.first, q[n/20], q[n/4], q[n/2], q[3*n/4], q[n-1-n/20]);
            double et = 0, ep = 0; int nn = 0; std::map<int,int> iv;
            for (auto &d : D[e.first]) { iv[(int)(d.a + .5)]++; if (fabs(d.a - d.b) < 3) continue; nn++; et += fabs(log(d.v / d.a) - log(d.w / d.b)); ep += fabs(log(d.v) - log(d.w)); }
            if (nn) printf(" [ecart vitesse/temps %.3f vitesse/calcul %.3f n=%d]", et / nn, ep / nn, nn);
            for (auto &w : iv) if (w.second * 20 > (int)n) printf(" %dms:%d", w.first, w.second);
            std::vector<std::pair<int,std::string>> o; for (auto &w : W[e.first]) o.push_back({ -w.second, w.first }); std::sort(o.begin(), o.end());
            for (size_t i = 0; i < o.size() && i < 9; i++) printf(" %s=%d", o[i].second.c_str(), -o[i].first); puts(""); }
        return 0;
    }
    for (int algo = 0; algo < 2; algo++) {
        struct tot { double n = 0, linked = 0, wild = 0, err = 0, ms = 0, worst = 0, pics = 0, corners = 0, torn = 0; };
        std::map<int, tot> T;
        std::vector<int> from;
        for (size_t i = 1; i + 1 < all.size(); i += 2) {
            const pic &a = all[i - 1], &m = all[i], &b = all[i + 1];
            if (a.phase <= 0x10 || a.phase != b.phase || m.phase != a.phase) continue;
            tot &q = T[a.phase];
            std::vector<int> real; 
            auto t0 = std::chrono::steady_clock::now();
            algo ? relief_link(a.s, m.s, real) : old_pair(a.s, m.s, real);
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            q.ms += ms; q.worst = std::max(q.worst, ms); q.pics++;
            for (int k : real) { q.n++; q.linked += k >= 0; }
            for (size_t k = 1; k < real.size(); k++) if (m.s[k].join && real[k] >= 0 && real[k - 1] >= 0) {
                const auto &p = a.s[real[k - 1]], &r = a.s[real[k]];      /* joined now: was it joined where it comes from? */
                q.corners++; q.torn += hypotf(r.x0 - p.x1, r.y0 - p.y1) > 2;
            }
            algo ? relief_link(a.s, b.s, from) : old_pair(a.s, b.s, from);
            const float u = (float)((m.t - a.t) / (b.t - a.t));
            for (size_t k = 0; k < b.s.size(); k++) if (from[k] >= 0) {
                relief_stroke s = b.s[k]; const relief_stroke &o = a.s[from[k]];
                s.x0 = o.x0 + (s.x0 - o.x0)*u; s.y0 = o.y0 + (s.y0 - o.y0)*u; s.x1 = o.x1 + (s.x1 - o.x1)*u; s.y1 = o.y1 + (s.y1 - o.y1)*u;
                const float g = gap(s, m.s); q.err += std::min(g, 20.f); q.wild += g > 4; 
            }
        }
        for (auto &e : T) if (e.second.pics > 8) printf("%s phase %02X: relies %.1f%%  faux %.2f%%  ecart moyen %.2f  coins dechires %.2f%%  calcul %.2f ms (max %.1f)\n", algo ? "NOUVEAU" : "ancien ", e.first, 100*e.second.linked/e.second.n, 100*e.second.wild/e.second.n, e.second.err/e.second.n, 100*e.second.torn/std::max(1.0, e.second.corners), e.second.ms/e.second.pics, e.second.worst);
    }
    return 0;
}
