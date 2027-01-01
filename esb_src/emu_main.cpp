/* emu_main.cpp - the Star Wars emulator twin as a machine for a host
 * (platform/sw_platform.h): the real ROMs on two 6809 cores (cpu/, AAE's core)
 * on the chip models (hw.cpp, board.cpp).  It is the machine the C port in
 * ../c_src was verified against, behind the same window, sound and controls,
 * so the two can be run side by side.
 *
 * This directory is self-contained: every file here is its own copy (the chip
 * models, the board, the Windows backend), and nothing is taken from ../c_src
 * at build time.  There is no translated C in it.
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
#include <cmath>
#include <cstring>
#include <deque>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>
#include "board.h"
#include "platform/sw_platform.h"
extern "C" {
#include "c012294.h"
}
#include "platform/windows/miniz.h"
#include "platform/windows/log.h"
#include "platform/windows/vr_hands.h"
#include "relief_pair.h"

extern "C" int plat_wide;                   /* 1 = 16:9 (plat_win.c, the options menu) */

namespace esb {

#define CPU_HZ      1512000.0
#define POT_PITCH   0x4865u      /* the lowest count seen; two bytes on, the spread: as in Star Wars */
#define POT_YAW     0x486Eu
#define PHASE       0x4848u      /* 00-10 the title pages and the choice of a wave, 1A-1F probots, 20 walkers, 38 the end, 40 game over */

static sw_app_opts opt;
static char err[300];
static std::vector<uint8_t> rom_main, rom_bank1, rom_bank2, rom_slap, rom_snd, rom_mb, rom_avg;
static sw_roms roms;
static sw_app_stats st;
static double t0_ms;
static uint64_t cyc0;
static int started;

const char *sw_app_error(void) { return err; }

static uint8_t *main_mem(void) { return SW.mem; }

/* ------------------------------------------------------------------ */
/* ROM images                                                           */
/* ------------------------------------------------------------------ */
/* One ROM of the MAME esb set (roms\esb.zip), found by its CRC as MAME does
 * (sets name the files differently), copied in pieces of `piece` bytes to the
 * offsets that follow - MAME's ROM_LOAD + ROM_CONTINUE. */
static int load_zip(mz_zip_archive *z, const char *name, mz_uint32 crc, size_t size, size_t piece,
                    std::initializer_list<std::pair<std::vector<uint8_t> *, size_t>> dst)
{
    std::vector<uint8_t> buf(size);
    for (mz_uint i = 0; i < mz_zip_reader_get_num_files(z); i++) {
        mz_zip_archive_file_stat fs;
        if (!mz_zip_reader_file_stat(z, i, &fs) || fs.m_crc32 != crc || fs.m_uncomp_size != size) continue;
        if (!mz_zip_reader_extract_to_mem(z, i, buf.data(), size, 0)) break;
        size_t off = 0;
        for (const auto &d : dst) { memcpy(d.first->data() + d.second, buf.data() + off, piece); off += piece; }
        return 0;
    }
    snprintf(err, sizeof err, "ROM %s (CRC %08X) is missing from %s\\esb.zip\n\n"
             "Put your MAME 'esb' ROM set (esb.zip) in that folder.", name, (unsigned)crc, opt.rom_dir);
    return 1;
}

/* 16:9: the picture is widened in the renderer (plat_win.c); these changes,
 * made in memory and never to esb.zip, widen the game's own field to match
 * - the same ones Star Wars got (StarWars-16-9\PATCHS-16-9.md). */
static void put16(std::vector<uint8_t> &v, size_t off, uint16_t w) { v[off] = (uint8_t)(w >> 8); v[off + 1] = (uint8_t)w; }

static void widescreen_patch(void)
{
    /* 3D object clamp, bank 2: CMPX/LDX #VGEDGL-24 and #VGEDGR+24 (+-510 -> +-680) */
    put16(rom_bank2, 0xD9B3 + 1 - 0xA000, 0xFD40);
    put16(rom_bank2, 0xD9B8 + 1 - 0xA000, 0xFD40);
    put16(rom_bank2, 0xD9BD + 1 - 0xA000, 0x02C0);
    put16(rom_bank2, 0xD9C2 + 1 - 0xA000, 0x02C0);

    /* star view cone, bank 1: "SUBD M_XPS" (width test) becomes a call to a
       routine in the free space at $7F00 that compares with X*2 (as Star
       Wars' wsstar.c: x4/3 left the outer edges of the wide picture bare) */
    static const uint8_t cone[] = {
        0x34, 0x06,             /* PSHS D          Y                       */
        0xFC, 0x50, 0x70,       /* LDD  $5070      X                       */
        0x58, 0x49,             /* ASLB ROLA       X * 2                   */
        0xED, 0xE3,             /* STD  ,--S                               */
        0xEC, 0x62,             /* LDD  2,S        Y                       */
        0xA3, 0xE1,             /* SUBD ,S++       Y - X*2, C = borrow      */
        0x32, 0x62,             /* LEAS 2,S        (flags kept)            */
        0x39                    /* RTS                                     */
    };
    memcpy(rom_bank1.data() + 0x7F00 - 0x6000, cone, sizeof cone);
    for (unsigned at : { 0x7B5Au, 0x7C6Au }) {
        uint8_t *p = rom_bank1.data() + at - 0x6000;
        p[0] = 0xBD; p[1] = 0x7F; p[2] = 0x00;     /* JSR $7F00 */
    }

    /* the guns: the first (blank) move of each gun picture in the vector ROM
       goes straight down from the hood; give it a sideways part, so each gun
       sits at 4/3 of its 4:3 offset (as Star Wars' +-480 -> +-650) */
    const int SPEEDER = 60, SPACE = 88;          /* vector units */
    put16(rom_main, 0x3424, (uint16_t)( SPEEDER & 0x1fff));   /* snowspeeder, right */
    put16(rom_main, 0x33B0, (uint16_t)(-SPEEDER & 0x1fff));   /* snowspeeder, left  */
    put16(rom_main, 0x349E, (uint16_t)( SPACE & 0x1fff));     /* space, right       */
    put16(rom_main, 0x3498, (uint16_t)(-SPACE & 0x1fff));     /* space, left        */

    /* the HUD's left block (scores, their box): its centre-relative X moves
       out by 170, as Star Wars' VGHUDL (-480 -> -650); the right block already
       reaches the 16:9 edge.  Found from the vector RAM: CNTR then LDD #dx. */
    for (unsigned at : { 0xAA4Au, 0xAA4Fu, 0xAAC4u, 0xAACEu, 0xAAF7u,     /* LDD #dx operands */
                         0xAB18u, 0xAB1Cu, 0xAB20u, 0xAB24u }) {           /* score lines {dy, dx} table */
        int v = (rom_main[at] << 8 | rom_main[at + 1]) & 0x1fff;
        if (v & 0x1000) v -= 0x2000;
        put16(rom_main, at, (uint16_t)((v - 170) & 0x1fff));
    }

    /* where the lasers start: slapstic page 3, table at $96B5, 8 bytes an
       entry {dy, dy2, dx left, dx right}; entries 0, 1, 4 fire from the
       snowspeeder's guns, 2 and 5 from the space guns */
    static const int shift[6] = { SPEEDER, SPEEDER, SPACE, 0, SPEEDER, SPACE };
    for (int i = 0; i < 6; i++) {
        size_t e = 0x6000 + 0x96B5 - 0x8000 + 8 * (size_t)i;
        int l = (int16_t)(rom_slap[e + 4] << 8 | rom_slap[e + 5]);
        int r = (int16_t)(rom_slap[e + 6] << 8 | rom_slap[e + 7]);
        if (!l && !r) continue;
        put16(rom_slap, e + 4, (uint16_t)(l - shift[i]));
        put16(rom_slap, e + 6, (uint16_t)(r + shift[i]));
    }
}

/* The ROM as loaded (4:3); 16:9 is it with widescreen_patch().  The options
 * menu can switch while the game runs, so the banks are rewritten in place
 * (the board keeps pointers to them). */
static std::vector<uint8_t> tube_main, tube_bank1, tube_bank2, tube_slap;
static int patched_wide = -1;

static void set_screen(void)
{
    memcpy(rom_main.data(), tube_main.data(), rom_main.size());
    memcpy(rom_bank1.data(), tube_bank1.data(), rom_bank1.size());
    memcpy(rom_bank2.data(), tube_bank2.data(), rom_bank2.size());
    memcpy(rom_slap.data(), tube_slap.data(), rom_slap.size());
    if (plat_wide) widescreen_patch();
    patched_wide = plat_wide;
}

static int load_esb(void)
{
    mz_zip_archive z;
    std::string zip = std::string(opt.rom_dir) + "\\esb.zip";
    memset(&z, 0, sizeof z);
    if (!mz_zip_reader_init_file(&z, zip.c_str(), 0)) {
        snprintf(err, sizeof err, "cannot open %s\n\nPut your MAME 'esb' ROM set (esb.zip) in that folder.", zip.c_str());
        return 1;
    }
    rom_main.assign(0x10000, 0);  rom_bank1.assign(0x2000, 0); rom_bank2.assign(0x6000, 0);
    rom_slap.assign(0x8000, 0);   rom_snd.assign(0x10000, 0);  rom_mb.assign(0x1000, 0);
    rom_avg.assign(0x100, 0);
    int bad = load_zip(&z, "136031-101.1f",  0xef1e3ae5, 0x4000, 0x2000, { { &rom_main, 0x6000 }, { &rom_bank1, 0x0000 } }) ||
              load_zip(&z, "136031-102.1jk", 0x62ce5c12, 0x4000, 0x2000, { { &rom_main, 0xa000 }, { &rom_bank2, 0x0000 } }) ||
              load_zip(&z, "136031-203.1kl", 0x27b0889b, 0x4000, 0x2000, { { &rom_main, 0xc000 }, { &rom_bank2, 0x2000 } }) ||
              load_zip(&z, "136031-104.1m",  0xfd5c725e, 0x4000, 0x2000, { { &rom_main, 0xe000 }, { &rom_bank2, 0x4000 } }) ||
              load_zip(&z, "136031-105.3u",  0xea9e4dce, 0x4000, 0x4000, { { &rom_slap, 0x0000 } }) ||
              load_zip(&z, "136031-106.2u",  0x76d07f59, 0x4000, 0x4000, { { &rom_slap, 0x4000 } }) ||
              load_zip(&z, "136031-111.1l",  0xb1f9bd12, 0x1000, 0x1000, { { &rom_main, 0x3000 } }) ||
              load_zip(&z, "136031-113.1jk", 0x24ae3815, 0x4000, 0x2000, { { &rom_snd, 0x4000 }, { &rom_snd, 0xc000 } }) ||
              load_zip(&z, "136031-112.1h",  0xca72d341, 0x4000, 0x2000, { { &rom_snd, 0x6000 }, { &rom_snd, 0xe000 } }) ||
              load_zip(&z, "136021-109.4b",  0x82fc3eb2, 0x0100, 0x0100, { { &rom_avg, 0 } }) ||
              load_zip(&z, "136031-110.7h",  0xb8d0f69d, 0x0400, 0x0400, { { &rom_mb, 0x000 } }) ||
              load_zip(&z, "136031-109.7j",  0x6a2a4d98, 0x0400, 0x0400, { { &rom_mb, 0x400 } }) ||
              load_zip(&z, "136031-108.7k",  0x6a76138f, 0x0400, 0x0400, { { &rom_mb, 0x800 } }) ||
              load_zip(&z, "136031-107.7l",  0xafbf6e01, 0x0400, 0x0400, { { &rom_mb, 0xc00 } });
    mz_zip_reader_end(&z);
    return bad;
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
        out_n += n;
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
            continue;
        }
        plat_audio_push(mix, (int)n);            /* the backend drops it when it has no stream */
    }
}

/* ------------------------------------------------------------------ */
/* picture: the display list the vector generator has just drawn        */
/* ------------------------------------------------------------------ */
#define LOGO_PHASE  2               /* the logo flies off, then the story: they move, unlike the other pages */
static bool text_screen(void) { return (main_mem()[PHASE] < 0x10 && main_mem()[PHASE] != LOGO_PHASE) || main_mem()[PHASE] >= 0x40; }
static bool in_trench(void) { return false; }
#define RESULT_MAX 250              /* with many walkers a result takes up to 163 ms */

/* your guns are at 2: whatever comes nearer than that stops just behind them */
static float behind_guns(float w) { return w <= 1.4f ? w : 1.9f - 0.5f * expf((1.4f - w) / 0.5f); }

/* On the planet the sight takes the distance of the walker it is inside of, or else of the snow, mostly farther than its
 * usual 0.5: the ground is flat, so its nearness is a plane over the picture, a x + b y + c, whatever the ship's roll. */
static float aim_under(const std::vector<relief_stroke> &s, float x, float y)
{
    const uint8_t phase = main_mem()[PHASE];
    float want = 0;
    double m[3][4] = { { 0 } };
    int dots = 0;
    if (text_screen()) return 2;                        /* the choice of a wave: on the planets, not behind them */
    if (phase < 0x18 || phase > 0x25) return 0.5f;
    for (size_t i = 0, e; i < s.size(); i = e) {
        e = i + 1;
        if (s[i].id >= RELIEF_DOT && s[i].w0 > 0.12f && s[i].w0 < 1.4f) {
            const double r[4] = { s[i].x0 - 125, s[i].y0 - 166, 1, s[i].w0 };
            for (int a = 0; a < 3; a++) for (int b = 0; b < 4; b++) m[a][b] += r[a] * r[b];
            dots++;
        }
        if (!s[i].id || s[i].id >= RELIEF_DOT) continue;
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, best = 1e9f, w = 0;      /* one object: strokes in a row, near one another */
        for (e = i; e < s.size() && s[e].id && s[e].id < RELIEF_DOT; e++) {
            const relief_stroke &p = s[e];
            if (e > i && (fabsf(p.x0 - s[e - 1].x1) + fabsf(p.y0 - s[e - 1].y1) > 60 || p.w0 > 1.3f * s[e - 1].w1 || s[e - 1].w1 > 1.3f * p.w0)) break;
            x0 = fminf(x0, fminf(p.x0, p.x1)); x1 = fmaxf(x1, fmaxf(p.x0, p.x1));
            y0 = fminf(y0, fminf(p.y0, p.y1)); y1 = fmaxf(y1, fmaxf(p.y0, p.y1));
            const float d = hypotf((p.x0 + p.x1) / 2 - x, (p.y0 + p.y1) / 2 - y);
            if (d < best) { best = d; w = (p.w0 + p.w1) / 2; }
        }
        if (e == i) e++;
        if (e - i >= 8 && x > x0 - 4 && x < x1 + 4 && y > y0 - 4 && y < y1 + 4) want = fmaxf(want, w);
    }
    if (want > 0 || dots < 6) return want > 0 ? want : 0.5f;
    for (int i = 0; i < 3; i++) {                       /* least squares */
        if (fabs(m[i][i]) < 1e-6) return 0.5f;
        for (int r = 0; r < 3; r++) if (r != i) {
            const double f = m[r][i] / m[i][i];
            for (int j = i; j < 4; j++) m[r][j] -= f * m[i][j];
        }
    }
    /* 0.25: the mountains on the horizon, and the sky */
    return fmaxf(0.25f, behind_guns((float)(m[0][3] / m[0][0] * (x - 125) + m[1][3] / m[1][1] * (y - 166) + m[2][3] / m[2][2])));
}
static double machine_ms(void) { return (double)SW.cyc / (CPU_HZ / 1000.0); }
#include "relief_show.h"

/* ---- the distance of each vector ------------------------------------
 * The ROM runs as it is; its accesses are watched.  Whatever it projects goes through the divider, with the
 * distance as the divisor ($4704).  A distance is noted beside each point the ROM keeps ($4E00-$4FFF), and
 * comes back when the point is loaded to write a vector. */
static uint16_t div_now, div_before;            /* the last two divisors */
static uint64_t div_cyc;
static uint16_t point_far[0x200], list_far[0x3000];
static uint32_t list_id[0x3000];                /* what wrote each vector: see relief_ids() */
static uint8_t node_dot[0x200], dot_now;
static uint16_t loaded;                         /* distance of what was loaded last */
static uint64_t loaded_cyc;
static int bolt_part;

static uint8_t op_at(unsigned a)
{
    if (a >= 0xa000 && SW.bank) return SW.bank2[a - 0xa000];
    if (a >= 0x8000 && a < 0xa000) return SW.slap[SW.slap_bank * 0x2000 + (a - 0x8000)];
    if (a >= 0x6000 && a < 0x8000 && SW.bank) return SW.bank1[a - 0x6000];
    return SW.mem[a];
}

/* ------------------------------------------------------------------ */
/* the headset's sound: which thing makes each effect                   */
/* ------------------------------------------------------------------ */
#include "sound_place.h"

static bool walker_live(unsigned rec, float u[3]) { vector_at(rec + 5, u); return main_mem()[rec] != 0; }
static void message_at(unsigned rec, float u[3])                     /* a probot's message to the fleet: across from you, its own height */
{
    vector_at(rec + 10, u);
    for (unsigned i = 0; i < 2; i++) u[i] += word_at(0x5098 + 2 * i);
}
static bool message_live(unsigned rec, float u[3]) { if (main_mem()[rec] & 1) message_at(rec, u); return main_mem()[rec] & 1; }

/* the main program sends a command: what it is about is still in its pointers */
static void sound_from(unsigned cmd)
{
    /* the channels each effect takes, $32 to $51: POKEY 0's four, then POKEY 1's (the sound program's masks, $FA58-$FB7C) */
    static const uint8_t takes[] = { 0xA4, 0xBA, 0x01, 0x0C, 0x0C, 0x08, 0x47, 0x0C, 0xA0, 0x80, 0x10, 0x60, 0x40, 0x03, 0x01, 0x48,
                                     0x01, 0x03, 0x03, 0x03, 0x48, 0x38, 0x10, 0x12, 0x0C, 0x80, 0x03, 0x04, 0x18, 0x80, 0x80, 0x18 };
    uint16_t r[8];
    float u[3], v[3];
    if (cmd >= 3 && cmd <= 0x28) {                                   /* speech; $06: a TIE roars past, by the speech chip */
        if (cmd == 6) sound_at(LIVE_SPEECH, ship_live, addr_at(0x4863), NULL); else sound_usual(LIVE_SPEECH);
    }
    if (cmd < 0x32 || cmd >= 0x32 + sizeof takes) return;
    const unsigned t = takes[cmd - 0x32];
    sw_regs(0, r);
    const unsigned from = addr_at(r[1]), U = r[2];                   /* who sends it, the record it works on */
    switch (cmd) {
    case 0x3D: case 0x41: sound_at(t, gun_live, addr_at(0x4897), NULL); break;          /* a TIE, a probot, a walker fires: follow the shot */
    case 0x3B: case 0x3E:                                                               /* you hit that shot, or a probot's message */
        if (from >= 0x9D20 && from < 0x9D30) { message_at(addr_at(0x4C0B), u); sound_at(t, NULL, 0, u); } else sound_at(t, gun_live, U, NULL);
        break;
    case 0x43: sound_at(t, message_live, U, NULL); break;                                /* the message leaves */
    case 0x46: message_at(U, u); sound_at(t, NULL, 0, u); break;                        /* it got through */
    case 0x3A: if (from == 0xAC93) break;                                               /* the shield goes down: the same hit */
        /* fall through */
    case 0x49: case 0x32: vector_at(0x5018, v); sound_seen(t, v); break;                /* a shot on your shield, an asteroid, a walker you run into: seen there */
    case 0x3C:                                                                          /* a ship explodes */
        if (SW.slap_bank == 3) ship_live(addr_at(0x48AE), u); else vector_at(0x5018, u);
        sound_at(t, NULL, 0, u);
        break;
    case 0x4E: case 0x51: vector_at(0x5018, u); sound_at(t, NULL, 0, u); break;         /* a probot explodes; the cable falls */
    case 0x4F: sound_at(t, walker_live, U, NULL); break;                                /* the cable holds that walker */
    case 0x35: case 0x39: sound_at(t, ship_live, addr_at(0x4863), NULL); break;         /* a TIE passes you */
    case 0x36: break;                                                                   /* it stops: the same place */
    case 0x3F: case 0x4D: sound_cockpit(t, main_mem()[0x4C92] & 1 ? -1.4f : 1.4f, -0.3f, 2.4f); break;  /* your guns take turns */
    case 0x4B: sound_cockpit(t, 0, -0.5f, 1.2f); break;                                 /* the cable leaves, under you */
    default: sound_usual(t); break;
    }
}

static void far_io(int cpu, int write, unsigned a, unsigned d)
{
    if (cpu || !write) return;
    if (a == 0x4400 && sound_apart) sound_from(d);
    if (a == 0x4704) { div_before = div_now; div_now = (uint16_t)(d << 8); }
    if (a == 0x4705) { div_now = (uint16_t)(div_now | d); div_cyc = SW.cyc; }
}

static void far_mem(unsigned a, int write)
{
    if (a >= 0x3000 && !(a >= 0x4e00 && a < 0x5006)) return;
    const unsigned pc = SW.pc_hook(0);
    if (a >= 0x4e00) {
        const bool point = a < 0x5000, screen = a >= 0x5002 && a < 0x5006;      /* the matrix processor's Y and Z */
        if (write) {
            if (!point) return;
            uint16_t far = 0;
            if (SW.bank && pc >= 0xd9af && pc <= 0xd9df) far = div_before;       /* it has already started on the next point */
            else if (SW.bank && ((pc >= 0xda1c && pc <= 0xda21) || (pc >= 0x7b40 && pc < 0x7bc2) || (pc >= 0x7c90 && pc < 0x7ccb))) far = div_now;
            point_far[a - 0x4e00] = far;
            if (SW.bank && (pc == 0x7ba4 || pc == 0x7cb4)) node_dot[a - 0x4e00] = SW.mem[0x4881];     /* the counter of its loop */
            return;
        }
        const uint8_t op = op_at(pc);
        if (op != 0xdc && op != 0xec && op != 0xfc && op != 0x9e && op != 0xae && op != 0xbe && op != 0xde && op != 0xee && op != 0xfe) return;   /* LDD, LDX, LDU */
        if (point) {
            loaded = point_far[a - 0x4e00];
            if (SW.bank && (pc == 0x7bdf || pc == 0x7cf1)) dot_now = node_dot[a - 0x4e00];
        } else if (screen) loaded = SW.cyc - div_cyc < 400 ? div_now : 0;
        else return;
        loaded_cyc = SW.cyc;
        return;
    }
    if (!write) return;
    uint16_t far = SW.cyc - loaded_cyc <= 40 ? loaded : 0;
    if (SW.bank) {
        if (pc >= 0x7bd5 && pc < 0x7bee) far = 0x7FFF;                           /* stars: the far background */
    } else if (SW.slap_bank == 3 && pc >= 0x9600 && pc < 0x96b3) { bolt_part = 0; far = RELIEF_BOLT; }         /* the move to a cannon */
    else if (SW.slap_bank == 3 && (pc == 0x9712 || pc == 0x972b)) {              /* a laser: each piece is half of what is left to the sight */
        if (pc == 0x9712 && !(a & 1) && bolt_part < 6) bolt_part++;
        far = (uint16_t)(RELIEF_BOLT + bolt_part);
    } else if (SW.slap_bank == 3 && pc >= 0x9749 && pc < 0x9770) far = RELIEF_BOLT + 7;
    else if (SW.slap_bank == 1 && pc >= 0x9840 && pc < 0x9920) far = 0;          /* the letters of JEDI: as their frame, which is drawn elsewhere */
    else if (pc == 0xa960 && main_mem()[PHASE] <= 0x17) far = 14700;             /* the Executor before a game: out there, behind its text */
    else if (pc == 0xa6c1 && (main_mem()[PHASE] == 0x32 || main_mem()[PHASE] == 0x33)) far = 3072;     /* Vader between two waves: whole, his helmet reaches the score */
    else if (pc >= 0xb740 && pc < 0xb74b) far = RELIEF_SIGHT;
    else if (pc >= 0xb74b && pc < 0xb7d4) far = 1536;                            /* the two guns: foreground */
    else if (pc >= 0xb81d && pc < 0xb8a0) far = RELIEF_BOLT + 7;                 /* sparks where a laser lands */
    list_far[a] = far;
    list_id[a] = !SW.bank ? 0 : pc == 0x7bea || pc == 0x7cfc ? RELIEF_DOT + dot_now : pc >= 0x8000 ? pc | (uint32_t)SW.slap_bank << 16 : 0;
}

/* the list the generator is about to draw: hand each vector's distance to avg.c */
static void tag_list(void)
{
    const uint8_t *m = SW.mem;
    unsigned pc = (unsigned)((m[0] << 8 | m[1]) & 0x1fff) * 2;
    uint16_t last = 0;
    static uint16_t cruiser = 14700;
    while (pc < 0x2ffc) {
        const uint16_t w = (uint16_t)(m[pc] << 8 | m[pc + 1]), w1 = (uint16_t)(m[pc + 2] << 8 | m[pc + 3]);
        const int op = w >> 13;
        uint16_t far = 0;
        if (op == 0) last = far = list_far[pc + 2];
        else if (op == 2) last = far = list_far[pc];
        else if (op == 5) far = list_far[pc] ? list_far[pc] : last;              /* a drawing called where the beam was just taken */
        if (w == 0xb4c7) far = cruiser = far ? far : cruiser;                     /* parked, it is no longer projected */
        else if (op == 4) last = 0;
        relief_tag((uint16_t)pc, far ? w : (uint16_t)~w, w1, far);
        if (op == 1 || op == 7) break;
        pc += op == 0 ? 4 : 2;
    }
}

static void read_strokes(const avg *a, std::vector<relief_stroke> &out)
{
    out.clear();
    float px = 125.0f, py = 140.0f;
    bool lit = false;
    static std::vector<unsigned> dist;
    stroke_depths(a, dist);
    const uint8_t phase = main_mem()[PHASE];
    float left = 1e9f, right = -1e9f;                   /* the logo: a flat sign, so its size gives its distance. The story is green. */
    const auto logo = [&](uint32_t i, float y0, float y1) { return phase == LOGO_PHASE && a->vect[i].color != 2 && y0 > 46 && y1 > 46; };
    for (uint32_t i = 1; i < a->nvect; i++) if (a->vect[i].z && logo(i, (float)a->vect[i - 1].y / 65536.0f, (float)a->vect[i].y / 65536.0f)) {
        left = fminf(left, (float)a->vect[i].x / 65536.0f); right = fmaxf(right, (float)a->vect[i].x / 65536.0f);
    }
    for (uint32_t i = 0; i < a->nvect; i++) {
        const avg_point *p = &a->vect[i];
        const float x = (float)p->x / 65536.0f, y = (float)p->y / 65536.0f;
        const unsigned d = dist[i];
        if (p->z) {
            const uint32_t rgb = 0xFF000000u | ((p->color & 4) ? 0xFFu : 0) | ((p->color & 2) ? 0xFF00u : 0)
                               | ((p->color & 1) ? 0xFF0000u : 0);
            const unsigned d0 = (i && a->vect[i - 1].depth) ? a->vect[i - 1].depth : d;
            float w0 = d0 && d ? nearness(d0) : 1, w1 = d0 && d ? nearness(d) : 1;
            if (!d && phase == 0x24 && p->color == 7 && py > 105 && y > 105) w0 = w1 = 0.25f;     /* the rebels' mountains, on the horizon */
            if (d && d != 1536 && d != RELIEF_SIGHT && (d < RELIEF_BOLT || d > RELIEF_BOLT + 7)) { w0 = behind_guns(w0); w1 = behind_guns(w1); }
            if (!d && (text_screen() || phase == LOGO_PHASE || (py < 105 && y < 105))) w0 = w1 = 2;     /* the pages, the score, the shields and the messages: foreground */
            if (!d && logo(i, py, y)) w0 = w1 = fmaxf(0.15f, fminf(2, 2 * (right - left) / 185));
            else if (phase == LOGO_PHASE && !d && ((py > 62 && y > 62) || (py > 38 && y > 38 && hypotf(x - px, y - py) < 1.3f))) {
                /* the story lies on a slope that vanishes at y = 40, as in Star Wars: from the front to the stars */
                w0 = 0.1f + 1.9f * fmaxf(py - 40, 0) / 240;
                w1 = 0.1f + 1.9f * fmaxf(y - 40, 0) / 240;
            }
            if (d || !off_tube(px, py, x, y))
                out.push_back({ px, py, x, y, w0, w1, rgb, p->z, lit, d > RELIEF_BOLT && d < RELIEF_BOLT + 8, d == RELIEF_SIGHT, p->at < 0x3000 ? list_id[p->at] : 0 });
        }
        lit = p->z != 0;
        px = x; py = y;
    }
}


static void on_pass(void);

static void esb_vg_hook(int go)
{
    const unsigned long before = st.pictures;
    if (go && SW.mem_hook) tag_list();
    vg_hook(go);
    if (st.pictures != before) on_pass();       /* ESB's mainline is not Star Wars' $602F: a "pass" is a picture */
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
        case SC_POKE:    if (s.addr == 0x4400) sw_hw_write(0x4400, s.val);      /* a command to the sound board */
                         else if (s.addr >= 0x4800 && s.addr < 0x6000) main_mem()[s.addr] = s.val; break;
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
/* ESB reads the coin switches only into a blank NOVRAM; from then on it obeys the copy saved with the scores, whatever
 * the switches say.  Two copies, a nibble a byte: options, options, then their sum + $11 on 16 bits. */
static void coins_from_switch(uint8_t *nv, uint8_t dsw1)
{
    static const int at[2] = { 0x00, 0xf4 };
    for (int a : at) {
        uint8_t *n = nv + a;
        const int coin = (n[0] & 15) << 4 | (n[1] & 15), other = (n[2] & 15) << 4 | (n[3] & 15);
        const int sum = (n[4] & 15) << 12 | (n[5] & 15) << 8 | (n[6] & 15) << 4 | (n[7] & 15);
        if (sum != coin + other + 0x11) continue;                    /* blank or damaged: the program sees to it */
        const int now = (coin & ~3) | (dsw1 & 3), s = now + other + 0x11;
        n[1] = now & 15; n[5] = s >> 8 & 15; n[6] = s >> 4 & 15; n[7] = s & 15;
    }
}

int sw_app_init(const sw_app_opts *o)
{
    opt = *o;
    if (load_esb()) return 1;
    tube_main = rom_main; tube_bank1 = rom_bank1; tube_bank2 = rom_bank2; tube_slap = rom_slap;
    set_screen();
    roms.main_rom = rom_main.data();
    roms.bank1 = rom_bank1.data();
    roms.bank2 = rom_bank2.data();
    roms.slapstic = rom_slap.data();
    roms.sound_rom = rom_snd.data();
    roms.mathbox_proms = rom_mb.data();
    roms.avg_prom = rom_avg.data();

    sw_init(&roms);
    SW.dsw0 = plat_dsw0();
    SW.dsw1 = plat_dsw1();
    SW.vg_hook = esb_vg_hook;
    if (vr || getenv("RELIEF_CASQUE")) { SW.mem_hook = far_mem; SW.io_hook = far_io; }
    SW.pokey_hook = pokey_hook;
    SW.tms_hook = tms_hook;
    plat_nvram_read(SW.nv.eeprom, 0x100);        /* no file: a blank chip, and the program initialises it */
    coins_from_switch(SW.nv.eeprom, SW.dsw1);

    for (int i = 0; i < 4; i++) {
        ad_pokey_init(&pokey[i], 1512000, SW_AUDIO_RATE);
        ad_pokey_set_measured_audio(&pokey[i], 20.0, 1.0);
        ad_pokey_audio_split(&pokey[i], i < 2 && sound_apart);
    }
    audio_live = plat_audio_open(SW_AUDIO_RATE) == 0;

    if (opt.script && load_script(opt.script)) return 1;
    apply_script(0);
    sw_power_on();
    started = 0;
    return 0;
}

static void run_until(uint64_t target)
{
    while (SW.cyc < target) {
        sw_begin_step();
        if (reset_request) {
            reset_request = 0;
            sw_machine_reset(SW_RST_SCRIPT);
            continue;
        }
        sw_exec_step();
    }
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
    static uint8_t cables;
    if (main_mem()[0x4BFE] != cables) { cables = main_mem()[0x4BFE]; LOG_INFO("tow cables: %u (phase %02X)", cables, main_mem()[PHASE]); }
    SW.snd_test = in.snd_test ? 0x00 : 0x10;
    SW.adc_in[0] = in.pitch;
    SW.adc_in[1] = in.yaw;
    if (in.point) point_sight(in.point_x, in.point_y);
}

void sw_app_run(double now_ms)
{
    uint64_t now_cyc = SW.cyc;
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
    if (patched_wide != plat_wide) set_screen();
    run_until(target);
    audio_pump();
}

void sw_app_get_stats(sw_app_stats *s)
{
    st.cycles = SW.cyc;
    st.irqs = SW.n_irq;
    st.irqs_lost = SW.n_irq_lost;
    st.resets = SW.n_reset[SW_RST_WATCHDOG] + SW.n_reset[SW_RST_SCRIPT];
    st.watchdog_bites = SW.n_wd_bites;
    st.snd_resets = SW.n_snd_resets;
    st.swi = SW.n_slap_switch + SW.n_slap_alt;      /* slapstic bank switches */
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

const char *sw_app_name(void) { return "ESB ROMs on 6809 cores"; }

}   /* namespace esb */

/* The machine as the Trilogy platform layer calls it (plat_win.c, --game esb). */
extern "C" {
int  esb_app_init(const sw_app_opts *o) { return esb::sw_app_init(o); }
void esb_app_run(double now_ms) { esb::sw_app_run(now_ms); }
int  esb_app_frame(double now_ms) { return esb::sw_app_frame(now_ms); }
void esb_app_exit(void) { esb::sw_app_exit(); }
void esb_app_get_stats(sw_app_stats *s) { esb::sw_app_get_stats(s); }
const char *esb_app_error(void) { return esb::sw_app_error(); }
const char *esb_app_name(void) { return esb::sw_app_name(); }
}
