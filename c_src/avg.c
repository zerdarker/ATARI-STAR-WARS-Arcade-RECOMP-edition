/* avg.c - Atari AVG, Star Wars variant, PROM-driven and tick exact (avg.h).
 *
 * The state machine, the handlers and the timing are MAME's (avgdvg.cpp:
 * "Some parts of this code are based on the original version by Eric Smith,
 * Brad Oliver, Bernd Wiebelt, Aaron Giles, Andrew Caldwell", BSD-3-Clause),
 * taken from AAE's mame_late_avgdvg.cpp.  Handler names are kept so the two
 * can be read side by side.  What differs:
 *
 *  - MAME runs the machine ahead of time in slices of 10,000 ticks and uses a
 *    second timer to make HALT visible at the right moment.  Here each state
 *    is executed at its own tick (avg_run), and HALT becomes visible at the
 *    tick MAME's halt timer would fire: the tick of the state that strobes
 *    it, plus the ticks that state's handler counted.
 *  - Only the Star Wars handlers are here: data = mem[pc], STAT loads an
 *    8-bit intensity and a colour, and a vector's brightness is
 *    ((int_latch >> 1) * intensity) >> 3.
 *  - The beam points are kept in a buffer per run, not handed to a renderer.
 *
 * The state PROM address is (not halted) << 7 | op << 4 | state.  A state
 * with bit 3 set reads vector memory and runs the handler its low 3 bits
 * select: 0-3 latch a byte, 4-7 are the strobes.
 */
#include <string.h>
#include "avg.h"

#define OP0 (a->op & 1)
#define OP1 (a->op & 2)
#define OP2 (a->op & 4)
#define ST3 (a->state_latch & 8)

/* MAME: visible area 0..250 x 0..280, centre in 16.16 */
#define XCENTER (125 << 16)
#define YCENTER (140 << 16)
#define XDAC_XOR 0x200
#define YDAC_XOR 0x200

static const uint8_t *relief_mem;
uint16_t relief_point[64];
static struct { uint16_t w0, w1, depth; uint8_t one; } relief_vec[0x2000];

uint32_t relief_name[0x2000];

void relief_tag(uint16_t addr, uint16_t w0, uint16_t w1, uint16_t depth)
{
    relief_vec[(addr >> 1) & 0x1fff].w0 = w0;
    relief_vec[(addr >> 1) & 0x1fff].w1 = w1;
    relief_vec[(addr >> 1) & 0x1fff].depth = depth;
    relief_vec[(addr >> 1) & 0x1fff].one = 0;
    relief_name[(addr >> 1) & 0x1fff] = 0;
}

void relief_range(uint16_t from, uint16_t to, uint16_t depth)
{
    unsigned a;
    const uint8_t *mem = relief_mem;
    for (a = from; a < to && a < 0x3000; a += 2) {
        relief_tag((uint16_t)a, (uint16_t)((mem[a] << 8) | mem[a + 1]), (uint16_t)((mem[a + 2] << 8) | mem[a + 3]), depth);
        relief_vec[a >> 1].one = (a + 2 >= to);   /* the word after the range is not written yet */
    }
}

/* relief essai: a trench panel is a flat piece of wall, so each corner needs its own distance.
 * Follows the pen through the long vectors and gives each one the distance of the nearest projected point. */
int16_t relief_px[64], relief_py[64];
uint16_t relief_pz[64];

void relief_corners(uint16_t from, uint16_t to, int n, int yoff)
{
    const uint8_t *mem = relief_mem;
    unsigned a = from;
    int x = 0, y = -yoff, i;
    if (n > 64) n = 64;
    while (a + 3 < to && a + 3 < 0x3000) {
        const uint16_t w0 = (uint16_t)((mem[a] << 8) | mem[a + 1]), w1 = (uint16_t)((mem[a + 2] << 8) | mem[a + 3]);
        long best = -1;
        uint16_t z = 0;
        if ((w0 >> 13) == 4) { x = 0; y = -yoff; a += 2; continue; }   /* CNTR */
        if ((w0 >> 13) != 0) { a += 2; continue; }                     /* colour, scale */
        y += (int)((w0 & 0x1fff) ^ 0x1000) - 0x1000;
        x += (int)((w1 & 0x1fff) ^ 0x1000) - 0x1000;
        for (i = 0; i < n; i++) {
            const long dx = x - relief_px[i], dy = y - relief_py[i], d = dx * dx + dy * dy;
            if (best < 0 || d < best) { best = d; z = relief_pz[i]; }
        }
        if (z) relief_tag((uint16_t)a, w0, w1, (int16_t)z < 0x400 ? 0x400 : z);   /* at or behind the eye: very near */
        a += 4;
    }
}

static int relief_miss(const avg *a, unsigned i)
{
    if (i > 0x3ffc) return 1;
    if (((a->mem[i] << 8) | a->mem[i + 1]) != relief_vec[i >> 1].w0) return 1;
    return !relief_vec[i >> 1].one && ((a->mem[i + 2] << 8) | a->mem[i + 3]) != relief_vec[i >> 1].w1;
}

/* the tag only counts if vector memory still holds the words it was made for */
static uint16_t relief_depth(avg *a)
{
    unsigned i = a->ram_addr & 0x3fff;
    /* a stamp the program keeps in vector RAM has no tag of its own: it takes its caller's */
    if (a->sp && relief_miss(a, i)) i = a->top_addr & 0x3fff;
    a->vect[a->nvect - 1].at = (uint16_t)i;
    if (i > 0x3ffc) return 0;
    if (((a->mem[i] << 8) | a->mem[i + 1]) != relief_vec[i >> 1].w0) return 0;
    if (!relief_vec[i >> 1].one && ((a->mem[i + 2] << 8) | a->mem[i + 3]) != relief_vec[i >> 1].w1) return 0;
    return relief_vec[i >> 1].depth;
}

static void add_point(avg *a, int32_t x, int32_t y, uint8_t color, uint8_t z)
{
    if (a->nvect < AVG_MAXVECT) {
        a->vect[a->nvect].x = x;
        a->vect[a->nvect].y = y;
        a->vect[a->nvect].color = color;
        a->vect[a->nvect].z = z;
        a->vect[a->nvect].depth = 0;
        a->vect[a->nvect].at = 0;
        a->nvect++;
    } else {
        a->n_overflow++;
    }
}

static int avg_latch0(avg *a)
{
    a->dvy = (uint16_t)((a->dvy & 0x1f00) | a->data);
    a->pc++;
    return 0;
}

static int avg_latch1(avg *a)
{
    a->dvy12 = (a->data >> 4) & 1;
    a->op = a->data >> 5;
    if (a->pc < 0x3000) a->ram_addr = a->pc & ~1;   /* vector ROM pictures keep their caller's */
    if (a->sp == 0) a->top_addr = a->ram_addr;
    a->int_latch = 0;
    a->dvy = (uint16_t)((a->dvy12 << 12) | ((a->data & 0xf) << 8));
    a->dvx = 0;
    a->pc++;
    a->n_ops++;
    return 0;
}

static int avg_latch2(avg *a)
{
    a->dvx = (uint16_t)((a->dvx & 0x1f00) | a->data);
    a->pc++;
    return 0;
}

static int avg_latch3(avg *a)
{
    a->int_latch = a->data >> 4;
    a->dvx = (uint16_t)(((a->int_latch & 1) << 12) | ((a->data & 0xf) << 8) | (a->dvx & 0xff));
    a->pc++;
    return 0;
}

static int avg_strobe0(avg *a)
{
    int i;

    if (OP0) {
        a->stack[a->sp & 3] = a->pc;
    } else {
        /* normalisation: shift the deltas up until one of them fills its
         * register, halving the timer each time.  The circuit does not check
         * for dvx = dvy = 0; MAME cuts that case off after 16 shifts. */
        i = 0;
        while ((((a->dvy ^ (a->dvy << 1)) & 0x1000) == 0)
            && (((a->dvx ^ (a->dvx << 1)) & 0x1000) == 0)
            && (i++ < 16)) {
            a->dvy = (uint16_t)((a->dvy & 0x1000) | ((a->dvy << 1) & 0x1fff));
            a->dvx = (uint16_t)((a->dvx & 0x1000) | ((a->dvx << 1) & 0x1fff));
            a->timer >>= 1;
            a->timer |= 0x4000 | (OP1 << 6);
        }
        if (OP1)
            a->timer &= 0xff;
    }
    return 0;
}

static int avg_strobe1(avg *a)
{
    int i;

    if (OP2 == 0) {
        for (i = a->bin_scale; i > 0; i--) {
            a->timer >>= 1;
            a->timer |= 0x4000 | (OP1 << 6);
        }
        if (OP1)
            a->timer &= 0xff;
    }
    if (OP2) {
        if (OP1)
            a->sp = (a->sp - 1) & 0xf;
        else
            a->sp = (a->sp + 1) & 0xf;
    }
    return 0;
}

static int starwars_strobe2(avg *a)
{
    if ((OP2 == 0) && (a->dvy12 == 0)) {
        a->intensity = a->dvy & 0xff;
        a->color = (a->dvy >> 8) & 0xf;
    }
    if (OP2) {
        if (OP0) {
            a->pc = (uint16_t)(a->dvy << 1);
            if (a->dvy == 0)
                a->n_jump0++;
        } else {
            a->pc = a->stack[a->sp & 3];
        }
    } else if (a->dvy12) {
        a->scale = a->dvy & 0xff;
        a->bin_scale = (a->dvy >> 8) & 7;
    }
    return 0;
}

static int starwars_strobe3(avg *a)
{
    int cycles = 0;

    a->halt = OP0;

    if ((a->op & 5) == 0) {
        if (OP1)
            cycles = 0x100 - (a->timer & 0xff);
        else
            cycles = 0x8000 - a->timer;
        a->timer = 0;

        a->xpos += ((((a->dvx >> 3) ^ XDAC_XOR) - 0x200) * cycles * (a->scale ^ 0xff)) >> 4;
        a->ypos -= ((((a->dvy >> 3) ^ YDAC_XOR) - 0x200) * cycles * (a->scale ^ 0xff)) >> 4;
    }
    if (OP2) {
        cycles = 0x8000 - a->timer;
        a->timer = 0;
        a->xpos = XCENTER;
        a->ypos = YCENTER;
        add_point(a, a->xpos, a->ypos, 0, 0);
    }
    if ((a->op & 5) == 0) {
        int z = ((a->int_latch >> 1) * a->intensity) >> 3;
        if (z > 0xff) z = 0xff;
        add_point(a, a->xpos, a->ypos, a->color & 7, (uint8_t)z);
        if (a->nvect) a->vect[a->nvect - 1].depth = relief_depth(a);
    }
    return cycles;
}

static int (*const handler[8])(avg *) = {
    avg_latch0, avg_latch1, avg_latch2, avg_latch3,
    avg_strobe0, avg_strobe1, starwars_strobe2, starwars_strobe3
};

static uint8_t state_addr(const avg *a)
{
    return (uint8_t)((((a->state_latch >> 4) ^ 1) << 7) | (a->op << 4) | (a->state_latch & 0xf));
}

void avg_init(avg *a, const uint8_t *prom, const uint8_t *mem)
{
    memset(a, 0, sizeof *a);
    a->prom = prom;
    a->mem = mem;
    relief_mem = mem;
    a->xpos = XCENTER;
    a->ypos = YCENTER;
    avg_reset(a, 0);
    a->n_reset = 0;
}

/* VGSTOP: MAME's avg_vgrst() and vg_set_halt(1) */
void avg_reset(avg *a, uint64_t now)
{
    avg_run(a, now);
    a->state_latch = 0;
    a->bin_scale = 0;
    a->scale = 0;
    a->color = 0;
    a->halt = 1;
    a->sync_halt = 1;
    a->n_reset++;
}

/* VGGO: MAME's avg_vggo(), vg_set_halt(0), and the state machine restarted
 * at once */
void avg_go(avg *a, uint64_t now)
{
    avg_run(a, now);
    a->pc = 0;
    a->sp = 0;
    a->halt = 0;
    a->sync_halt = 0;
    a->t = now;
    a->run_start = now;
    a->nvect = 0;
    a->n_states = a->n_ops = 0;
    a->n_go++;
}

void avg_run(avg *a, uint64_t now)
{
    while (a->t < now) {
        int cycles = 0;

        a->state_latch = (uint8_t)((a->state_latch & 0x10) | (a->prom[state_addr(a)] & 0xf));
        if (ST3) {
            a->data = a->mem[a->pc & 0x3fff];
            cycles = handler[a->state_latch & 7](a);
        }
        /* the halt flag was just strobed: the CPU sees it once the ticks this
         * state counted have passed */
        if (a->halt && !(a->state_latch & 0x10)) {
            a->halt_at = a->t + (uint64_t)cycles;
            a->n_halts++;
        }
        a->state_latch = (uint8_t)((a->halt << 4) | (a->state_latch & 0xf));
        a->t += (uint64_t)cycles + 8;
        a->n_states++;
    }
    if (a->halt && !a->sync_halt && now >= a->halt_at)
        a->sync_halt = 1;
}

int avg_halted(avg *a, uint64_t now)
{
    avg_run(a, now);
    return a->sync_halt;
}
