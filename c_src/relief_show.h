/* relief_show.h - from the vector generator to the screen: the distance of each stroke, smoothing between
 * two results, and one picture per eye.  Shared by Star Wars (app.cpp) and The Empire Strikes Back
 * (esb_src/emu_main.cpp, inside its namespace: each game has its own chips).  Each one defines first: vr,
 * main_mem(), PHASE, POT_PITCH, POT_YAW, st, SW, text_screen(), in_trench(), machine_ms(), aim_under (or a null
 * pointer: see relief_aim), RESULT_MAX (ms: two results further apart than that are two scenes); and later read_strokes(). */
static void read_strokes(const avg *a, std::vector<relief_stroke> &out);     /* the lit strokes, with the nearness of both ends */

/* native VR draws the trench this much farther, so bigger: a wall you brush would be 13 cm from your face */
#define VR_TRENCH 0.7f

/* 3072 / distance; at or behind the eye is very near; a laser bolt goes straight from its cannon (2) to the sight (0.5) */
static float nearness(unsigned d)
{
    if (d >= 0x8000) return vr ? 1.5f * PLAT_VR_NEAREST / VR_TRENCH : 3;      /* where the gentle cap is full */
    if (d == RELIEF_SIGHT) return 0.5f;
    if (d >= RELIEF_BOLT && d < RELIEF_BOLT + 8) return d == RELIEF_BOLT + 7 ? 0.5f : 0.5f + 1.5f / (1 << (d - RELIEF_BOLT));
    return 3072.0f / d;
}

static void stroke_depths(const avg *a, std::vector<unsigned> &dist)
{
    /* a stroke with no distance takes the one of its neighbours, before or after it, or a ship splits in
       two. A blank move longer than 12 units starts another object. */
    dist.assign(a->nvect, 0);
    for (int dir = 0; dir < 2; dir++) {
        unsigned near = 0;
        for (uint32_t n = 0; n < a->nvect; n++) {
            const uint32_t i = dir ? a->nvect - 1 - n : n;
            const avg_point *p = &a->vect[i];
            if (!p->z && i && (abs(p->x - a->vect[i - 1].x) > 12 << 16 || abs(p->y - a->vect[i - 1].y) > 12 << 16)) {
                if (!dir) near = 0;
                if (!dist[i]) dist[i] = p->depth ? p->depth : near;
                if (dir) near = 0;
                continue;
            }
            if (p->depth) near = p->depth;
            if (!dist[i]) dist[i] = p->depth ? p->depth : near;
        }
    }
}

/* the flash when you are hit ends in a frame far outside the tube: never seen on the cabinet, a big square around you in the headset */
static bool off_tube(float x0, float y0, float x1, float y1)
{
    return vr && hypotf(x1 - x0, y1 - y0) > 300
        && ((x0 < -50 && x1 < -50) || (x0 > 300 && x1 > 300) || (y0 < -10 && y1 < -10) || (y0 > 290 && y1 > 290));
}

static uint64_t shown_run = ~0ull;

struct picture {
    double t;                  /* machine ms */
    bool still;                /* text screens: nothing to smooth, and the letters look alike */
    std::vector<relief_stroke> s;
};

/* one stroke, one picture per eye */
static void draw_stroke(const relief_stroke &s)
{
    /* native VR: the same curve, let through nearer */
    static const float K = vr ? PLAT_VR_NEAREST / 2 : 1;
    const float px = s.x0, py = s.y0, x = s.x1, y = s.y1, w0 = s.w0 / K, w1 = s.w1 / K;
    static const float cross = getenv("RELIEF_CROISE") ? -1.0f : 1.0f;   /* swap the two halves */
    const float vy = 1.0f;                                               /* headset, half SBS: full height */
    const float hw = plat_wide ? 125.0f * 4 / 3 : 125.0f;
    /* The nearness is capped at 2: a long wall line must bend where the cap starts, or its middle sits
     * farther than the panels laid on it. In the trench the cap comes in gently from 1 to 3, so the floor
     * lines curve a little instead of breaking. w runs linearly along a stroke on screen. */
    const bool soft = in_trench() && s.w0 != 2 && s.w1 != 2 && !s.bolt && !s.sight;   /* exactly 2: cockpit, score, lines in the middle of the floor */
    float cut[12] = { 0 }, sx[12], sy[12], sw[12];
    int pieces = 0;
    const float lo = soft ? 1.0f : 2.0f, inc = soft ? 0.25f : 1.0f;
    for (int i = 0; i < (soft ? 9 : 1) && w0 != w1; i++) {
        const float t = ((w1 > w0 ? lo + i * inc : lo + ((soft ? 8 : 0) - i) * inc) - w0) / (w1 - w0);
        if (t > 0 && t < 1 && pieces < 10) cut[++pieces] = t;
    }
    cut[++pieces] = 1;
    for (int i = 0; i <= pieces; i++) {
        const float w = w0 + (w1 - w0) * cut[i];
        sx[i] = px + (x - px) * cut[i]; sy[i] = py + (y - py) * cut[i];
        sw[i] = !soft || w <= 1 ? w : w >= 3 ? 2 : w - (w - 1) * (w - 1) / 4;
    }
    if (vr) {
        for (int k = 0; k < pieces; k++)
            plat_vr_line(sx[k], sy[k], K * fminf(sw[k], 2), sx[k + 1], sy[k + 1], K * fminf(sw[k + 1], 2), s.rgb, s.z);
        return;
    }
    static const bool flat = getenv("RELIEF_CASQUE") == NULL;            /* no headset at all: the game's own picture */
    if (flat) { plat_video_line(px, py, x, y, s.rgb, s.z); return; }
    for (int k = 0; k < pieces; k++)
    for (int eye = -1; eye <= 1; eye += 2) {
        const float cx = 125.0f + cross * eye * hw / 2;
        float X0 = sx[k] + eye * 5.0f * (1 - (sw[k] > 2 ? 2 : sw[k])), X1 = sx[k + 1] + eye * 5.0f * (1 - (sw[k + 1] > 2 ? 2 : sw[k + 1]));
        /* clip to this eye's picture (Liang-Barsky) so nothing spills into the other half */
        float dX = X1 - X0, dY = sy[k + 1] - sy[k], t0 = 0, t1 = 1;
        const float q[4][2] = { { -dX, X0 - (125 - hw) }, { dX, 125 + hw - X0 }, { -dY, sy[k] }, { dY, 280 - sy[k] } };
        for (int j = 0; j < 4; j++) {
            float d = q[j][0], n = q[j][1];
            if (d == 0) { if (n < 0) t1 = -1; }
            else if (d < 0) { if (n / d > t0) t0 = n / d; }
            else if (n / d < t1) t1 = n / d;
        }
        if (t0 > t1) continue;
        plat_video_line(cx + (X0 + dX * t0 - 125) / 2, 140 + (sy[k] + dY * t0 - 140) * vy,
                        cx + (X0 + dX * t1 - 125) / 2, 140 + (sy[k] + dY * t1 - 140) * vy, s.rgb, s.z);
    }
}

/* ---- smoothing (RELIEF_FLUIDE) --------------------------------------
 * The game works out its world about 20 times a second and has the tube draw each result two or three
 * times, with only the sight, the flashes and the sparks changing.  So the world slides from one RESULT
 * to the next, on the machine's own clock; the redraws only add their keys for what moved in them. */
static bool fluid(void)
{
    static const bool on = getenv("RELIEF_FLUIDE") != NULL;
    return on;
}

/* The part of each result's time spent sliding, the rest being held first: RELIEF_FLUIDE=60 is 60 %.
 * Spread over all of it (1), the game looked slower than the original in the headset. */
static double slide(void)
{
    static const char *v = getenv("RELIEF_FLUIDE");
    static const double part = v && atoi(v) >= 10 && atoi(v) < 100 ? atoi(v) / 100.0 : 1;
    return part;
}

struct world {
    std::vector<picture> key;          /* the first drawing, then the redraws with the same strokes */
    std::vector<int> from;             /* where each stroke was in the world before */
    std::vector<int> next;             /* where each stroke goes in the world after */
};
static std::deque<world> worlds;
static double show_delay = 50, show_clock;
static double even_shift, even_step = 55;   /* see new_picture */

/* true when it starts a new world */
static bool new_picture(const avg *a, bool redraw)
{
    static picture p;
    p.t = (double)a->run_start / 12096.0;               /* the 12.096 MHz tube clock */
    p.still = text_screen();
    read_strokes(a, p.s);
    const double real = p.t;
    if (redraw && !worlds.empty()) {
        p.t += even_shift;
        if (worlds.back().key[0].s.size() == p.s.size()) worlds.back().key.push_back(p);
        return false;
    }
    /* the game moves everything by the same step per result, however long the result took (49 to 98 ms):
     * space them evenly, leaning back towards the real time */
    if (!worlds.empty()) {
        const double before = worlds.back().key[0].t, gap = real - (before - even_shift);
        if (gap < RESULT_MAX && !p.still) {
            even_step += (gap - even_step) * 0.15;
            p.t = before + even_step;
            p.t += (real - p.t) * 0.4;
        }
    }
    even_shift = p.t - real;
    worlds.emplace_back();
    world &w = worlds.back();
    w.key.push_back(p);
    if (worlds.size() > 1) {
        world &o = worlds[worlds.size() - 2];
        const bool cut = p.still || o.key[0].still || p.t - o.key[0].t > RESULT_MAX || p.t <= o.key[0].t;
        if (cut) w.from.assign(p.s.size(), -1);
        else {
            relief_link(o.key.back().s, p.s, w.from);
            relief_ids(o.key.back().s, p.s, w.from);
        }
        o.next.assign(o.key[0].s.size(), -1);
        for (size_t k = 0; k < w.from.size(); k++) if (w.from[k] != -1) o.next[w.from[k] >= 0 ? w.from[k] : -2 - w.from[k]] = w.from[k] >= 0 ? (int)k : -2;
        /* late enough for the next world always to be there: follow the longest recent wait */
        const double wait = real - (o.key[0].t + (1 - slide()) * (p.t - o.key[0].t)) + 5;
        if (wait < RESULT_MAX + 10) show_delay = wait > show_delay ? wait : show_delay + (wait - show_delay) * 0.05;
    }
    if (worlds.size() > 8) worlds.pop_front();
    return true;
}

static float mix(float a, float b, float u) { return a + (b - a) * u; }
static relief_stroke mix(const relief_stroke &a, const relief_stroke &b, float u)
{
    relief_stroke s = a;
    s.x0 = mix(a.x0, b.x0, u); s.y0 = mix(a.y0, b.y0, u); s.x1 = mix(a.x1, b.x1, u); s.y1 = mix(a.y1, b.y1, u);
    s.w0 = mix(a.w0, b.w0, u); s.w1 = mix(a.w1, b.w1, u);
    return s;
}

/* the strokes to show at machine time t */
static void picture_at(double t, std::vector<relief_stroke> &out)
{
    out.clear();
    if (worlds.empty()) return;
    size_t n = worlds.size() - 1;
    while (n > 0 && worlds[n].key[0].t > t) n--;
    const world &a = worlds[n];
    size_t q = a.key.size() - 1;
    while (q > 0 && a.key[q].t > t) q--;               /* the drawing on the tube at t: its colours count */
    const std::vector<relief_stroke> &cur = a.key[q].s, &first = a.key[0].s;
    if (n + 1 >= worlds.size() || a.next.empty() || t < a.key[0].t) { out = cur; return; }
    const world &b = worlds[n + 1];
    const std::vector<relief_stroke> &to = b.key[0].s;
    const double t1 = b.key[0].t, t0 = t1 - slide() * (t1 - a.key[0].t);
    if (t < t0) { out = cur; return; }
    const float u = (float)((t - t0) / (t1 - t0));
    float sight_x = 0, sight_y = 0;                    /* how far the sight has slid */
    for (size_t k = 0; k < cur.size(); k++) {
        const int j = a.next[k];
        relief_stroke s;
        if (cur[k].bolt) continue;
        if (j >= 0) {
            s = mix(first[k], to[j], u);
            for (size_t r = 1; r < a.key.size(); r++) {     /* moved in a redraw too (the sight): go through it */
                const relief_stroke &m = a.key[r].s[k], &p = a.key[r - 1].s[k];
                if (fabsf(m.x0 - p.x0) + fabsf(m.y0 - p.y0) < 0.05f && fabsf(m.x1 - p.x1) + fabsf(m.y1 - p.y1) < 0.05f) continue;
                const bool last = q + 1 >= a.key.size() || a.key[q + 1].t >= t1;
                const double k0 = a.key[q].t > t0 ? a.key[q].t : t0, k1 = last ? t1 : a.key[q + 1].t;
                s = mix(cur[k], last ? to[j] : a.key[q + 1].s[k], (float)((t - k0) / (k1 - k0)));
                break;
            }
        } else {
            float dx, dy;
            if (b.key[0].still || a.key[0].still) { out.push_back(cur[k]); continue; }
            if (u >= 0.5f) continue;
            s = cur[k];
            if (j == -1 && relief_follow(first, a.next, to, k, false, &dx, &dy)) { s.x0 += dx * u; s.y0 += dy * u; }
            if (j == -1 && relief_follow(first, a.next, to, k, true, &dx, &dy)) { s.x1 += dx * u; s.y1 += dy * u; }
        }
        if (cur[k].sight) { sight_x = s.x0 - cur[k].x0; sight_y = s.y0 - cur[k].y0; }
        s.rgb = cur[k].rgb;
        s.z = cur[k].z;
        out.push_back(s);
    }
    for (relief_stroke s : cur) if (s.bolt) {          /* the lasers stay as drawn, but keep to the sight */
        const float f0 = (2 - s.w0) / 1.5f, f1 = (2 - s.w1) / 1.5f;
        s.x0 += sight_x * f0; s.y0 += sight_y * f0; s.x1 += sight_x * f1; s.y1 += sight_y * f1;
        out.push_back(s);
    }
    if (u >= 0.5f && !b.key[0].still && !a.key[0].still)
        for (size_t k = 0; k < to.size(); k++) if (b.from[k] < 0 && !to[k].bolt) {
            float dx, dy;
            relief_stroke s = to[k];
            if (b.from[k] == -1 && relief_follow(to, b.from, first, k, false, &dx, &dy)) { s.x0 += dx * (1 - u); s.y0 += dy * (1 - u); }
            if (b.from[k] == -1 && relief_follow(to, b.from, first, k, true, &dx, &dy)) { s.x1 += dx * (1 - u); s.y1 += dy * (1 - u); }
            out.push_back(s);
        }
}

static float aim = 0.5f;               /* nearness of the sight */

/* one screen refresh; 0 when smoothing is off and the pictures are shown as they come */
int sw_app_frame(double now_ms)
{
    if (!fluid()) return 0;
    static double last, period = 11;
    static std::vector<relief_stroke> out;
    /* the refresh is regular, the time this loop reads is not: advance by the average refresh */
    const double dt = now_ms - last;
    last = now_ms;
    if (dt > 2 && dt < 40) period += (dt - period) * 0.02;
    static double delay = 50;
    delay += show_delay - delay > 1.5 ? 1.5 : show_delay - delay < -0.4 ? -0.4 : show_delay - delay;
    const double want = machine_ms() - delay;
    show_clock += period;
    const double off = want - show_clock;
    if (off > 25 || off < -25) { delay = show_delay; show_clock = machine_ms() - delay; }
    else show_clock += off * 0.05;
    if (vr) plat_vr_yoke(SW.adc_in[1], SW.adc_in[0]);
    picture_at(show_clock, out);
    relief_aim(out, &aim, period, in_trench(), vr ? PLAT_VR_NEAREST : 2, aim_under);
    plat_video_begin();
    for (const auto &s : out) draw_stroke(s);
    plat_video_present();
    return 1;
}

static void vg_hook(int go)
{
    const avg *a = &SW.vg;
    if (fluid()) {
        /* the list is complete when the tube starts on it: run a copy to its end now rather than wait */
        static avg ahead;
        static int shown_list = -1;
        if (!go) return;
        ahead = *a;
        const int list = a->mem[0];                    /* the jump at 0 picks one of two lists: a new one each result */
        avg_go(&ahead, ahead.t);
        for (int i = 0; i < 200 && !ahead.halt; i++) avg_run(&ahead, ahead.t + 6048);
        if (ahead.nvect) {
            const bool fresh = new_picture(&ahead, list == shown_list);
            shown_list = list;
            st.pictures++;
            st.points = (int)worlds.back().key[0].s.size();
            if (const char *dn = getenv("RELIEF_DUMP")) {      /* for tests/relief_pair_test.cpp */
                static FILE *df = fopen(dn, "w");
                if (df && fresh) {
                    fprintf(df, "P %.3f %d\n", worlds.back().key[0].t, main_mem()[PHASE]);
                    for (const auto &s : worlds.back().key[0].s) if (!s.bolt)
                        fprintf(df, "%.2f %.2f %.2f %.2f %u %d %d\n", s.x0, s.y0, s.x1, s.y1, s.rgb & 0xFFFFFF, s.z, s.join);
                }
            }
        }
        return;
    }
    if (a->nvect == 0 || a->run_start == shown_run) return;
    shown_run = a->run_start;
    static std::vector<relief_stroke> now;
    read_strokes(a, now);
    if (vr) plat_vr_yoke(SW.adc_in[1], SW.adc_in[0]);
    static double before;
    relief_aim(now, &aim, machine_ms() - before, in_trench(), vr ? PLAT_VR_NEAREST : 2, aim_under);
    before = machine_ms();
    plat_video_begin();
    for (const auto &s : now) draw_stroke(s);
    plat_video_present();
    st.pictures++;
    st.points = (int)now.size();
}

/* a hand points at the picture: the yoke position that puts the sight there (measured: 0.996 count per unit,
 * the sight's zero at 125, 166) */
static void point_sight(float x, float y)
{
    const uint8_t *m = main_mem();
    SW.adc_in[0] = (uint8_t)yoke_count(m[POT_PITCH], m[POT_PITCH + 2], (166 - y) * 1.004f);
    SW.adc_in[1] = (uint8_t)yoke_count(m[POT_YAW], m[POT_YAW + 2], (x - 125) * 1.004f);
}
