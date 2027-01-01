/* avg.h - Atari Analog Vector Generator, Star Wars variant, driven by its
 * state PROM and exact to the master-clock tick.
 *
 * Translated from the AVG of MAME's later avgdvg (the timer-driven state
 * machine; AAE's mame_late_avgdvg.cpp, BSD-3-Clause, see avg.c) with the
 * emulator's frame slicing removed: here the machine advances one state at a
 * time on the caller's timeline and reads vector memory at the moment each
 * state needs it.
 *
 * Time is in master-clock ticks (12.096 MHz).  One state takes 8 ticks; a
 * vector or a centre adds its timer's count on top.
 */
#ifndef SW_AVG_H
#define SW_AVG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AVG_MAXVECT 16384

typedef struct {
    int32_t x, y;        /* beam position after the instruction, 16.16 */
    uint8_t color;       /* 3 bits: 4 red, 2 green, 1 blue */
    uint8_t z;           /* 0 = beam off */
    uint16_t depth;      /* relief essai: distance of a TIE stroke, 0 = none */
    uint16_t at;         /* where in the list it, or the drawing it belongs to, was called */
} avg_point;

typedef struct {
    /* the vector generator's registers (MAME's vgdata) */
    uint16_t pc;
    uint8_t  sp;
    uint16_t dvx, dvy;
    uint8_t  dvy12;
    uint16_t timer;
    uint16_t stack[4];
    uint8_t  data;
    uint8_t  state_latch;
    uint8_t  int_latch;
    uint8_t  scale, bin_scale;
    uint8_t  intensity, color;
    uint8_t  op;
    uint16_t top_addr;             /* relief essai: same, outside any subroutine */
    uint16_t ram_addr;             /* relief essai: last instruction fetched from vector RAM */
    uint8_t  halt;                 /* the state machine's halt flip-flop */
    int32_t  xpos, ypos;

    const uint8_t *prom;           /* 256 x 4 state PROM */
    const uint8_t *mem;            /* $0000-$3FFF: vector RAM and vector ROM */

    uint64_t t;                    /* tick of the next state */
    uint64_t halt_at;              /* tick at which HALT becomes visible to the CPU */
    int      sync_halt;            /* what the CPU reads at VGHALT */

    /* the current run (VGGO to HALT) */
    uint64_t  run_start;
    uint32_t  nvect;
    avg_point vect[AVG_MAXVECT];
    uint32_t  n_states, n_ops;

    /* totals */
    uint32_t n_go, n_reset, n_halts, n_overflow, n_jump0;
} avg;

/* relief essai: depth per object point, and per 4-byte vector written by the game */
extern uint16_t relief_point[64];
extern int16_t relief_px[64], relief_py[64];
extern uint16_t relief_pz[64];
/* depth codes along a laser bolt: RELIEF_BOLT + k once k halves of the way to the sight are done, + 7 at the sight */
#define RELIEF_BOLT 0x7F00
#define RELIEF_SIGHT 0x7F08   /* the sight itself */
void relief_corners(uint16_t from, uint16_t to, int n, int yoff);
/* which stroke of which ship a vector is, 0 = not said: see relief_ids() */
extern uint32_t relief_name[0x2000];
void relief_tag(uint16_t addr, uint16_t w0, uint16_t w1, uint16_t depth);
/* every word of [from, to) of a display list just written; reads the vector RAM the AVG was given */
void relief_range(uint16_t from, uint16_t to, uint16_t depth);

void avg_init(avg *a, const uint8_t *prom, const uint8_t *mem);
void avg_reset(avg *a, uint64_t now);          /* VGSTOP, and power-on */
void avg_go(avg *a, uint64_t now);             /* VGGO */
void avg_run(avg *a, uint64_t now);            /* advance every state due before `now` */
int  avg_halted(avg *a, uint64_t now);         /* VGHALT as the CPU reads it at `now` */

#ifdef __cplusplus
}
#endif
#endif
