/* app.cpp - the Star Wars C port as a machine for a host
 * (platform/sw_platform.h): the two translated programs (port.cpp) on the chip
 * models (hw.cpp).  There is no 6809 in it.  (The emulator twin, the ROMs on
 * 6809 cores behind the same window, is a separate program with its own copy of
 * every file: ../emu_src.)
 *
 * Everything a player sees and hears is made here from the chips: the picture
 * from the vector generator's display list (avg.c, timed by its state PROM),
 * the sound from four POKEYs and the speech chip on the sound board's cycle
 * clock.
 *
 * Pacing: machine time is CPU cycles at 1.512 MHz, and sw_app_run() runs the
 * machine up to the wall clock.  Nothing else sets the speed: the 246 Hz
 * interrupt, the vector generator's HALT and the game's frame rate all come
 * from the cycle clock.
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <deque>
#include <vector>
#include "relief_pair.h"
#include "board.h"
#include "port.h"
#include "platform/sw_platform.h"
#include "platform/windows/vr_hands.h"
extern "C" {
#include "c012294.h"
}
#include "platform/windows/miniz.h"

#define CPU_HZ      1512000.0
#define PHASE       0x4841u
#define POT_PITCH   0x4866u      /* RHEOP, RHEOY: the lowest count seen; two bytes on, the spread */
#define POT_YAW     0x486Fu

static sw_app_opts opt;
static char err[300];
static std::vector<uint8_t> rom_main, rom_bank1, rom_snd, rom_mb, rom_avg;
static sw_roms roms;
static sw_app_stats st;
static double t0_ms;
static uint64_t cyc0;
static int started;

const char *sw_app_error(void) { return err; }

static uint8_t *main_mem(void) { return port_main_mem(); }

/* ------------------------------------------------------------------ */
/* ROM images                                                           */
/* ------------------------------------------------------------------ */
static int load(const char *name, std::vector<uint8_t> &v, size_t want)
{
    std::string path = std::string(opt.rom_dir) + "\\" + name;
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) {
        snprintf(err, sizeof err, "No ROMs found in %s\n\nPut your own MAME 'starwars' ROM set (starwars.zip) "
                 "in that folder.", opt.rom_dir);
        return 1;
    }
    v.resize(want);
    size_t n = fread(v.data(), 1, want, f);
    fclose(f);
    if (n != want) { snprintf(err, sizeof err, "%s is %u bytes, expected %u", path.c_str(), (unsigned)n, (unsigned)want); return 1; }
    return 0;
}

/* The MAME starwars set (rom_dir\starwars.zip) assembled into the same images
 * disasm\image.py builds; chips found by CRC, as MAME does.  1 = no zip. */
static int chip(mz_zip_archive *z, mz_uint32 crc, size_t size, uint8_t *dst)
{
    for (mz_uint i = 0; i < mz_zip_reader_get_num_files(z); i++) {
        mz_zip_archive_file_stat fs;
        if (mz_zip_reader_file_stat(z, i, &fs) && fs.m_crc32 == crc && fs.m_uncomp_size == size)
            return mz_zip_reader_extract_to_mem(z, i, dst, size, 0) ? 0 : 1;
    }
    return 1;
}

static int load_zip(void)
{
    std::string path = std::string(opt.rom_dir) + "\\starwars.zip";
    mz_zip_archive z;
    std::vector<uint8_t> f1(0x4000);
    int rev = 2, bad;
    memset(&z, 0, sizeof z);
    if (!mz_zip_reader_init_file(&z, path.c_str(), 0)) return 1;
    rom_main.assign(0x10000, 0xFF); rom_snd.assign(0x10000, 0xFF);
    rom_bank1.resize(0x2000); rom_mb.resize(0x1000); rom_avg.resize(0x100);
    if (chip(&z, 0x04F1876E, 0x4000, f1.data())) {                 /* 136021-214 (rev 2) */
        rev = 1;
        if (chip(&z, 0xE75FF867, 0x4000, f1.data())) rev = 0;       /* 136021-114 (rev 1) */
    }
    bad = !rev ||
          chip(&z, 0xF725E344, 0x2000, &rom_main[0x8000]) || chip(&z, 0xF6DA0A00, 0x2000, &rom_main[0xA000]) ||
          chip(&z, 0x7E406703, 0x2000, &rom_main[0xC000]) || chip(&z, 0xC7E51237, 0x2000, &rom_main[0xE000]) ||
          chip(&z, 0x538E7D2F, 0x1000, &rom_main[0x3000]) ||
          chip(&z, 0xDBF3AEA2, 0x2000, &rom_snd[0x4000]) || chip(&z, 0xE38070A8, 0x2000, &rom_snd[0x6000]) ||
          chip(&z, 0x810E040E, 0x0400, &rom_mb[0x000]) || chip(&z, 0xAE69881C, 0x0400, &rom_mb[0x400]) ||
          chip(&z, 0xECF22628, 0x0400, &rom_mb[0x800]) || chip(&z, 0x83FEBFDE, 0x0400, &rom_mb[0xC00]) ||
          chip(&z, 0x82FC3EB2, 0x0100, rom_avg.data());
    mz_zip_reader_end(&z);
    if (bad) {
        snprintf(err, sizeof err, "%s is not a complete MAME 'starwars' ROM set", path.c_str());
        return -1;
    }
    memcpy(&rom_main[0x6000], f1.data(), 0x2000);
    memcpy(rom_bank1.data(), f1.data() + 0x2000, 0x2000);
    memcpy(&rom_snd[0xC000], &rom_snd[0x4000], 0x4000);
    if (rev != opt.rev) {                                           /* the two bytes rev 1 and 2 differ by */
        rom_main[0x6164] = opt.rev == 2 ? 0xB0 : 0xB1;
        rom_main[0x7A7C] = opt.rev == 2 ? 0x9D : 0x9C;
    }
    return 0;
}

/* 16:9: the four cockpit guns are VOFF moves in the vector ROM; +-480 -> +-650
 * puts them at the edges of the wider picture (same values set_guns.py writes);
 * the HUD titles are moves in the same ROM and follow.
 * Follows plat_wide, which the options menu can change while the game runs. */
extern "C" int plat_wide;
static int guns_wide = -1;

static void widescreen_guns(void)
{
    static const struct { uint16_t at, wide, tube; } gun[] = {
        { 0x341C, 0x028A, 0x01E0 }, { 0x34B6, 0x028A, 0x01E0 },
        { 0x35CE, 0x1D76, 0x1E20 }, { 0x3668, 0x1D76, 0x1E20 },
        /* the "SCORE" and "WAVE" titles (VJTITL, $33E4) move out with the
           digits (VGHUDL/R in sw_defs.h, 480 -> 650): -408 -> -578, 384 -> 554 */
        { 0x33E8, 0x1DBE, 0x1E68 }, { 0x33F8, 0x022A, 0x0180 },
        { 0xEB54, 0x01E4, 0x013A } };       /* "TOWERS" (message $41's X in TMESXY): 314 -> 484 */
    guns_wide = plat_wide;
    for (const auto &g : gun) {
        uint16_t x = plat_wide ? g.wide : g.tube;
        rom_main[g.at] = (uint8_t)(x >> 8); rom_main[g.at + 1] = (uint8_t)x;
    }
}

/* ------------------------------------------------------------------ */
/* sound: four POKEYs and the speech chip, on the sound board's clock   */
/* ------------------------------------------------------------------ */
static const bool vr = getenv("RELIEF_VR") != NULL;
static ad_pokey pokey[4];
static uint64_t pokey_cyc;                  /* the sound-board cycle the POKEYs have been clocked to */
static int audio_live;
#define TMS_RING 16384
static short tms_ring[TMS_RING];
static uint64_t tms_w;                      /* speech samples received (8 kHz) */
static uint64_t out_n;                      /* output samples pushed */
static short tms_last;

static void pokeys_to(uint64_t cyc)
{
    if (cyc <= pokey_cyc) return;
    uint64_t n = cyc - pokey_cyc;
    if (n > 1512000) n = 1512000;
    for (int i = 0; i < 4; i++) ad_pokey_advance(&pokey[i], (uint32_t)n);
    pokey_cyc = cyc;
}

static void pokey_hook(int chip, int reg, uint8_t v)
{
    pokeys_to(SW.snd_cyc);
    ad_pokey_write(&pokey[chip & 3], (uint8_t)reg, v);
}

static void tms_hook(short s) { tms_ring[tms_w++ & (TMS_RING - 1)] = s; }

static void sound_follow(uint32_t frames);       /* sound_place.h */
static const bool sound_apart = vr && !getenv("RELIEF_CABINE");     /* the cabinet plays the sum */

static void audio_pump(void)
{
    static int16_t buf[4][2048], part[8][2048], mix[2048], speech[2048];
    pokeys_to(SW.snd_cyc);
    for (;;) {
        uint32_t n = 2048;
        for (int i = 0; i < 4; i++) {
            uint32_t a = ad_pokey_audio_available(&pokey[i]);
            if (a < n) n = a;
        }
        if (n == 0) break;
        if (sound_apart) for (int i = 0; i < 8; i++) ad_pokey_audio_peek_channel(&pokey[i / 4], i & 3, part[i], (int)n);
        for (int i = 0; i < 4; i++) ad_pokey_audio_read(&pokey[i], buf[i], (int)n);
        for (uint32_t k = 0; k < n; k++) {
            /* the speech sample for this output sample: 8400 Hz held, a few samples behind */
            uint64_t idx = (out_n + k) * 8400u / SW_AUDIO_RATE;
            if (idx < tms_w && tms_w - idx < TMS_RING) tms_last = tms_ring[idx & (TMS_RING - 1)];
            speech[k] = tms_last;
            int v = ((int)buf[0][k] + buf[1][k] + buf[2][k] + buf[3][k]) * opt.pokey_volume / 400
                  + (int)tms_last * opt.speech_volume / 200;
            mix[k] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
        if (vr) {                                /* the same levels, but each channel has its own place */
            static float voice[PLAT_VR_SOURCES][2048];
            static const float *const src[PLAT_VR_SOURCES] = { voice[0], voice[1], voice[2], voice[3], voice[4], voice[5], voice[6], voice[7], voice[8], voice[9], voice[10] };
            for (int i = 0; i < 10; i++) {
                const int16_t *pcm = i >= 8 ? buf[i - 6] : sound_apart ? part[i] : i & 3 ? NULL : buf[i / 4];
                if (pcm) for (uint32_t k = 0; k < n; k++) voice[i][k] = (float)pcm[k] * opt.pokey_volume / 400 / 32768;
            }
            for (uint32_t k = 0; k < n; k++) voice[10][k] = (float)speech[k] * opt.speech_volume / 200 / 32768;
            sound_follow(n);
            plat_vr_audio(src, (int)n);
            out_n += n;
            continue;
        }
        out_n += n;
        plat_audio_push(mix, (int)n);            /* the backend drops it when it has no stream */
    }
}

/* ------------------------------------------------------------------ */
/* picture: the display list the vector generator has just drawn        */
/* ------------------------------------------------------------------ */
static bool text_screen(void) { return main_mem()[PHASE] <= 0x10; }
static bool in_trench(void) { return main_mem()[PHASE] >= 0x2E; }
#define RESULT_MAX 150
/* entering your initials: on the letters, not behind them (the choice of a wave has its own distances) */
static float aim_under(const std::vector<relief_stroke> &, float, float) { return text_screen() && main_mem()[PHASE] != 0x0E ? 2.0f : 0.5f; }
static double machine_ms(void) { return (double)port_cycles() / (CPU_HZ / 1000.0); }
#include "relief_show.h"

/* ------------------------------------------------------------------ */
/* the headset's sound: which thing makes each effect                   */
/* ------------------------------------------------------------------ */
#include "sound_place.h"

static bool torpedo_live(unsigned rec, float u[3]) { vector_at(rec + 1, u); return main_mem()[rec] != 0; }

/* the main program sends a command: what it is about is still in its pointers */
static void sound_from(unsigned cmd)
{
    /* the channels each effect takes, $26 to $3B: POKEY 0's four, then POKEY 1's (the sound program's masks, L72D1-L73AE) */
    static const uint8_t takes[] = { 0xA4, 0xFF, 0x10, 0x01, 0x0C, 0x0C, 0x08, 0x47, 0x0C, 0x10, 0x10, 0x10, 0x10, 0xA0, 0x80, 0x10, 0x60, 0x60, 0x0C, 0x04, 0x03, 0x01 };
    const uint8_t phase = main_mem()[PHASE];
    float u[3], v[3];
    if (cmd >= 3 && cmd <= 0x1A) {                                   /* speech; $04: a TIE roars past, by the speech chip */
        const unsigned s = passing_ship(0x4900, 0x4B38);
        if (cmd == 4 && s) sound_at(LIVE_SPEECH, ship_live, s, NULL); else sound_usual(LIVE_SPEECH);
    }
    if (cmd < 0x26 || cmd >= 0x26 + sizeof takes) return;
    const unsigned t = takes[cmd - 0x26];
    switch (cmd) {
    case 0x36: case 0x39: sound_at(t, gun_live, addr_at(0x48A8), NULL); break;          /* a TIE, a tower, a turret fires: follow the shot (GN_PTR) */
    case 0x34: case 0x37: sound_at(t, gun_live, addr_at(0x48CA), NULL); break;          /* you hit that shot (CL_GP) */
    case 0x33: vector_at(0x5018, v); sound_seen(t, v); break;                           /* it hits your shield: where it crossed the picture */
    case 0x35:                                                                          /* an explosion */
        if (in_trench()) {                                                              /* on a wall: depth LZ_PNX, direction of the sight then */
            v[0] = fmaxf(16, (float)(int16_t)(addr_at(0x48C0) - addr_at(0x5098)) / 2);
            v[1] = v[0] * word_at(0x48B3) / 512; v[2] = v[0] * word_at(0x48B5) / 512;
            sound_seen(t, v);
        } else {                                                                        /* a ship (CL_AP: it is back elsewhere at once, do not follow); a tower, a bunker (M_XT) */
            if (phase < 0x28) ship_live(addr_at(0x48C2), u); else vector_at(0x5018, u);
            sound_at(t, NULL, 0, u);
        }
        break;
    case 0x26: case 0x2C:                                                               /* you crash into it; a tower goes past */
        vector_at(0x5000, v);
        if (in_trench()) v[1] = 0;                                                      /* a force field is as wide as the trench */
        v[2] = 0;
        sound_seen(t, v);
        break;
    case 0x2A: case 0x2E: sound_at(t, ship_live, passing_ship(0x4900, 0x4B38), NULL); break;    /* a TIE passes you (Q_PBB) */
    case 0x2B: break;                                                                   /* it stops: the same place */
    case 0x2D: sound_at(t, torpedo_live, 0x4845, NULL); break;                          /* the torpedo (PT_LIV) */
    case 0x3A: sound_cockpit(t, main_mem()[0x4B1B] & 1 ? -1.4f : 1.4f, -0.3f, 2.4f); break;     /* your guns take turns (LZ_ALT) */
    default: sound_usual(t); break;
    }
}
static void sound_io(int cpu, int write, unsigned a, unsigned d) { if (!cpu && write && a == 0x4400) sound_from(d); }

/* the picture's lit strokes, with the nearness of both ends */
static void read_strokes(const avg *a, std::vector<relief_stroke> &out)
{
    out.clear();
    float px = 125.0f, py = 140.0f;
    bool lit = false;
    static std::vector<unsigned> dist;
    stroke_depths(a, dist);
    for (uint32_t i = 0; i < a->nvect; i++) {
        const avg_point *p = &a->vect[i];
        float x = (float)p->x / 65536.0f, y = (float)p->y / 65536.0f;
        const unsigned d = dist[i];
        if (p->z) {
            uint32_t rgb = 0xFF000000u | ((p->color & 4) ? 0xFFu : 0) | ((p->color & 2) ? 0xFF00u : 0)
                         | ((p->color & 1) ? 0xFF0000u : 0);
            /* relief essai: one picture per eye, side by side. Far strokes part outwards, near ones cross,
             * strokes the game gives no distance (HUD, lasers) stay on the screen plane. */
            const unsigned d0 = (i && a->vect[i - 1].depth) ? a->vect[i - 1].depth : d;
            float w0 = d0 && d ? nearness(d0) : 1, w1 = d0 && d ? nearness(d) : 1;
            const bool menu = main_mem()[PHASE] <= 0x10 && p->depth != 0x7FFF;   /* all but the stars */
            const bool front = menu || (!p->depth && py < 47.5f && y < 47.5f);
            if (front) w0 = w1 = 2;   /* menu screens, and score/shield/wave: foreground */
            if (menu && (main_mem()[PHASE] == 5 || main_mem()[PHASE] == 6) && py > 37 && y > 37) {
                /* the banner: the logo and the story lie on one slope that vanishes at VGLIMT, y = 38: from the front to the stars */
                w0 = 0.1f + 1.9f * fmaxf(py - 38, 0) / 242;
                w1 = 0.1f + 1.9f * fmaxf(y - 38, 0) / 242;
            }
            if (main_mem()[PHASE] == 0x0E && !p->depth) {   /* wave select: the three Death Stars and their labels stand out, the rest sits on the screen */
                const bool choice = y > 80 && y < 258 && !(y < 165 && fabsf(x - 125) < 25);   /* middle top is the countdown */
                w0 = w1 = choice ? 1.7f : 1.0f;
            }
            if (vr && main_mem()[PHASE] >= 0x2E && d0 && d && d < RELIEF_BOLT && !front) { w0 *= VR_TRENCH; w1 *= VR_TRENCH; }
            if (d || !off_tube(px, py, x, y))
                out.push_back({ px, py, x, y, w0, w1, rgb, p->z, lit, d > RELIEF_BOLT && d < RELIEF_BOLT + 8, d == RELIEF_SIGHT, p->depth && p->at < 0x3000 ? relief_name[p->at >> 1] : 0 });
        }
        lit = p->z != 0;
        px = x; py = y;
    }
}


/* ------------------------------------------------------------------ */
/* script: a tests/scenarios file (tests/refrun.cpp's format)           */
/* ------------------------------------------------------------------ */
enum { SC_BYTE, SC_BIT_LOW, SC_RESET, SC_END, SC_POKE };
struct script_line { unsigned pass; int kind; uint8_t *port; uint8_t mask, val; unsigned addr; };
static std::vector<script_line> script;
static size_t script_pos;

static int load_script(const char *path)
{
    static const struct { const char *name; int kind; uint8_t *port; uint8_t mask; } ports[] = {
        { "in0", SC_BYTE, &SW.in0, 0 },       { "in1", SC_BYTE, &SW.in1, 0 },
        { "dsw0", SC_BYTE, &SW.dsw0, 0 },     { "dsw1", SC_BYTE, &SW.dsw1, 0 },
        { "pitch", SC_BYTE, &SW.adc_in[0], 0 }, { "yaw", SC_BYTE, &SW.adc_in[1], 0 },
        { "coinr", SC_BIT_LOW, &SW.in0, 0x01 }, { "coinl", SC_BIT_LOW, &SW.in0, 0x02 },
        { "coinaux", SC_BIT_LOW, &SW.in0, 0x04 }, { "slam", SC_BIT_LOW, &SW.in0, 0x08 },
        { "test", SC_BIT_LOW, &SW.in0, 0x10 },
        { "firer", SC_BIT_LOW, &SW.in0, 0x40 }, { "firel", SC_BIT_LOW, &SW.in0, 0x80 },
        { "diag", SC_BIT_LOW, &SW.in1, 0x04 },
        { "thumbr", SC_BIT_LOW, &SW.in1, 0x10 }, { "thumbl", SC_BIT_LOW, &SW.in1, 0x20 },
        { "sndtest", SC_BIT_LOW, &SW.snd_test, 0x10 },
        { "reset", SC_RESET, nullptr, 0 },    { "end", SC_END, nullptr, 0 },
    };
    char line[256], port[32];
    FILE *f = fopen(path, "r");
    if (!f) { snprintf(err, sizeof err, "cannot open script %s", path); return 1; }
    while (fgets(line, sizeof line, f)) {
        unsigned pass;
        int a = 0, b = 0;
        char *h = strchr(line, '#');
        if (h) *h = 0;
        int nf = sscanf(line, "%u %31s %i %i", &pass, port, &a, &b);
        if (nf < 2) continue;
        if (!strcmp(port, "poke") && nf == 4) {
            script.push_back({ pass, SC_POKE, nullptr, 0, (uint8_t)b, (unsigned)a });
            continue;
        }
        int found = 0;
        for (const auto &p : ports)
            if (!strcmp(port, p.name)) {
                script.push_back({ pass, p.kind, p.port, p.mask, (uint8_t)a, 0 });
                found = 1;
            }
        if (!found) { snprintf(err, sizeof err, "bad script line: %s", line); fclose(f); return 1; }
    }
    fclose(f);
    return 0;
}

static int reset_request;

static void apply_script(unsigned pass)
{
    while (script_pos < script.size() && script[script_pos].pass <= pass) {
        const script_line &s = script[script_pos++];
        switch (s.kind) {
        case SC_BYTE:    *s.port = s.val; break;
        case SC_BIT_LOW: *s.port = (uint8_t)(s.val ? (*s.port & ~s.mask) : (*s.port | s.mask)); break;
        case SC_POKE:    if (s.addr >= 0x4800 && s.addr < 0x6000) main_mem()[s.addr] = s.val; 
                         else if (s.addr == 0x4400) { riot_porta_in_set(&SW.riot, 0x80, 0x80); SW.sound_data = s.val; }   /* a command to the sound board */
                         break;
        case SC_RESET:   reset_request = 1; break;
        default:         st.script_ended = 1; break;
        }
    }
}

static void on_pass(void)
{
    st.passes++;
    if (!script.empty()) apply_script((unsigned)st.passes);
}

/* ------------------------------------------------------------------ */
/* the machine                                                          */
/* ------------------------------------------------------------------ */
int sw_app_init(const sw_app_opts *o)
{
    opt = *o;
    int z = load_zip();
    if (z < 0) return 1;
    if (z > 0 &&
        (load(opt.rev == 1 ? "starwars_main_rev1.bin" : "starwars_main_rev2.bin", rom_main, 0x10000) ||
         load("starwars_bank1.bin", rom_bank1, 0x2000) || load("starwars_sound.bin", rom_snd, 0x10000) ||
         load("starwars_mathbox.bin", rom_mb, 0x1000) || load("starwars_avgprom.bin", rom_avg, 0x100)))
        return 1;
    widescreen_guns();
    roms.main_rom = rom_main.data();
    roms.bank1 = rom_bank1.data();
    roms.sound_rom = rom_snd.data();
    roms.mathbox_proms = rom_mb.data();
    roms.avg_prom = rom_avg.data();

    sw_hw_init(&roms);
    SW.dsw0 = plat_dsw0();
    SW.dsw1 = plat_dsw1();
    SW.vg_hook = vg_hook;
    SW.pokey_hook = pokey_hook;
    SW.tms_hook = tms_hook;
    if (sound_apart) SW.io_hook = sound_io;
    plat_nvram_read(SW.nv.eeprom, 0x100);        /* no file: a blank chip, and the program initialises it */

    for (int i = 0; i < 4; i++) {
        ad_pokey_init(&pokey[i], 1512000, SW_AUDIO_RATE);
        ad_pokey_set_measured_audio(&pokey[i], 20.0, 1.0);
        ad_pokey_audio_split(&pokey[i], i < 2 && sound_apart);
    }
    audio_live = plat_audio_open(SW_AUDIO_RATE) == 0;

    if (opt.script && load_script(opt.script)) return 1;
    apply_script(0);
    port_power_on(&roms, on_pass);
    started = 0;
    return 0;
}

/* The switches and the yoke, as the ports read them (board.cpp's header):
 * every switch is active low. */
static void live_inputs(void)
{
    plat_inputs in;
    plat_input_poll(&in);
    SW.in0 = (uint8_t)(0xdf & ~((in.coin_r ? 0x01 : 0) | (in.coin_l ? 0x02 : 0) | (in.coin_aux ? 0x04 : 0) |
                                (in.slam ? 0x08 : 0) | (in.test ? 0x10 : 0) | (in.fire_r ? 0x40 : 0) |
                                (in.fire_l ? 0x80 : 0)));
    SW.in1 = (uint8_t)(0x34 & ~((in.diag ? 0x04 : 0) | (in.thumb_r ? 0x10 : 0) | (in.thumb_l ? 0x20 : 0)));
    SW.snd_test = in.snd_test ? 0x00 : 0x10;
    SW.adc_in[0] = in.pitch;
    SW.adc_in[1] = in.yaw;
    if (in.point) point_sight(in.point_x, in.point_y);
}

void sw_app_run(double now_ms)
{
    uint64_t now_cyc = port_cycles();
    uint64_t target;

    if (script.empty()) live_inputs();

    if (opt.turbo) {
        target = now_cyc + 6144;                 /* one interrupt period per call */
    } else {
        if (!started) { started = 1; t0_ms = now_ms; cyc0 = now_cyc; }
        double want = (double)cyc0 + (now_ms - t0_ms) * (CPU_HZ / 1000.0);
        if (want - (double)now_cyc > CPU_HZ * 0.1) {     /* more than 100 ms behind: do not chase it */
            t0_ms = now_ms;
            cyc0 = now_cyc;
            want = (double)now_cyc + CPU_HZ * 0.004;
        }
        if (want <= (double)now_cyc) return;
        target = (uint64_t)want;
    }
    if (reset_request) { reset_request = 0; port_reset(); }
    if (guns_wide != plat_wide) widescreen_guns();
    port_run_until(target);
    audio_pump();
}

void sw_app_get_stats(sw_app_stats *s)
{
    st.cycles = port_cycles();
    st.irqs = SW.n_irq;
    st.irqs_lost = SW.n_irq_lost;
    st.resets = SW.n_reset[SW_RST_WATCHDOG] + SW.n_reset[SW_RST_SCRIPT];
    st.watchdog_bites = SW.n_wd_bites;
    st.snd_resets = SW.n_snd_resets;
    st.swi = port_swi();
    st.phase = main_mem()[PHASE];
    *s = st;
}

void sw_app_exit(void)
{
    /* The host stores the NOVRAM's RAM side when it closes, so that scores,
     * statistics and options survive.  (The program itself strobes NSTORE only
     * from the option page's NOVRAM test; what stores the chip on a real board
     * at power-down was not examined here.) */
    x2212_store(&SW.nv);
    plat_nvram_write(SW.nv.eeprom, 0x100);
    if (audio_live) plat_audio_close();
}

const char *sw_app_name(void) { return "C port"; }
