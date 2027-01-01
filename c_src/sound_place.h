/* sound_place.h - where the headset hears each effect: the thing that makes it, followed while it moves.
 * Shared by Star Wars (app.cpp) and The Empire Strikes Back (esb_src/emu_main.cpp, inside its namespace), like
 * relief_show.h.  Each one defines first: main_mem(), in_trench(); then a sound_from() that is called at each
 * command the main program sends ($4400), and gives the emitter with sound_at().
 * Both machines keep the player at $5080-$509D: three axes (1.0 = $4000), then his place in the universe.  They draw
 * through a copy of the axes at $5028 that banks in the turns (up to 80 degrees above Hoth), but it also serves for
 * other sums: it is the copy as long as it looks the same way. */
#define VOICE_SPEECH 10                 /* after the two effect chips' eight channels and the two music chips */
#define LIVE_SPEECH (1u << VOICE_SPEECH)

typedef bool (*emitter_live)(unsigned rec, float u[3]);          /* fills the place in the universe; false: it is over, the sound stays where it was */
struct emitter {
    bool on, cockpit;                   /* cockpit: p is metres from the head and turns with the ship */
    emitter_live live;
    unsigned rec;
    float p[3];                         /* universe */
    float now[3];                       /* metres, smoothed */
    bool fresh;
};
static emitter emitters[PLAT_VR_SOURCES];

static float word_at(unsigned a) { return (float)(int16_t)(main_mem()[a] << 8 | main_mem()[a + 1]); }
static unsigned addr_at(unsigned a) { return (unsigned)(main_mem()[a] << 8 | main_mem()[a + 1]); }
static void vector_at(unsigned a, float v[3]) { for (unsigned i = 0; i < 3; i++) v[i] = word_at(a + 2 * i); }

static void player_axes(float a[3][3])                              /* ahead, side, up; each in the universe's x, y, z */
{
    float same = 0;
    for (unsigned i = 0; i < 3; i++) same += word_at(0x5028 + 8 * i) / 16384 * word_at(0x5080 + 8 * i) / 16384;
    const unsigned from = same > 0.99f ? 0x5028 : 0x5080;
    for (unsigned i = 0; i < 3; i++) for (unsigned j = 0; j < 3; j++) a[i][j] = word_at(from + 8 * j + 2 * i) / 16384;
}

/* the universe to the player's view, in the program's own units: ahead, side, up (3072 ahead = 2.5 m) */
static void to_view(const float u[3], float v[3])
{
    float d[3], a[3][3];
    player_axes(a);
    for (unsigned i = 0; i < 3; i++) d[i] = (float)(int16_t)(int)(u[i] - word_at(0x5098 + 2 * i));      /* the universe wraps */
    for (int i = 0; i < 3; i++) v[i] = (d[0] * a[i][0] + d[1] * a[i][1] + d[2] * a[i][2]) / 2;
}
static void from_view(const float v[3], float u[3])
{
    float a[3][3];
    player_axes(a);
    for (unsigned i = 0; i < 3; i++) u[i] = word_at(0x5098 + 2 * i) + 2 * (v[0] * a[0][i] + v[1] * a[1][i] + v[2] * a[2][i]);
}

/* the picture: x = 125 + VIEW_X * side / ahead, y = VIEW_LOW + VIEW_Y * up / ahead */
#define VIEW_X 125.0f
#define VIEW_Y -125.0f
#define VIEW_LOW 166.0f

/* metres, as place() in vr.c draws them: right, up, ahead
 * shortcut: the default RELIEF_VR_METRES and RELIEF_VR_LARGEUR; ask vr.c if players change them */
static void view_metres(const float v[3], float at[3])
{
    const float m = 2.5f / 3072 / (in_trench() ? VR_TRENCH : 1);
    float r;
    at[0] = VIEW_X * v[1] / 125 * 0.6f * m;
    at[1] = -(VIEW_Y * v[2] + (VIEW_LOW - 140) * fabsf(v[0])) / 140 * 0.45f * m;
    at[2] = v[0] * m;
    r = sqrtf(at[0] * at[0] + at[1] * at[1] + at[2] * at[2]);
    if (r < 0.5f) for (int i = 0; i < 3; i++) at[i] *= 0.5f / fmaxf(r, 0.01f);      /* nothing is drawn nearer */
}

/* those channels now come from there: what live follows, or u, a fixed place in the universe; neither: the usual place */
static void sound_at(unsigned voices, emitter_live live, unsigned rec, const float *u)
{
    emitter e = {};
    e.on = e.fresh = true;
    e.live = live; e.rec = rec;
    if (u) memcpy(e.p, u, sizeof e.p);
    if (live && !live(rec, e.p) && !u) e.on = false;
    for (int i = 0; i < PLAT_VR_SOURCES; i++) if (voices >> i & 1) emitters[i] = e;
}
static void sound_seen(unsigned voices, const float v[3]) { float u[3]; from_view(v, u); sound_at(voices, NULL, 0, u); }
static void sound_cockpit(unsigned voices, float right, float up, float ahead)
{
    emitter e = {};
    e.on = e.cockpit = e.fresh = true;
    e.p[0] = right; e.p[1] = up; e.p[2] = ahead;
    for (int i = 0; i < PLAT_VR_SOURCES; i++) if (voices >> i & 1) emitters[i] = e;
}
static void sound_usual(unsigned voices) { for (int i = 0; i < PLAT_VR_SOURCES; i++) if (voices >> i & 1) emitters[i].on = false; }

/* before each block of sound: where everything is now */
static void sound_follow(uint32_t frames)
{
    const float k = 1 - expf(-(float)frames / (0.04f * SW_AUDIO_RATE));         /* the programs move things 10 to 20 times a second */
    for (int i = 0; i < PLAT_VR_SOURCES; i++) {
        emitter *e = &emitters[i];
        float v[3], at[3];
        if (!e->on) { plat_vr_place(i, NULL); continue; }
        if (e->live && !e->live(e->rec, e->p)) e->live = NULL;
        if (e->cockpit) memcpy(at, e->p, sizeof at);
        else { to_view(e->p, v); view_metres(v, at); }
        for (int j = 0; j < 3; j++) e->now[j] += (at[j] - e->now[j]) * (e->fresh ? 1 : k);
        e->fresh = false;
        plat_vr_place(i, e->now);
    }
}

/* a ship or any object with a matrix: its number is at +2 of its record */
static bool ship_live(unsigned rec, float u[3]) { if (!rec) return false; vector_at(0x5000 + 8 * main_mem()[rec + 2] + 24, u); return true; }
/* the ship, of the three from first on, whose number is in that cell; 0: none */
static unsigned passing_ship(unsigned first, unsigned cell)
{
    for (unsigned s = first; s < first + 3 * 0x19; s += 0x19) if (main_mem()[s + 2] == main_mem()[cell]) return s;
    return 0;
}

/* a shot: +0 its place, +3 its state */
static bool gun_live(unsigned rec, float u[3])
{
    const uint8_t state = main_mem()[rec + 3];
    if (!state || state & 0x10) return false;                        /* gone, or glowing on your shield: then its place is on the picture */
    vector_at(addr_at(rec), u);
    if (!(state & 4)) for (unsigned i = 0; i < 3; i++) u[i] += word_at(0x5098 + 2 * i);         /* most are kept as seen from you */
    return true;
}
